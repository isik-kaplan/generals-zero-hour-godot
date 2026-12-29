// SPDX-License-Identifier: GPL-3.0-or-later
// The network of a match that was started from the game's own lobby. Everything goes through the relay's turns: orders,
// chat, loading, map files and leaving. All computers see all of it in the same order, so they always agree.
#include "PreRTS.h"
#include "zhe_app.h"
#include "zhe_link.h"
#include "zhe_orders.h"
#include "match_host.h"
#include "room.h"

#include "Common/AudioEventRTS.h"
#include "Common/AudioEventInfo.h"
#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/FramePacer.h"
#include "Common/GameEngine.h"
#include "Common/GameAudio.h"
#include "Common/GameState.h"
#include "Common/HostApp.h"
#include "Common/LocalFileSystem.h"
#include "Common/MapObject.h"
#include "Common/OptionPreferences.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Recorder.h"
#include "GameClient/Diplomacy.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/MapUtil.h"
#include "GameClient/MessageBox.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/Shell.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptActions.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/VictoryConditions.h"
#include "GameNetwork/SimulationRules.h"
#include "GameNetwork/FileTransfer.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/LANGameInfo.h"
#include "GameNetwork/NetworkInterface.h"

#include <algorithm>
#include <chrono>
#include <deque>
#include <map>
#include <thread>

Bool hasValidTransferFileExtension(const AsciiString &filePath);
Bool hasValidTransferFileContent(const AsciiString &filePath, const UnsignedByte *data, UnsignedInt dataSize);

