// SPDX-License-Identifier: GPL-3.0-or-later
// The network of a match that was started from the game's own lobby. Everything goes through the relay's turns: orders,
// chat, loading, map files and leaving. All computers see all of it in the same order, so they always agree.
#include "PreRTS.h"
#include "zhe_stats.h"
#include "zhe_app.h"
#include "zhe_link.h"
#include "zhe_orders.h"
#include "zhe_quick.h"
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
#include "Common/ReplaceFile.h"
#include "Common/HostApp.h"
#include "Common/LocalFileSystem.h"
#include "Common/MapObject.h"
#include "Common/OptionPreferences.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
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
#include <mutex>
#include <random>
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
bool s_public = false; // it is the one for everybody; no other gets a ticket, because a server could use it in the player's name
lockstep::MatchHost s_relays; // outlives the match, because the others may play on
int s_loss = 0;             // simulated, for tests
uint32_t s_quickMatch = 0;  // the number of the match that quick match is starting; the server knows it already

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

// ---- the player's account, see ZheOnline
std::mutex s_accountLock;
HostApp::Account s_account;   // what the lobby shows
ZheOnline s_online;           // what the program around the engine has not asked for yet
Bytes s_ticket; bool s_newTicket = false;
std::string s_reported; bool s_reportEnds = false; // the last report's match, and whether it is over; its replay may not be closed yet

std::string hexOf(const uint8_t *bytes, size_t size) { std::string s; for (size_t i = 0; i < size; ++i) { s += "0123456789abcdef"[bytes[i] >> 4]; s += "0123456789abcdef"[bytes[i] & 15]; } return s; }
// Text for JSON, only with letters that every website shows and nobody can hide anything with.
template<class C> std::string quoted(const C *text, int length, int most)
{
	std::string s = "\"";
	for (int i = 0; i < length && i < most; ++i)
	{
		const uint32_t c = sizeof(C) == 1 ? (uint8_t)text[i] : (uint32_t)text[i];
		const bool plain = c >= 0x20 && c <= 0x7E, letter = (c >= 0xC0 && c <= 0x24F) || (c >= 0x400 && c <= 0x45F) || (c >= 0x4E00 && c <= 0x9FA5) || (c >= 0xAC00 && c <= 0xD7A3);
		if (!plain && !letter) s += '?';
		else if (c == '"' || c == '\\') { s += '\\'; s += (char)c; }
		else if (plain) s += (char)c;
		else { char code[8]; snprintf(code, sizeof code, "\\u%04x", c); s += code; }
	}
	return s + "\"";
}
void tellReport(const std::string &key, const std::string &report, bool ends)
{
	std::lock_guard<std::mutex> hold(s_accountLock);
	s_online.key = s_reported = key; s_online.report = report; s_online.ended = false; s_reportEnds = ends;
}