namespace
{
using Clock = std::chrono::steady_clock;
using Bytes = std::vector<uint8_t>;

const uint16_t kPort = getenv("ZHE_PORT") ? (uint16_t)atoi(getenv("ZHE_PORT")) : 8088; // the port the original game used for matches
const uint16_t kVia = getenv("ZHE_VIA") ? (uint16_t)atoi(getenv("ZHE_VIA")) : kPort; // for tests: a bad connection in between
constexpr uint32_t kMaxFile = 16 << 20;
constexpr int kLostAfterMs = 125000;    // the relay is gone; it waits 120 s for a player
constexpr uint32_t kLoadTurns = 90 * BaseFps; // so long the others wait for somebody who is still loading
constexpr size_t kMaxFiles = 12;

// Order types that are not the engine's.
enum : uint16_t { kProgress = 0xFF00, kLoaded, kChat, kLeave, kFileAnnounce, kFileProgress, kFileDone, kStartNow };

uint32_t s_ownMatch = 0; int s_ownSeat = -1; // the last match that this computer hosted
std::unique_ptr<lockstep::RoomClient> s_server; // when matches go through a server
lockstep::MatchHost s_relays; // outlives the match, because the others may play on
int s_loss = 0;             // simulated, for tests

void put(Bytes &b, uint32_t v, int n) { for (int i = 0; i < n; ++i) b.push_back((uint8_t)(v >> (8 * i))); }
Bytes order(uint16_t type) { Bytes b; put(b, type, 2); return b; }

struct Reader
{
	const Bytes &b; size_t at = 2; bool ok = true;
	uint32_t get(int n)
	{
		if (b.size() < at + n) { ok = false; return 0; }
		uint32_t v = 0;
		for (int i = 0; i < n; ++i) v |= (uint32_t)b[at + i] << (8 * i);
		at += n;
		return v;
	}
};

// What a program that starts again needs to get back into its match, kept in the save folder while a match runs.
struct Seat
{
	uint32_t address = 0; int port = 0; uint32_t match = 0; int seat = -1; uint64_t token = 0; int rate = 0; uint32_t ip = 0;
	UnicodeString name; AsciiString options;
	static AsciiString path() { AsciiString p = TheGlobalData->getPath_UserData(); p.concat("match.cfg"); return p; }
	static void forget() { remove(path().str()); }
	void write() const
	{
		AsciiString part = path(); part.concat(".new");
		FILE *f = fopen(part.str(), "w");
		if (!f) return;
		fprintf(f, "%lld %u %d %u %d %llx %d %u %d", (long long)time(nullptr), address, port, match, seat, (unsigned long long)token, rate, ip, name.getLength());
		for (int i = 0; i < name.getLength(); ++i) fprintf(f, " %u", (unsigned)name.getCharAt(i));
		fprintf(f, "\n%s\n", options.str());
		const bool ok = fclose(f) == 0;
#ifdef _WIN32
		if (ok) remove(path().str());
#endif
		if (ok) rename(part.str(), path().str());
	}
	bool read()
	{
		FILE *f = fopen(path().str(), "r");
		if (!f) return false;
		long long when = 0; unsigned long long secret = 0; int length = 0; unsigned letter;
		bool ok = fscanf(f, "%lld %u %d %u %d %llx %d %u %d", &when, &address, &port, &match, &seat, &secret, &rate, &ip, &length) == 9 && length >= 0 && length < 64;
		for (int i = 0; ok && i < length; ++i) if ((ok = fscanf(f, "%u", &letter) == 1)) name.concat((WideChar)letter);
		char line[2048] = "";
		ok = ok && fscanf(f, " %2047[^\n]", line) == 1;
		fclose(f);
		options = line; token = secret;
		return ok && token && port > 0 && port < 65536 && seat >= 0 && seat < MAX_SLOTS && time(nullptr) - when < 600;
	}
};
UnicodeString s_notice; // shown as soon as the menu is there
uint32_t build() { return simulationFingerprint(TheGlobalData->m_iniCRC); }
std::unique_ptr<ZheLink> s_returning; // the connection of a match that this program comes back to

struct Transfer { AsciiString path; int from = 0; uint32_t size = 0; uint8_t mask = 0; bool done = false; int told = 0; int progress[MAX_SLOTS] = {}; };

class RelayNetwork : public NetworkInterface
{
public:
	explicit RelayNetwork(int rate) : NetworkInterface(rate), m_stepsPerTurn(rate / BaseFps) {}
	~RelayNetwork() override
	{
		if (!m_link || m_state == LEFT) return;
		Seat::forget();
		m_link->submit(order(kLeave));
		for (int i = 0; i < 30 && m_link->pending(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}

	void init() override {}
	void reset() override {}

	void parseUserList(const GameInfo *game) override
	{
		if (!game) return;
		m_local = game->getLocalSlotNum();
		std::vector<lockstep::MatchHost::Seat> seats;
		for (int i = 0; i < MAX_SLOTS; ++i)
		{
			const GameSlot *slot = game->getConstSlot(i);
			m_people[i] = slot && slot->isHuman();
			if (m_people[i]) m_names[i] = slot->getName();
			seats.push_back({m_people[i] ? slot->getIP() : 0});
		}
		if (m_local < 0) return;
		const uint32_t match = m_match = (uint32_t)game->getSeed();
		if (s_returning)
		{
			m_link = std::move(s_returning);
			if (!m_seat.read()) m_seat.token = 0;
			printf("ZHE network: back in seat %d, match %08X\n", m_local, match); fflush(stdout);
			return;
		}
		if (s_server)
		{
			if (game->amIHost()) { std::vector<uint32_t> people; for (const auto &s : seats) people.push_back(s.address); s_server->startMatch(match, people); }
			m_link = zheLobbyLink(s_server->server(), s_server->port(), match, (uint8_t)m_local, s_loss, s_server->token(match, seats[0].address), build());
			keepSeat(game, s_server->server(), s_server->port());
			printf("ZHE network: seat %d, match %08X%s, through the server, map %s\n", m_local, match, game->amIHost() ? ", host" : "", game->getMap().str()); fflush(stdout);
			return;
		}
		if (game->amIHost())
		{
			s_ownMatch = match; s_ownSeat = m_local;
			if (s_relays.open(kPort)) s_relays.add(match, seats, build());
			else fprintf(stderr, "ZHE cannot open UDP port %d for the match\n", kPort);
		}
		m_link = zheLobbyLink(game->amIHost() ? 0x7F000001u : seats[0].address, kVia, match, (uint8_t)m_local, s_loss, 0, build());
		if (!game->amIHost()) keepSeat(game, seats[0].address, kVia); // the host's match ends with its program
		printf("ZHE network: seat %d, match %08X%s, map %s\n", m_local, match, game->amIHost() ? ", host" : "", game->getMap().str()); fflush(stdout);
	}

	// ---- every rendered frame
	void update() override
	{
		m_ready = false;
		takeOrders();
		pump();
		if (m_state == BEFORE)
		{
			m_ready = true; // the frame that loads the map runs without waiting
			if (TheGameLogic->isInMultiplayerGame() && !TheGameLogic->isLoadingMap() && TheGameLogic->getFrame() >= 1) { m_state = PLAYING; m_due = 0; m_lastTurn = m_lastUpdate = Clock::now(); }
			return;
		}
		if (m_state == LEFT) { m_ready = true; return; }
		// The lobby compares this already; here nobody may stand still without knowing why.
		const ZheLink::Answer answer = m_link ? m_link->answer() : ZheLink::ACCEPTED;
		if (answer == ZheLink::REFUSED || (answer == ZheLink::NONE && m_link->silentMs() > 30000))
		{
			s_notice = answer == ZheLink::REFUSED ? L"This match is played with a different version of the game, or with other game files. Everybody needs the same version: please update both computers."
				: L"The host of the match did not answer. It may have a different version of the game, or a firewall blocks the connection.";
			fprintf(stderr, "ZHE %s\n", answer == ZheLink::REFUSED ? "refused: this match is played with another build" : "the host of the match did not answer");
			exitNow();
			return;
		}

		const auto picture = Clock::now() - m_lastUpdate; m_lastUpdate = Clock::now();
		m_ready = nextStep();
		if (m_ready) skipPictures(picture);
		const auto still = Clock::now() - m_lastTurn;
		m_stalling = !m_ready && m_started && still > std::chrono::milliseconds(100);
		keepLog(still);
		if (m_link->silentMs() > 4000 && !m_warned) { m_warned = true; TheInGameUI->message(UnicodeString(L"The connection to the host is interrupted...")); }
		if (m_link->silentMs() < 1000) m_warned = false;
		// Leaving is announced first, so that everybody sees it in the same turn; without a relay it just happens.
		if (m_state == LEAVING && (m_left[m_local] || Clock::now() - m_leaveAsked > std::chrono::milliseconds(1500))) exitNow();
		else if (m_link->silentMs() > kLostAfterMs) exitNow();
	}

	// Also runs while loading, when update() does not.
	void liteupdate() override { pump(); }

	Bool isFrameDataReady() override { return m_ready; }
	Bool isStalling() override { return m_stalling; }

	// ---- loading
	void updateLoadProgress(Int percent) override
	{
		TheGameLogic->processProgress(m_local, percent);
		if (percent == m_lastProgress && Clock::now() - m_progressSent < std::chrono::seconds(2)) return;
		if (Clock::now() - m_progressSent < std::chrono::milliseconds(200)) return;
		m_lastProgress = percent; m_progressSent = Clock::now();
		Bytes b = order(kProgress); put(b, (uint32_t)std::min(std::max(percent, 0), 255), 1); submit(b);
	}
	void loadProgressComplete() override { if (!getenv("ZHE_STUCK")) submit(order(kLoaded)); } // for tests: a player who is never ready
	void sendTimeOutGameStart() override { submit(order(kStartNow)); }

	// ---- chat
	void sendChat(UnicodeString text, Int playerMask) override
	{
		Bytes b = order(kChat); put(b, (uint32_t)playerMask & 0xFF, 1);
		for (int i = 0; i < std::min(text.getLength(), 200); ++i) put(b, (uint32_t)text.getCharAt(i), 2);
		submit(b);
	}
	void sendDisconnectChat(UnicodeString text) override { sendChat(text, 0xFF); }

	// ---- maps that others do not have
	UnsignedShort sendFileAnnounce(AsciiString path, UnsignedByte playerMask) override
	{
		File *file = TheLocalFileSystem->openFile(path.str());
		if (!file) return 0;
		const Int size = file->size();
		if (size <= 0 || (uint32_t)size > kMaxFile) { file->close(); return 0; }
		char *data = file->readEntireAndClose();
		const AsciiString portable = TheGameState->realMapPathToPortableMapPath(path);
		Bytes b = order(kFileAnnounce);
		const uint16_t id = ++m_fileId;
		Bytes content((uint8_t *)data, (uint8_t *)data + size);
		if (s_server) s_server->offer(m_match, id, std::move(content)); else s_relays.offer(m_match, id, std::move(content));
		delete[] data;
		put(b, id, 2); put(b, playerMask, 1); put(b, (uint32_t)size, 4);
		for (const char *c = portable.str(); *c; ++c) b.push_back((uint8_t)*c);
		Transfer &t = m_files[id]; // known at once here, the others learn it from the turn
		t.path = path; t.from = m_local; t.size = (uint32_t)size; t.mask = playerMask;
		for (int i = 0; i < MAX_SLOTS; ++i) t.progress[i] = playerMask >> i & 1 ? 0 : 100;
		submit(b);
		return id;
	}
	void sendFile(AsciiString, UnsignedByte, UnsignedShort) override {} // the others fetch it as soon as it is announced
	Int getFileTransferProgress(Int player, AsciiString path) override
	{
		if (player < 0 || player >= MAX_SLOTS) return 0;
		for (auto &f : m_files) if (f.second.path.compareNoCase(path) == 0) return m_left[player] ? 100 : f.second.progress[player];
		return 0;
	}
	Bool areAllQueuesEmpty() override { return m_link && m_link->pending() == 0; }

	// ---- leaving
	void quitGame() override
	{
		GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_SELF_DESTRUCT);
		msg->appendBooleanArgument(TRUE);
		TheGameLogic->exitGame();
	}
	void selfDestructPlayer(Int) override {}
	void voteForPlayerDisconnect(Int) override {}

	Bool sawCRCMismatch() override { return m_mismatch; }
#if DEEP_CRC_TO_MEMORY
	void setSawCRCMismatch(const UnicodeString &) override { mismatch(); }
#else
	void setSawCRCMismatch() override { mismatch(); }
#endif

	Bool isPlayerConnected(Int slot) override { return slot >= 0 && slot < MAX_SLOTS && m_people[slot] && !m_left[slot] && (slot != m_local || m_state == PLAYING || m_state == LEAVING); }
	UnsignedInt getLocalPlayerID() override { return m_local < 0 ? 49 : (UnsignedInt)m_local; }
	UnicodeString getPlayerName(Int slot) override { return slot >= 0 && slot < MAX_SLOTS && m_people[slot] && !m_left[slot] ? m_names[slot] : UnicodeString::TheEmptyString; }
	Int getNumPlayers() override { int n = 0; for (int i = 0; i < MAX_SLOTS; ++i) n += m_people[i] && !m_left[i]; return n; }
	UnsignedInt getFrameRate() override { return getNativeSimulationRate(); }

	// ---- parts of the old network that do not exist here
	void setLocalAddress(UnsignedInt, UnsignedInt) override {}
	void initTransport() override {}
	void attachTransport(Transport *) override {}
	void startGame() override {}
	UnsignedInt getRunAhead() override { return 2; }
	UnsignedInt getBufferedFramesAvailable() override { return m_link && m_state == PLAYING && m_moreSteps > 0 && m_link->lateMs() > 10 ? std::max(m_due, 2) : m_due; } // above 1 the next picture comes sooner
	UnsignedInt getPacketArrivalCushion() override { return 0; }
	Bool isPacketRouter() override { return m_local == 0; }
	Real getIncomingBytesPerSecond() override { return 0; }
	Real getIncomingPacketsPerSecond() override { return 0; }
	Real getOutgoingBytesPerSecond() override { return 0; }
	Real getOutgoingPacketsPerSecond() override { return 0; }
	Real getUnknownBytesPerSecond() override { return 0; }
	Real getUnknownPacketsPerSecond() override { return 0; }
	Int getAverageFPS() override { return getNativeSimulationRate(); }
	Int getSlotAverageFPS(Int) override { return getNativeSimulationRate(); }
	void notifyOthersOfCurrentFrame() override {}
	void notifyOthersOfNewFrame(UnsignedInt) override {}
	Int getExecutionFrame() override { return TheGameLogic->getFrame() + 2; }
#if defined(RTS_DEBUG)
	void toggleNetworkOn() override {}
#endif
	UnsignedInt getPingFrame() override { return 0; }
	Int getPingsSent() override { return 0; }
	Int getPingsReceived() override { return 0; }

private:
	enum State { BEFORE, PLAYING, LEAVING, LEFT };

	void submit(const Bytes &b)
	{
		if (!m_link) return;
		static const bool log = getenv("ZHE_NET_LOG") != nullptr;
		if (!m_link->submit(b)) fprintf(stderr, "ZHE an order was lost, too many are waiting\n");
		else if (log && m_state == PLAYING) m_given.emplace_back(b, Clock::now());
	}

	void keepSeat(const GameInfo *game, uint32_t address, int port)
	{
		m_seat.address = address; m_seat.port = port; m_seat.match = m_match; m_seat.seat = m_local; m_seat.token = m_link ? m_link->token() : 0;
		m_seat.rate = m_stepsPerTurn * BaseFps; m_seat.ip = game->getLocalIP(); m_seat.name = m_names[m_local]; m_seat.options = GameInfoToAsciiString(game);
		if (m_seat.options.isEmpty()) m_seat.token = 0;
		if (m_seat.token) m_seat.write();
	}

	// Gets the orders of the next step ready. False: it is not due yet, or has not arrived.
	bool nextStep()
	{
		// At 60 steps a second a turn is two steps long: the orders belong to the first, the second just follows.
		if (m_moreSteps > 0) --m_moreSteps;
		else
		{
			std::vector<ZheOrder> orders;
			if (m_due <= 0) return false;
			if (!m_link->nextTurn(orders)) { m_due = 0; return false; }
			--m_due; ++m_turns; m_moreSteps = m_stepsPerTurn - 1;
			for (const ZheOrder &o : orders) handle(o);
		}
		if (m_started && Clock::now() - m_lastTurn > std::chrono::milliseconds(100) && m_turns > 60) m_stops.push_back((int)std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - m_lastTurn).count());
		m_stalling = false; m_lastTurn = Clock::now(); ++m_steps;
		static unsigned slow = 0, slowFrom = 0, slowTo = 0; // for tests, ZHE_SLOW=ms,from,to: a slow computer between two steps of the match
		static const bool slowly = getenv("ZHE_SLOW") && sscanf(getenv("ZHE_SLOW"), "%u,%u,%u", &slow, &slowFrom, &slowTo) == 3;
		if (slowly && TheGameLogic->getFrame() >= slowFrom && TheGameLogic->getFrame() < slowTo) std::this_thread::sleep_for(std::chrono::milliseconds(slow));
		return true;
	}

	// A computer that draws fewer pictures than there are steps, or that is behind, does several steps for one picture. The
	// last one is left to the engine, everything between is what its own loop does for several steps.
	void skipPictures(Clock::duration picture)
	{
		const int late = m_due * m_stepsPerTurn + m_moreSteps;
		const auto step = std::chrono::microseconds(1000000 / (m_stepsPerTurn * BaseFps));
		int more = 0; auto until = Clock::now();
		if (late > 60) { more = late; until += std::chrono::milliseconds(80); }     // a second or more: as fast as it goes
		else if (late > 8) { more = 3; until += std::chrono::milliseconds(30); }
		else if (picture > step * 5 / 4) { more = std::min(late, (int)(picture / step)); until += std::chrono::milliseconds(50); }
		// Pictures and steps rarely have exactly the same rhythm. Without this, being a little late would stay, and with it every order.
		else if (m_moreSteps > 0 && m_link->lateMs() > 35) { more = 1; until += std::chrono::milliseconds(50); }
		while (more-- > 0 && Clock::now() < until && m_state == PLAYING && TheGameLogic->isInGame() && !m_mismatch)
		{
			TheGameLogic->preUpdate();
			TheFramePacer->setTimeFrozen(GameEngine::isTimeFrozen()); TheFramePacer->setGameHalted(false);
			TheGameLogic->UPDATE();
			TheGameClient->step();
			if (TheGameLogic->hasUpdated()) TheParticleSystemManager->UPDATE();
			++m_skipped;
			TheMessageStream->propagateMessages();
			takeOrders();
			if (!nextStep()) { m_ready = false; break; }
		}
	}