// What a program that starts again needs to get back into its match, kept in the save folder while a match runs.
struct Seat
{
	uint32_t address = 0; int port = 0; uint32_t match = 0; int seat = -1; uint64_t token = 0; int rate = 0; uint32_t ip = 0;
	UnicodeString name; AsciiString options;
	lockstep::RoomClient::Seats who; // empty: unknown
	bool quick = false; // made by quick match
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
		if (!who.people.empty()) fprintf(f, "%s", hexOf(who.key, 16).c_str());
		for (const auto &p : who.people) fprintf(f, " %s%s", hexOf(p.id, 16).c_str(), p.name.c_str());
		if (quick) fprintf(f, "\nquick");
		if (fclose(f) == 0) replaceFile(part.str(), path().str());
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
		// Older versions wrote no more than that.
		const auto bytes = [](const char *hex, uint8_t *out) { for (int i = 0; i < 16; ++i) { unsigned v; if (sscanf(hex + 2 * i, "%2x", &v) != 1) return false; out[i] = (uint8_t)v; } return true; };
		char word[64] = "";
		const auto next = [&] { word[0] = 0; return fscanf(f, " %63s", word) == 1; };
		if (ok && next() && strlen(word) == 32 && bytes(word, who.key))
			while (next() && who.people.size() < MAX_SLOTS && strlen(word) >= 32) { lockstep::Person p; if (!bytes(word, p.id)) break; p.name = word + 32; who.people.push_back(p); }
		quick = !strcmp(word, "quick");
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
		m_host = seats[0].address;
		m_money = game->getStartingCash().countMoney(); m_limited = game->getSuperweaponRestriction() > 0; m_map = game->getMap();
		for (int i = 0; i < MAX_SLOTS; ++i) if (const GameSlot *slot = game->getConstSlot(i)) { m_state0[i] = slot->getState(); m_teams[i] = slot->getTeamNumber(); }
		if (m_local < 0) return;
		const uint32_t match = m_match = (uint32_t)game->getSeed();
		if (s_returning)
		{
			m_link = std::move(s_returning);
			if (!m_seat.read()) m_seat.token = 0;
			printf("ZHE network: back in seat %d, match %08X\n", m_local, match); fflush(stdout);
			return;
		}
		m_seat.quick = s_server && s_quickMatch && s_quickMatch == match; // only startQuick sets it, so no other match can get the mark
		s_quickMatch = 0;
		if (s_server)
		{
			if (game->amIHost() && !m_seat.quick) { std::vector<uint32_t> people; for (const auto &s : seats) people.push_back(s.address); s_server->startMatch(match, people); }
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
		if (m_seat.who.people.empty() && s_server && s_public && m_link) s_server->seats(m_match, m_host, m_seat.who); // before the match begins, usually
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
		if (m_state == PLAYING && Clock::now() - m_reported > std::chrono::seconds(m_seat.quick ? 4 : 10)) report(false); // after a crash the last one decides whether a quick match counts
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
				TheRecorder->recordChecksum(msg); // it is not among the orders that come back; the first one, of step 0, belongs to it too
				if (m_state == PLAYING && m_started)
				{
					static const uint32_t wrongFrom = getenv("ZHE_DESYNC") ? (uint32_t)atoi(getenv("ZHE_DESYNC")) : 0; // for tests
					const uint32_t crc = (uint32_t)msg->getArgument(0)->integer + (wrongFrom && TheGameLogic->getFrame() >= wrongFrom);
					m_crcTurn = TheGameLogic->getFrame() / m_stepsPerTurn; m_crc = crc;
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
				if (m_state == PLAYING) { report(true, true); m_state = LEAVING; m_leaveAsked = Clock::now(); submit(order(kLeave)); }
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
		else if (m_state == PLAYING) { report(true); m_state = LEAVING; m_leaveAsked = Clock::now(); } // the relay had given this computer up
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

	// What this computer can say of the match when it ends for its player now; leaves: because the player wants it. The number of the match and who sits where come from the server.
	void report(bool ends, bool leaves = false)
	{
		m_reported = Clock::now();
		const auto &who = m_seat.who;
		if (m_mismatch || m_told || !m_crcTurn || m_local < 0 || m_local >= (int)who.people.size() || who.people[m_local].name.empty()) return;
		int side[MAX_SLOTS], sides = 0, living = 0, mine = -1, winner = -1; std::string players;
		const bool decided = TheVictoryConditions->getEndFrame() != 0;
		for (int i = 0; i < MAX_SLOTS; ++i)
		{
			side[i] = -1;
			Player *p = m_state0[i] == SLOT_PLAYER || m_state0[i] == SLOT_EASY_AI || m_state0[i] == SLOT_MED_AI || m_state0[i] == SLOT_BRUTAL_AI ? ThePlayerList->getPlayerFromSlotIndex(i) : nullptr;
			if (!p || !p->getPlayerTemplate() || p->isPlayerObserver()) continue;
			side[i] = i;
			for (int k = 0; k < i; ++k) if (side[k] == k && m_teams[i] >= 0 && m_teams[k] == m_teams[i]) side[i] = k;
			sides += side[i] == i;
			if (i == m_local) mine = side[i];
			const lockstep::Person person = m_people[i] && i < (int)who.people.size() ? who.people[i] : lockstep::Person();
			const std::string id = hexOf(person.id, 16); AsciiString army = p->getPlayerTemplate()->getName();
			if (army.startsWith("Faction")) army = AsciiString(army.str() + 7);
			const UnicodeString name = m_people[i] && !m_names[i].isEmpty() ? m_names[i] : UnicodeString(m_people[i] ? L"Guest" : m_state0[i] == SLOT_EASY_AI ? L"Easy computer" : m_state0[i] == SLOT_MED_AI ? L"Medium computer" : L"Hard computer");
			players += std::string(players.empty() ? "" : ",") + "{\"seat\":" + std::to_string(i) + ",\"team\":" + std::to_string(side[i]) + ",\"faction\":" + quoted(army.str(), army.getLength(), 40)
				+ (person.name.empty() ? ",\"name\":" + quoted(name.str(), name.getLength(), 40) : ",\"user\":\"" + id.substr(0, 8) + "-" + id.substr(8, 4) + "-" + id.substr(12, 4) + "-" + id.substr(16, 4) + "-" + id.substr(20) + "\"")
				+ (m_people[i] ? "}" : ",\"computer\":true}");
			if (decided) { if (TheVictoryConditions->hasAchievedVictory(p)) winner = side[i]; }
		}
		if (mine < 0 || sides < 2) return;
		// Who leaves before the end loses, when that leaves only one side. Who drops out by accident says nothing of it: those who stay do.
		for (int s = 0; s < MAX_SLOTS && !decided && leaves; ++s)
		{
			bool alive = false;
			for (int i = 0; i < MAX_SLOTS; ++i) alive = alive || (side[i] == s && i != m_local && !m_left[i] && !TheVictoryConditions->hasSinglePlayerBeenDefeated(ThePlayerList->getPlayerFromSlotIndex(i)));
			if (alive) { ++living; winner = s; }
		}
		if (!decided && living != 1) winner = -1;
		std::string map = m_map.str(); map = map.substr(map.find_last_of("\\/") + 1); map = map.substr(0, map.rfind('.'));
		const std::string key = hexOf(who.key, 16), rules = std::to_string(m_money) + " money, " + (m_limited ? "limited superweapons" : "superweapons");
		tellReport(key, "{\"key\":\"" + key + "\",\"map\":" + quoted(map.c_str(), (int)map.size(), 100) + ",\"rules\":\"" + rules + "\",\"turns\":" + std::to_string(m_crcTurn) + ",\"checksum\":" + std::to_string(m_crc)
			+ ",\"winning_team\":" + (winner < 0 ? "null" : std::to_string(winner)) + ",\"quick\":" + (m_seat.quick ? "true" : "false") + ",\"decided_turn\":" + (winner < 0 ? "null" : std::to_string((decided ? TheVictoryConditions->getEndFrame() : TheGameLogic->getFrame()) / m_stepsPerTurn)) + ",\"players\":[" + players + "],\"statistics\":" + zheReportStatistics() + "}", ends);
		m_told = ends;
	}

	void exitNow()
	{
		if (m_state == PLAYING) report(true);
		Seat::forget(); m_seat.token = 0;
		m_state = LEFT; m_ready = true; m_stalling = false;
		TheGameLogic->exitGame();
	}

	void mismatch()
	{
		if (m_mismatch) return;
		m_mismatch = true;
		if (!m_told && !m_seat.who.people.empty()) tellReport(hexOf(m_seat.who.key, 16), "", false); // nobody knows how it would have ended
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
		// Only which of the files of this match's map it is comes from the host, never the place. Their content is looked at in save.
		AsciiString path;
		if (TheGameInfo)
		{
			const AsciiString map = TheGameInfo->getMap(), leaf = TheGameState->getMapLeafName(portable);
			for (const AsciiString &file : {map, GetPreviewFromMap(map), GetINIFromMap(map), GetSoloINIFromMap(map), GetStrFileFromMap(map)})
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
	uint32_t m_match = 0, m_host = 0;
	// for the report
	SlotState m_state0[MAX_SLOTS] = {}; int m_teams[MAX_SLOTS] = {}; AsciiString m_map; unsigned m_money = 0; bool m_limited = false, m_told = false;
	uint32_t m_crcTurn = 0, m_crc = 0; Clock::time_point m_reported;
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

// ---- quick match, see zhe_quick.h
namespace
{
std::unique_ptr<QuickPairing> s_quick;
int64_t s_quickAsked = 0; // since then the server could have answered, see quickStep
std::map<uint32_t, AsciiString> s_quickMaps; // those that the player allows, by their checksum

int64_t milliseconds() { return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count(); }
uint32_t checksum(const std::string &text) { uint32_t h = 2166136261u; for (const char c : text) h = (h ^ (uint8_t)c) * 16777619u; return h; }
uint32_t checksumOf(const MapMetaData &map)
{
	std::string name = map.m_fileName.str(); name = name.substr(name.find_last_of("\\/") + 1);
	for (char &c : name) c = (char)tolower((unsigned char)c);
	return checksum(name + "/" + std::to_string(map.m_filesize) + "/" + std::to_string(map.m_CRC));
}

bool armyExists(int army)
{
	if (army == PLAYERTEMPLATE_RANDOM) return true;
	const PlayerTemplate *t = army >= 0 && army < ThePlayerTemplateStore->getPlayerTemplateCount() ? ThePlayerTemplateStore->getNthPlayerTemplate(army) : nullptr;
	return t && !t->getStartingBuilding().isEmpty() && t->getName().compareNoCase("FactionBossGeneral") != 0;
}

std::vector<uint32_t> seatsOf(const QuickMatch &m) { std::vector<uint32_t> seats(MAX_SLOTS, 0); for (int i = 0; i < 2; ++i) seats[i] = m.players[i].address; return seats; }

void makePairing()
{
	QuickPairing::World w;
	w.send = [](uint32_t to, const Bytes &data) { if (s_server) s_server->send(to, data.data(), data.size()); };
	w.random = [] { static std::random_device device; return (uint64_t)device() << 32 | device(); };
	w.armyExists = armyExists;
	w.make = [](const QuickMatch &m) { if (s_server) s_server->startMatch(m.number, seatsOf(m)); }; // the connection repeats it by itself until the server answers
	w.made = [](const QuickMatch &m) { lockstep::RoomClient::Seats seats; return s_server && s_server->seats(m.number, m.players[0].address, seats); };
	s_quick = std::make_unique<QuickPairing>(std::move(w));
}

void startQuick(const QuickMatch &m)
{
	LANGameSlot players[2];
	for (int i = 0; i < 2; ++i)
	{
		UnicodeString name; for (const char16_t c : m.players[i].name) name.concat((WideChar)c);
		if (i == 1 && m.players[0].name == m.players[1].name) { name.truncateTo((Int)QuickPairing::kMaxName - 2); name.concat(L" 2"); }
		players[i].setState(SLOT_PLAYER, name, m.players[i].address);
		players[i].setPlayerTemplate(m.players[i].army);
	}
	s_quickMatch = m.number;
	static_cast<LANAPI *>(TheLAN)->startQuickMatch(s_quickMaps[m.map], players, (Int)m.number, m.rate);
	s_quickMatch = 0;
}

bool quickSearch(int army, const std::vector<std::string> &maps)
{
	if (!s_server || !s_quick || !TheLAN || TheNetwork || !armyExists(army)) return false;
	QuickWish wish;
	wish.build = build(); wish.version = checksum(zheVersion()); wish.army = army; wish.rate = OptionPreferences().getNativeSimulationRate() == 60 ? 60 : 30;
	const UnicodeString name = TheLAN->GetMyName();
	for (int i = 0; i < name.getLength(); ++i) wish.name += (char16_t)name.getCharAt(i);
	s_quickMaps.clear();
	for (const std::string &file : maps) if (const MapMetaData *map = TheMapCache->findMap(file.c_str())) { const uint32_t sum = checksumOf(*map); s_quickMaps[sum] = map->m_fileName; wish.maps.push_back(sum); }
	if (wish.maps.empty()) return false;
	s_quick->search(s_server->address(), wish, milliseconds());
	s_quickAsked = milliseconds();
	return true;
}

bool quickCancel() { return !s_quick || s_quick->cancel(); }

HostApp::Quick quickStep()
{
	HostApp::Quick now;
	if (!s_server || !s_quick) return now;
	s_quick->step(milliseconds());
	// An older server never says that a match exists, so nobody would ever begin. Shorter than the count-down: until then the search can end.
	if (s_server->answers() || !s_server->here()) s_quickAsked = milliseconds();
	else if (milliseconds() - s_quickAsked > 5000 && s_quick->state() != QuickPairing::IDLE && s_quick->cancel()) { now.oldServer = true; return now; }
	now.connected = s_server->here(); now.looking = s_quick->looking(); now.seconds = (int)((milliseconds() - s_quick->since()) / 1000); now.left = (int)((s_quick->left() + 999) / 1000);
	const QuickPairing::State state = s_quick->state();
	now.state = state == QuickPairing::SEARCHING ? HostApp::QUICK_SEARCHING : state == QuickPairing::COUNTING ? HostApp::QUICK_COUNTING : state == QuickPairing::FINAL ? HostApp::QUICK_FINAL : state == QuickPairing::PLAY ? HostApp::QUICK_STARTED : HostApp::QUICK_OFF;
	if (state < QuickPairing::COUNTING) return now;
	const QuickMatch match = s_quick->match(); const QuickMatch::Player &other = match.players[match.players[0].address == s_server->address()];
	lockstep::Person me, they; const bool known = s_server->who(s_server->address(), me), theyToo = s_server->who(other.address, they);
	now.rated = known && theyToo; now.opponent = other.name;
	if (state == QuickPairing::PLAY)
	{
		printf("ZHE quick match %08X\n", match.number); fflush(stdout);
		makePairing(); // for the next search
		startQuick(match);
	}
	return now;
}
} // namespace

ZheOnline zheOnline()
{
	std::lock_guard<std::mutex> hold(s_accountLock);
	const ZheOnline now = s_online;
	s_online.wish = 0; s_online.key.clear();
	return now;
}

void zheAccount(int state, const std::string &name, int uploads, const std::string &message)
{
	std::lock_guard<std::mutex> hold(s_accountLock);
	s_account.there = true; s_account.state = (HostApp::AccountState)state; s_account.name = name; s_account.uploads = uploads;
	if (!message.empty()) { s_account.message = message; ++s_account.messages; }
}

void zheTicket(std::vector<uint8_t> ticket) { std::lock_guard<std::mutex> hold(s_accountLock); s_ticket = std::move(ticket); s_newTicket = true; }

void zheAccountStep()
{
	std::lock_guard<std::mutex> hold(s_accountLock);
	s_online.playing = TheNetwork != nullptr;
	s_online.connection.clear();
	if (s_server && s_public)
	{
		char hex[17]; snprintf(hex, sizeof hex, "%016llx", (unsigned long long)s_server->connection());
		s_online.connection = hex;
		if (s_newTicket) { s_server->ticket(s_ticket); s_newTicket = false; }
	}
	s_online.known = s_server ? s_server->known() : -1;
	if (!s_reportEnds || TheNetwork || TheRecorder->getMode() == RECORDERMODETYPE_RECORD) return;
	s_reportEnds = false;
	zheLastRecording(s_online.replay); s_online.ended = true;
	s_online.key = s_reported; // once more, now with the replay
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
	makePairing();
	TheHostApp.lobbyAddress = s_server->address();
	TheHostApp.account = [] { std::lock_guard<std::mutex> hold(s_accountLock); s_account.people = s_server ? s_server->peopleChanged() : 0; return s_account; };
	TheHostApp.accountWish = [](HostApp::AccountWish wish) { std::lock_guard<std::mutex> hold(s_accountLock); s_online.wish = wish; };
	TheHostApp.signedInAs = [](unsigned address, std::string &name) { lockstep::Person p; if (!s_server || !s_server->who(address, p)) return false; name = p.name; return true; };
	TheHostApp.lobbySend = [](unsigned to, const unsigned char *data, unsigned size) { s_server->send(to, data, size); };
	TheHostApp.lobbyReceive = [](unsigned &from, unsigned char *data, unsigned size) {
		for (;;)
		{
			uint32_t sender = 0; const int n = s_server->receive(sender, data, size); from = sender;
			if (n <= 0 || !QuickPairing::ours(data, (size_t)n)) return n;
			s_quick->receive(sender, data, (size_t)n, milliseconds());
		}
	};
	TheHostApp.quickSearch = quickSearch; TheHostApp.quickCancel = quickCancel; TheHostApp.quickStep = quickStep;
	return true;
}

bool zheGoOnline(bool online)
{
	s_server.reset(); TheHostApp.lobbyAddress = 0; s_public = online;
	if (!online) return true;
	const char *other = getenv("ZHE_ONLINE"); // for tests
	if (!zheUseServer(other ? other : "coldwake.personal.isik-kaplan.com:8089", "everybody")) return false;
	for (int i = 0; i < 60; ++i) { if (s_server->here()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(50)); }
	s_server.reset(); TheHostApp.lobbyAddress = 0;
	return false;
}