	// For tests: what this player has noticed in the last five seconds.
	void keepLog(Clock::duration still)
	{
		if (Clock::now() - m_logged < std::chrono::seconds(5)) return;
		if (m_seat.token && m_state == PLAYING && Clock::now() - m_seatKept > std::chrono::seconds(10)) { m_seatKept = Clock::now(); m_seat.write(); }
		static const bool log = getenv("ZHE_NET_LOG") != nullptr;
		m_logged = Clock::now();
		if (!log) return;
		std::sort(m_delays.begin(), m_delays.end());
		int longest = 0; for (int v : m_stops) longest = std::max(longest, v);
		printf("NETSTAT frame=%u orders=%zu half=%d most=%d stops=%zu longest=%d still=%d steps=%u skipped=%u %s\n", TheGameLogic->getFrame(), m_delays.size(), m_delays.empty() ? 0 : m_delays[m_delays.size() / 2], m_delays.empty() ? 0 : m_delays[m_delays.size() * 95 / 100], m_stops.size(), longest,
			(int)std::chrono::duration_cast<std::chrono::milliseconds>(still).count(), m_steps, m_skipped, m_link->state().c_str());
		fflush(stdout);
		m_delays.clear(); m_stops.clear(); m_steps = m_skipped = 0;
	}

	// Takes this computer's orders off the list; they come back through the relay.
	void takeOrders()
	{
		GameMessage *next = nullptr;
		for (GameMessage *msg = TheCommandList->getFirstMessage(); msg; msg = next)
		{
			next = msg->next();
			const GameMessage::Type type = msg->getType();
			bool take = false;
			if (type == GameMessage::MSG_LOGIC_CRC)
			{
				take = true;
				if (m_state == PLAYING && m_started)
				{
					static const uint32_t wrongFrom = getenv("ZHE_DESYNC") ? (uint32_t)atoi(getenv("ZHE_DESYNC")) : 0; // for tests
					const uint32_t crc = (uint32_t)msg->getArgument(0)->integer + (wrongFrom && TheGameLogic->getFrame() >= wrongFrom);
					m_link->reportChecksum(m_startTurn + TheGameLogic->getFrame() / m_stepsPerTurn, crc); // the relay counts turns
					static const bool log = getenv("ZHE_NET_LOG") != nullptr;
					if (log) { printf("NET frame=%u crc=%08X starved=%u waiting=%d\n", TheGameLogic->getFrame(), crc, m_link->waited(), m_due); fflush(stdout); }
				}
			}
			else if (type > GameMessage::MSG_BEGIN_NETWORK_MESSAGES && type < GameMessage::MSG_END_NETWORK_MESSAGES)
			{
				take = true;
				if (m_state == PLAYING && type != GameMessage::MSG_SET_REPLAY_CAMERA) for (const Bytes &b : zheEncodeMessage(*msg)) submit(b);
			}
			else if (type == GameMessage::MSG_CLEAR_GAME_DATA && (m_state == PLAYING || m_state == LEAVING))
			{
				take = true;
				if (m_state == PLAYING) { m_state = LEAVING; m_leaveAsked = Clock::now(); submit(order(kLeave)); }
			}
			if (take) { TheCommandList->removeMessage(msg); deleteInstance(msg); }
		}
	}

	void pump()
	{
		if (!m_link || m_state == LEFT) return;
		m_link->poll();
		fetchFiles();
		if (!m_started && m_local == 0 && TheLAN && Clock::now() - m_startSaid > std::chrono::milliseconds(500)) { m_startSaid = Clock::now(); TheLAN->repeatGameStart(); }
		// Nobody else will ever be reported as ready: ends the loading screen, then update() says why.
		if (!m_alone && (m_link->answer() == ZheLink::REFUSED || (m_link->answer() == ZheLink::NONE && m_link->silentMs() > 30000)))
		{
			m_alone = true;
			for (int i = 0; i < MAX_SLOTS; ++i) if (m_people[i]) TheGameLogic->processProgressComplete(i);
		}
		// Before the match begins the turns only carry messages, which are handled as they come. The match begins after
		// the turn in which the last player has finished loading, which is the same turn for everybody.
		std::vector<ZheOrder> orders;
		while (!m_started && m_link->nextTurn(orders)) { ++m_startTurn; for (const ZheOrder &o : orders) handle(o); checkStart(); }
		if (m_started && m_state != BEFORE) m_due = std::max(m_due, m_link->turnsToRun());
	}

	void checkStart()
	{
		if (m_startNow) { m_started = true; return; }
		bool anybody = false;
		bool waiting = false;
		for (int i = 0; i < MAX_SLOTS; ++i) if (m_people[i] && !m_left[i]) { if (m_loaded[i]) anybody = true; else waiting = true; }
		// Somebody whose computer never gets ready does not hold up the others for ever. They can still catch up.
		if (anybody && !m_firstLoaded) m_firstLoaded = m_startTurn;
		if (waiting && anybody && m_startTurn - m_firstLoaded >= kLoadTurns) { waiting = false; TheGameLogic->timeOutGameStart(); }
		m_started = anybody && !waiting;
	}

	void handle(const ZheOrder &o)
	{
		if (o.slot == lockstep::kRelayPlayer)
		{
			if (o.data.size() < 2) return;
			if (o.data[0] == lockstep::kSeatLeft) leave(o.data[1]);
			else if (o.data[0] == lockstep::kOtherBuild && o.data[1] < MAX_SLOTS)
			{
				UnicodeString text; text.format(L"%ls has a different version of the game and cannot take part.", m_names[o.data[1]].str());
				fprintf(stderr, "ZHE seat %d has another build\n", o.data[1]); TheInGameUI->messageNoFormat(text);
			}
			else if (o.data[0] == lockstep::kDesync)
			{
				if (o.data[1] == lockstep::kEverySeat || o.data[1] == m_local) mismatch(); // this computer's game went wrong, or nobody knows whose
				else { printf("DIFFERENT seat=%d\n", o.data[1]); leave(o.data[1]); }        // the others play on
			}
			return;
		}
		if (o.slot >= MAX_SLOTS || !m_people[o.slot] || m_left[o.slot] || o.data.size() < 2) return;
		const uint16_t type = (uint16_t)(o.data[0] | o.data[1] << 8);
		if (o.slot == m_local) while (!m_given.empty()) // how long did this take?
		{
			const bool this_one = m_given.front().first == o.data;
			if (this_one) m_delays.push_back((int)std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - m_given.front().second).count());
			else if (m_given.size() < 300) break; // from before the program started again
			m_given.pop_front();
			if (this_one) break;
		}
		if (type < kProgress)
		{
			if (!m_started) return;
			const Player *player = ThePlayerList->getPlayerFromSlotIndex(o.slot);
			GameMessage *msg = player ? zheDecode(o.data, player->getPlayerIndex()) : nullptr;
			if (msg) TheCommandList->appendMessage(msg);
			static const bool log = getenv("ZHE_NET_LOG") != nullptr;
			if (log) printf("ORDER %d %s\n", o.slot, msg ? msg->getCommandAsString() : "refused");
			return;
		}
		Reader r{o.data};
		switch (type)
		{
			case kProgress: { const int percent = (int)r.get(1); if (r.ok && o.slot != m_local) TheGameLogic->processProgress(o.slot, percent); break; }
			case kLoaded: m_loaded[o.slot] = true; TheGameLogic->processProgressComplete(o.slot); break;
			case kStartNow: if (o.slot == 0) { m_startNow = true; TheGameLogic->timeOutGameStart(); } break;
			case kChat: chat(o.slot, r); break;
			case kLeave: leave(o.slot); break;
			case kFileAnnounce: announced(o.slot, r); break;
			case kFileProgress: { const uint16_t id = (uint16_t)r.get(2); const int percent = (int)r.get(1); auto f = m_files.find(id); if (r.ok && f != m_files.end()) f->second.progress[o.slot] = std::max(f->second.progress[o.slot], std::min(percent, 99)); break; }
			case kFileDone: { const uint16_t id = (uint16_t)r.get(2); auto f = m_files.find(id); if (r.ok && f != m_files.end()) f->second.progress[o.slot] = 100; break; }
			default: break;
		}
	}

	void chat(int from, Reader &r)
	{
		const uint32_t mask = r.get(1);
		UnicodeString text, line;
		while (r.ok && r.at + 1 < r.b.size() && text.getLength() < 200) text.concat((WideChar)r.get(2));
		line.format(L"[%ls] %ls", m_names[from].str(), text.str());
		const Player *player = m_started ? ThePlayerList->getPlayerFromSlotIndex(from) : nullptr;
		if (!player) { TheInGameUI->messageNoFormat(line); return; }
		const Bool sees = !ThePlayerList->getLocalPlayer()->isPlayerActive() || player->isPlayerActive();
		if (!(mask >> m_local & 1) || !sees || (TheGameInfo && TheGameInfo->getConstSlot(from)->isMuted())) return;
		RGBColor color; color.setFromInt(player->getPlayerColor());
		TheInGameUI->messageColor(&color, UnicodeString(L"%ls"), line.str());
		AudioEventRTS sound("GUICommunicatorIncoming");
		TheAudio->addAudioEvent(&sound);
	}

	void leave(int slot)
	{
		if (slot >= MAX_SLOTS || !m_people[slot] || m_left[slot]) return;
		m_left[slot] = true;
		if (getenv("ZHE_NET_LOG")) { printf("LEFT seat=%d frame=%u\n", slot, TheGameLogic->getFrame()); fflush(stdout); }
		if (slot == m_local) { Seat::forget(); m_seat.token = 0; }
		GameSlot *info = TheGameInfo ? TheGameInfo->getSlot(slot) : nullptr;
		if (info && !info->lastFrameInGame()) info->setLastFrameInGame(TheGameLogic->getFrame());
		TheGameLogic->processProgressComplete(slot); // nobody waits for them any more
		if (slot != m_local)
		{
			TheInGameUI->message("Network:PlayerLeftGame", m_names[slot].str());
			AudioEventRTS sound("GUIMessageReceived");
			TheAudio->addAudioEvent(&sound);
		}
		else if (m_state == PLAYING) { m_state = LEAVING; m_leaveAsked = Clock::now(); } // the relay had given this computer up
		if (!m_started) return;
		// Their units go to an ally or are destroyed.
		const Player *player = ThePlayerList->getPlayerFromSlotIndex(slot);
		if (player && TheVictoryConditions->getEndFrame() == 0)
		{
			GameMessage *msg = newInstance(GameMessage)(GameMessage::MSG_SELF_DESTRUCT);
			msg->friend_setPlayerIndex(player->getPlayerIndex());
			msg->appendBooleanArgument(TRUE);
			TheCommandList->appendMessage(msg);
		}
		PopulateInGameDiplomacyPopup();
	}

	void exitNow()
	{
		Seat::forget(); m_seat.token = 0;
		m_state = LEFT; m_ready = true; m_stalling = false;
		TheGameLogic->exitGame();
	}

	void mismatch()
	{
		if (m_mismatch) return;
		m_mismatch = true;
		Seat::forget(); m_seat.token = 0;
		fprintf(stderr, "ZHE the computers of this match disagree, frame %u\n", TheGameLogic->getFrame());
		TheScriptActions->closeWindows(TRUE);
		TheWindowManager->winCreateFromScript("Menus/CRCMismatch.wnd");
		TheScriptEngine->startEndGameTimer();
		TheRecorder->logCRCMismatch();
	}

	// ---- files: the turns only say which file there is and how far everybody is, the relay hands out the content
	void fetchFiles()
	{
		for (auto &f : m_files)
		{
			Transfer &t = f.second;
			if (t.from == m_local || !(t.mask >> m_local & 1) || t.done) continue;
			Bytes data;
			const int percent = m_link->fetched(f.first, data);
			if (percent == 100) { t.done = true; save(f.first, t, data); }
			else if (percent >= t.told + 5) { t.told = percent; Bytes b = order(kFileProgress); put(b, f.first, 2); put(b, percent, 1); submit(b); }
		}
	}
	void announced(int from, Reader &r)
	{
		const uint16_t id = (uint16_t)r.get(2); const uint8_t mask = (uint8_t)r.get(1); const uint32_t size = r.get(4);
		if (!r.ok || from != 0 || from == m_local || size == 0 || size > kMaxFile || (!m_files.count(id) && m_files.size() >= kMaxFiles)) return; // only the host sends maps
		AsciiString portable;
		for (; r.at < r.b.size(); ++r.at) portable.concat((char)r.b[r.at]);
		// Only which of the files of this match's map it is comes from the host, never the place. No map.ini, solo.ini or picture: see DoAnyMapTransfers.
		AsciiString path;
		if (TheGameInfo)
		{
			const AsciiString map = TheGameInfo->getMap(), leaf = TheGameState->getMapLeafName(portable);
			for (const AsciiString &file : {map, GetStrFileFromMap(map), GetAssetUsageFromMap(map), GetReadmeFromMap(map)})
				if (TheGameState->getMapLeafName(file).compareNoCase(leaf) == 0) path = file;
		}
		Transfer &t = m_files[id];
		if (mask >> m_local & 1) m_link->fetch(id, size);
		t = Transfer(); t.path = path; t.from = from; t.size = size; t.mask = mask;
		for (int i = 0; i < MAX_SLOTS; ++i) t.progress[i] = mask >> i & 1 ? 0 : 100;
	}
	void save(uint16_t id, const Transfer &t, const Bytes &data)
	{
		if (!t.path.startsWithNoCase(getReceivedMapDir().str()) || !hasValidTransferFileExtension(t.path) || !hasValidTransferFileContent(t.path, data.data(), t.size)) { fprintf(stderr, "ZHE a file from the host was refused\n"); return; }
		File *file = TheFileSystem->openFile(t.path.str(), File::CREATE | File::BINARY | File::WRITE);
		if (!file) return;
		file->write(data.data(), (Int)t.size);
		file->close();
		Bytes done = order(kFileDone); put(done, id, 2); submit(done);
	}

	std::unique_ptr<ZheLink> m_link;
	State m_state = BEFORE;
	int m_local = -1;
	bool m_people[MAX_SLOTS] = {}, m_left[MAX_SLOTS] = {}, m_loaded[MAX_SLOTS] = {};
	UnicodeString m_names[MAX_SLOTS];
	bool m_started = false, m_startNow = false, m_ready = false, m_stalling = false, m_warned = false, m_mismatch = false;
	int m_due = 0, m_lastProgress = -1;
	const int m_stepsPerTurn; int m_moreSteps = 0;
	uint32_t m_turns = 0;
	Clock::time_point m_lastUpdate = Clock::now(), m_lastTurn = Clock::now(), m_leaveAsked, m_progressSent, m_logged, m_seatKept, m_startSaid;
	bool m_alone = false; // the relay refused this program or never answered
	Seat m_seat; // token 0: there is no way back
	uint32_t m_startTurn = 0, m_firstLoaded = 0, m_steps = 0, m_skipped = 0;
	std::deque<std::pair<Bytes, Clock::time_point>> m_given; std::vector<int> m_delays, m_stops;
	std::map<uint16_t, Transfer> m_files;
	uint16_t m_fileId = 0;
	uint32_t m_match = 0;
};

// For tests on one computer: a lobby whose players have already agreed, seat n at 127.0.0.(n+1).
class AgreedLobby : public LANAPI
{
public:
	void update() override { if (m_returned) LANAPI::update(); }
	// Back into a match that this program was part of before it stopped.
	bool comeBack(const Seat &seat)
	{
		init();
		m_returned = true;
		m_localIP = seat.ip; m_name = seat.name; m_inLobby = false;
		m_currentGame = NEW LANGameInfo;
		m_currentGame->setLocalIP(m_localIP);
		m_currentGame->enterGame();
		m_currentGame->setSimulationRate(seat.rate);
		if (!ParseAsciiStringToGameInfo(m_currentGame, seat.options, seat.rate) || m_currentGame->getLocalSlotNum() != seat.seat) return false;
		OnGameStart();
		return TheNetwork != nullptr;
	}
	bool start(const char *map, int seat, int people, int computers, int seed)
	{
		const MapMetaData *data = TheMapCache->findMap(map);
		if (!data) return false;
		m_localIP = 0x7F000001u + seat;
		m_name.format(L"Player %d", seat + 1);
		m_inLobby = false;
		m_currentGame = NEW LANGameInfo;
		m_currentGame->setLocalIP(m_localIP);
		m_currentGame->enterGame();
		for (int i = 0; i < people + computers && i < MAX_SLOTS; ++i)
		{
			LANGameSlot slot;
			UnicodeString name; name.format(L"Player %d", i + 1);
			if (i < people) slot.setState(SLOT_PLAYER, name, 0x7F000001u + i); else slot.setState(SLOT_BRUTAL_AI);
			slot.setMapAvailability(TRUE);
			if (getenv("ZHE_ARMIES")) slot.setPlayerTemplate(atoi(getenv("ZHE_ARMIES")) + i); // one army after the other
			m_currentGame->setSlot(i, slot);
		}
		m_currentGame->setMap(data->m_fileName);
		m_currentGame->setMapCRC(data->m_CRC);
		m_currentGame->setMapSize(data->m_filesize);
		m_currentGame->setSeed(seed);
		const Int rate = OptionPreferences().getNativeSimulationRate();
		m_currentGame->setSimulationRate(rate);
		m_currentGame->setCRCInterval(networkCRCIntervalForRate(rate), GameInfo::crcIntervalForRate(rate));
		OnGameStart();
		return true;
	}

private:
	bool m_returned = false;
};
} // namespace

NetworkInterface *zheCreateNetwork(int stepsPerSecond) { return NEW RelayNetwork(stepsPerSecond); }

bool zheStartAgreedMatch(const std::string &map, int seat, int people, int computers, int seed, int loss)
{
	s_loss = loss;
	delete TheLAN;
	AgreedLobby *lobby = NEW AgreedLobby;
	TheLAN = lobby;
	return lobby->start(map.c_str(), seat, people, computers, seed);
}

// Called for every picture. When the program stopped in the middle of an online match that is still going on, it offers the way back.
void zheOfferReturn()
{
	enum { LOOK, ASK, WAIT, NO, YES, DONE };
	static int stage = LOOK; static Seat seat; static Clock::time_point since;
	if (!s_notice.isEmpty() && !TheNetwork && TheShell && TheShell->isShellActive()) { const UnicodeString text = s_notice; s_notice.clear(); MessageBoxOk(UnicodeString(L"Coldwake"), text, nullptr); }
	if (stage == DONE) return;
	if (TheNetwork) { if (stage != LOOK) { stage = DONE; s_returning.reset(); } return; }
	if (s_returning) s_returning->poll();
	if (stage == LOOK)
	{
		if (!TheShell || !TheShell->isShellActive() || !TheGlobalData) return;
		stage = DONE;
		if (!seat.read()) return;
		s_returning = zheLobbyLink(seat.address, (uint16_t)seat.port, seat.match, (uint8_t)seat.seat, s_loss, seat.token, build());
		since = Clock::now(); stage = ASK;
	}
	else if (stage == ASK)
	{
		if (s_returning && s_returning->buffered() > 0)
		{
			stage = WAIT;
			if (getenv("ZHE_RETURN")) stage = YES;
			else MessageBoxYesNo(UnicodeString(L"Coldwake"), UnicodeString(L"Your last online match is still being played. Do you want to return to it?"), [] { stage = YES; }, [] { stage = NO; });
		}
		else if (Clock::now() - since > std::chrono::seconds(8)) { Seat::forget(); s_returning.reset(); stage = DONE; }
	}
	else if (stage == NO)
	{
		s_returning->submit(order(kLeave));
		for (int i = 0; i < 50 && s_returning->pending(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
		Seat::forget(); s_returning.reset(); stage = DONE;
	}
	else if (stage == YES)
	{
		stage = DONE;
		TheShell->hideShell();
		delete TheLAN;
		AgreedLobby *lobby = NEW AgreedLobby;
		TheLAN = lobby;
		if (!lobby->comeBack(seat)) { fprintf(stderr, "ZHE cannot return to the match\n"); Seat::forget(); s_returning.reset(); }
	}
}

bool zheStillHosting()
{
	if (s_ownSeat < 0) return false;
	s_relays.leave(s_ownMatch, s_ownSeat);
	return s_relays.people() > 0;
}

bool zheUseServer(const std::string &server, const std::string &room)
{
	const size_t colon = server.rfind(':');
	auto client = std::make_unique<lockstep::RoomClient>(server.substr(0, colon), colon == std::string::npos ? "8089" : server.substr(colon + 1), getenv("ZHE_SAMEROOM") ? room : room + "\nrules " + std::to_string(simulationRules())); // other builds meet in another room; ZHE_SAMEROOM: for tests
	if (!client->found()) return false;
	s_server = std::move(client);
	TheHostApp.lobbyAddress = s_server->address();
	TheHostApp.lobbySend = [](unsigned to, const unsigned char *data, unsigned size) { s_server->send(to, data, size); };
	TheHostApp.lobbyReceive = [](unsigned &from, unsigned char *data, unsigned size) { uint32_t sender = 0; const int n = s_server->receive(sender, data, size); from = sender; return n; };
	return true;
}

bool zheGoOnline(bool online)
{
	s_server.reset(); TheHostApp.lobbyAddress = 0;
	if (!online) return true;
	const char *other = getenv("ZHE_ONLINE"); // for tests
	if (!zheUseServer(other ? other : "coldwake.personal.isik-kaplan.com:8089", "everybody")) return false;
	for (int i = 0; i < 60; ++i) { if (s_server->here()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(50)); }
	s_server.reset(); TheHostApp.lobbyAddress = 0;
	return false;
}
