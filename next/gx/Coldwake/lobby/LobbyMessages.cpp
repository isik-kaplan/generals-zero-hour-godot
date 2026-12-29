/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// What the lobby sends and what it believes of the messages that arrive. See Lobby.h.

#include "PreRTS.h"
#include "lobby/Lobby.h"
#include "lobby/LobbyCheck.h"
#include "lobby/SettingsText.h"

#include "Common/GlobalData.h"
#include "Common/HostApp.h"
#include "Common/QuotedPrintable.h"
#include "Common/UserPreferences.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/LANInterfaceDevice.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/SimulationRules.h"

#include <cstddef>
#include <cstring>

static const UnsignedShort kPort = 8086;
static const Int kMostGames = 100;

// ---- texts of 16 bit letters

void CopyWcharToWindowsWideChar(WideCharWindows *dest, const WideChar *src, UnsignedInt len)
{
	UnsignedInt i = 0;
	for (; i < len && src[i]; ++i)
		dest[i] = (WideCharWindows)src[i];
	for (; i <= len; ++i)
		dest[i] = 0;
}

wchar_t *GetWindowsWideCharAsWchar(WideCharWindows *src)
{
	static wchar_t text[MAX_COMPUTERNAME_LENGTH];
	Int i = 0;
	for (; i < MAX_COMPUTERNAME_LENGTH - 1 && src[i]; ++i)
		text[i] = src[i];
	text[i] = 0;
	return text;
}

template <size_t N>
static UnicodeString textOf(const WideCharWindows (&from)[N])
{
	WideChar text[N + 1];
	size_t i = 0;
	for (; i < N && from[i]; ++i)
		text[i] = from[i];
	text[i] = 0;
	return UnicodeString(text);
}

// ---- a room of 60 steps a second that would also play at 30 says so behind the end of the settings text

static const char kFlexible[] = "GX60";
static const size_t kFlexibleAt = sizeof(LANMessage::GameInfo.options) - sizeof(kFlexible) - sizeof(uint32_t);

void LANMessage::offerFallback()
{
	if (!memchr(GameInfo.options, 0, kFlexibleAt))
		return; // no room left
	memcpy(GameInfo.options + kFlexibleAt, kFlexible, sizeof(kFlexible));
	memcpy(GameInfo.options + kFlexibleAt + sizeof(kFlexible), &native60Profile, sizeof(native60Profile));
	setSimulationRate(BaseFps);
}

Int LANMessage::advertisedSimulationRate(Int length) const
{
	if (length != legacySize())
		return length == sizeof(LANMessage) && simulationProfile == native60Profile ? 60 : 0;
	if (messageType != MSG_GAME_ANNOUNCE || !memchr(GameInfo.options, 0, kFlexibleAt) || memcmp(GameInfo.options + kFlexibleAt, kFlexible, sizeof(kFlexible)) != 0)
		return BaseFps;
	uint32_t profile;
	memcpy(&profile, GameInfo.options + kFlexibleAt + sizeof(kFlexible), sizeof(profile));
	return profile == native60Profile ? 60 : 0;
}

// ---- the start carries a sum of the settings in bytes that no earlier build looks at

struct StartSum
{
	uint32_t mark, sum;
};
static const uint32_t kStartMark = 0x4D55535A;
static const size_t kStartSumAt = offsetof(LANMessage, StartTimer) + sizeof(LANMessage::StartTimer);

void Lobby::stampStart(LANMessage &msg, Int seconds)
{
	msg.StartTimer.seconds = seconds;
	msg.StartTimer.fallbackProfile = LANMessage::native60Profile;
	msg.StartTimer.roomSeed = m_currentGame->getSeed();
	const StartSum sum = { kStartMark, lobby::sumOf(*m_currentGame) };
	memcpy((char *)&msg + kStartSumAt, &sum, sizeof(sum));
}

// ---- sending

LANMessage Lobby::message(LANMessage::Type type)
{
	LANMessage msg;
	memset(&msg, 0, sizeof(msg)); // nothing else from this computer's memory goes out
	msg.messageType = type;
	fillInLANMessage(&msg);
	return msg;
}

void Lobby::fillInLANMessage(LANMessage *msg)
{
	if (!msg)
		return;
	CopyWcharToWindowsWideChar(msg->name, m_name.str(), ARRAY_SIZE(msg->name) - 1);
	strlcpy(msg->userName, m_userName.str(), ARRAY_SIZE(msg->userName));
	strlcpy(msg->hostName, m_hostName.str(), ARRAY_SIZE(msg->hostName));
	msg->setSimulationRate(m_currentGame ? m_currentGame->getSimulationRate() : BaseFps);
}

static Bool isForRoom(LANMessage::Type type)
{
	switch (type)
	{
	case LANMessage::MSG_GAME_OPTIONS:
	case LANMessage::MSG_GAME_START:
	case LANMessage::MSG_GAME_START_TIMER:
	case LANMessage::MSG_REQUEST_GAME_LEAVE:
	case LANMessage::MSG_SET_ACCEPT:
	case LANMessage::MSG_MAP_AVAILABILITY:
	case LANMessage::MSG_CHAT:
	case LANMessage::MSG_INACTIVE:
		return true;
	default:
		return false;
	}
}

// to: also directly to this address. only60: an answer for one browser that knows only rooms of 60.
// replyFrom: Direct Connect believes only the address that the guest has typed, so with several connections it is sent from there too.
void Lobby::send(LANMessage &msg, UnsignedInt to, Bool only60, UnsignedInt replyFrom)
{
	if (msg.messageType == LANMessage::MSG_GAME_ANNOUNCE && !only60 && m_currentGame && m_currentGame->canFallBack())
		msg.offerFallback();
	const UnsignedByte *data = (const UnsignedByte *)&msg;
	const Int size = msg.wireSize();
	const Bool room = m_currentGame && !m_inLobby && isForRoom(msg.messageType);
	const UnsignedInt from = room ? m_localIP : 0; // the others know this player by the address of the seat

	if (to)
	{
		m_transport->queueSendFrom(from, to, kPort, data, size);
		if (replyFrom)
		{
#ifndef _WIN32
			UnsignedInt own[2];
			if (LANInterfaceDevice::getLocalHostAddresses(own, ARRAY_SIZE(own)) > 1)
				m_transport->queueSendFrom(replyFrom, to, kPort, data, size);
#endif
			return;
		}
		if (only60 && msg.messageType == LANMessage::MSG_GAME_ANNOUNCE)
			return;
	}

	if (room || (m_currentGame && m_currentGame->getIsDirectConnect()))
	{
		const Int own = m_currentGame->getLocalSlotNum();
		Bool sent = false;
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			const GameSlot *seat = m_currentGame->getConstSlot(i);
			if (i == own || !seat->isHuman())
				continue;
			m_transport->queueSendFrom(from, seat->getIP(), kPort, data, size);
			sent = true;
		}
		if (!sent)
			m_transport->queueSend(m_broadcastAddr, kPort, data, size);
		return;
	}

	// To everybody: through every connection, so that it does not matter which one was chosen in the options.
	const Bool looking = msg.messageType == LANMessage::MSG_REQUEST_LOCATIONS || msg.messageType == LANMessage::MSG_GAME_ANNOUNCE || msg.messageType == LANMessage::MSG_LOBBY_ANNOUNCE;
	UnsignedInt nets[8];
	const Int count = TheHostApp.lobbyAddress ? 0 : LANInterfaceDevice::getSubnetBroadcastAddresses(looking ? 0 : m_localIP, nets, ARRAY_SIZE(nets));
	for (Int i = 0; i < count; ++i)
		m_transport->queueSend(nets[i], kPort, data, size);
	if (count <= 0)
		m_transport->queueSend(m_broadcastAddr, kPort, data, size);
	sendToPeers(msg, to);
}

// Addresses from the options, for tunnels that carry no broadcasts.
void Lobby::sendToPeers(LANMessage &msg, UnsignedInt except)
{
	for (Int i = 0; i < m_discoveryPeers.getCount(); ++i)
	{
		const UnsignedInt peer = m_discoveryPeers.getPeer(i);
		if (peer != except && peer != m_localIP && !LANInterfaceDevice::isLocalHostAddress(peer))
			m_transport->queueSend(peer, kPort, (const UnsignedByte *)&msg, msg.wireSize());
	}
}

Bool Lobby::describeGame(LANMessage &msg)
{
	if (!m_currentGame || !(AmIHost() || (m_currentGame->isGameInProgress() && TheNetwork && TheNetwork->isPacketRouter())))
		return false;
	const AsciiString text = GameInfoToAsciiString(m_currentGame);
	if (text.isEmpty())
		return false;
	CopyWcharToWindowsWideChar(msg.GameInfo.gameName, m_currentGame->getName().str(), ARRAY_SIZE(msg.GameInfo.gameName) - 1);
	strlcpy(msg.GameInfo.options, text.str(), ARRAY_SIZE(msg.GameInfo.options));
	msg.GameInfo.inProgress = m_currentGame->isGameInProgress();
	msg.GameInfo.isDirectConnect = m_currentGame->getIsDirectConnect();
	return true;
}

void Lobby::tellSettings(UnsignedInt to)
{
	const AsciiString settings = GenerateGameOptionsString();
	if (settings.isEmpty())
		return;
	LANMessage msg = message(LANMessage::MSG_GAME_OPTIONS);
	msg.GameOptions.fallbackProfile = LANMessage::native60Profile;
	msg.GameOptions.roomSeed = m_currentGame->getSeed();
	strlcpy(msg.GameOptions.options, settings.str(), ARRAY_SIZE(msg.GameOptions.options));
	m_transport->queueSendFrom(m_localIP, to, kPort, (const UnsignedByte *)&msg, msg.wireSize());
}

// ---- arriving. The sender chooses every byte, so the message is copied, its texts get an end and its values a sane range.

template <class T>
static void limit(T &value, uint32_t values, T otherwise)
{
	uint32_t raw;
	static_assert(sizeof(raw) == sizeof(value), "an enum of 32 bits");
	memcpy(&raw, &value, sizeof(raw));
	if (raw >= values)
		value = otherwise;
}

static void makeBool(Bool &value)
{
	unsigned char raw;
	memcpy(&raw, &value, 1);
	value = raw != 0;
}

template <class T, size_t N>
static void endText(T (&text)[N])
{
	text[N - 1] = 0;
}

static Bool clean(LANMessage &msg)
{
	endText(msg.name);
	endText(msg.userName);
	endText(msg.hostName);
	switch (msg.messageType)
	{
	case LANMessage::MSG_GAME_ANNOUNCE:
		endText(msg.GameInfo.gameName);
		endText(msg.GameInfo.options);
		makeBool(msg.GameInfo.inProgress);
		makeBool(msg.GameInfo.isDirectConnect);
		break;
	case LANMessage::MSG_REQUEST_JOIN:
	case LANMessage::MSG_REQUEST_JOIN_60HZ:
		endText(msg.GameToJoin.serial);
		break;
	case LANMessage::MSG_JOIN_ACCEPT:
		endText(msg.GameJoined.gameName);
		break;
	case LANMessage::MSG_JOIN_DENY:
		endText(msg.GameNotJoined.gameName);
		limit(msg.GameNotJoined.reason, LANAPIInterface::RET_DATA_MISMATCH + 1, LANAPIInterface::RET_UNKNOWN);
		if (msg.GameNotJoined.reason == LANAPIInterface::RET_OK) // would open the room without a game
			msg.GameNotJoined.reason = LANAPIInterface::RET_UNKNOWN;
		break;
	case LANMessage::MSG_SET_ACCEPT:
		endText(msg.Accept.gameName);
		makeBool(msg.Accept.isAccepted);
		break;
	case LANMessage::MSG_MAP_AVAILABILITY:
		endText(msg.MapStatus.gameName);
		makeBool(msg.MapStatus.hasMap);
		break;
	case LANMessage::MSG_CHAT:
		endText(msg.Chat.gameName);
		endText(msg.Chat.message);
		limit(msg.Chat.chatType, LANAPIInterface::LANCHAT_SYSTEM, LANAPIInterface::LANCHAT_NORMAL); // nobody else speaks for the system
		break;
	case LANMessage::MSG_GAME_OPTIONS:
		if (!memchr(msg.GameOptions.options, 0, sizeof(msg.GameOptions.options)))
			return false; // cut off somewhere, so not to be trusted
		break;
	default:
		break;
	}
	return true;
}

void Lobby::take(const UnsignedByte *data, Int length, UnsignedInt from)
{
	if (!from || (length != LANMessage::legacySize() && length != (Int)sizeof(LANMessage)))
		return;
	LANMessage msg;
	memset(&msg, 0, sizeof(msg));
	memcpy(&msg, data, length);
	uint32_t type;
	memcpy(&type, &msg.messageType, sizeof(type));
	if (type > LANMessage::MSG_REQUEST_JOIN_60HZ)
		return;
	const Int rate = msg.advertisedSimulationRate(length); // before cleaning: the mark of a flexible room ends where the text must end
	if (!clean(msg))
		return;
	if (m_currentGame && !belongsToRoom(msg, rate, from))
		return;

	switch (msg.messageType)
	{
	case LANMessage::MSG_REQUEST_LOCATIONS:
		askedWhere(msg, from, rate);
		break;
	case LANMessage::MSG_REQUEST_GAME_INFO:
	{
		LANMessage answer = message(LANMessage::MSG_GAME_ANNOUNCE);
		if (describeGame(answer))
			send(answer, from, rate == 60, m_localIP);
		break;
	}
	case LANMessage::MSG_GAME_ANNOUNCE:
		heardOfGame(msg, from, rate);
		break;
	case LANMessage::MSG_LOBBY_ANNOUNCE:
		heardOfPlayer(msg, from);
		break;
	case LANMessage::MSG_REQUEST_JOIN:
	case LANMessage::MSG_REQUEST_JOIN_60HZ:
		askedToJoin(msg, from, rate);
		break;
	case LANMessage::MSG_JOIN_ACCEPT:
		letIn(msg, from, rate);
		break;
	case LANMessage::MSG_JOIN_DENY:
		refused(msg);
		break;
	case LANMessage::MSG_REQUEST_GAME_LEAVE:
		left(msg, from);
		break;
	case LANMessage::MSG_REQUEST_LOBBY_LEAVE:
		if (m_inLobby)
			forgetPlayer(LookupPlayer(from));
		break;
	case LANMessage::MSG_CHAT:
		said(msg, from);
		break;
	default:
	{
		const Int seat = inRoom() && !m_starting ? seatOf(from) : -1;
		if (seat < 0)
		{
			// Somebody who was sent away and does not know it yet: the settings show that they have no seat.
			if (inRoom() && AmIHost() && msg.messageType == LANMessage::MSG_GAME_OPTIONS && strcmp(msg.GameOptions.options, "HELLO") == 0)
				tellSettings(from);
			break;
		}
		if (msg.messageType == LANMessage::MSG_SET_ACCEPT)
			OnAccept(from, msg.Accept.isAccepted);
		else if (msg.messageType == LANMessage::MSG_MAP_AVAILABILITY && msg.MapStatus.mapCRC == lobby::sumOfMapName(m_currentGame->getMap()))
			OnHasMap(from, msg.MapStatus.hasMap);
		else if (msg.messageType == LANMessage::MSG_GAME_OPTIONS)
			OnGameOptions(from, seat, AsciiString(msg.GameOptions.options));
		else if (msg.messageType == LANMessage::MSG_INACTIVE)
			inactive(from);
		else if (seat == 0 && msg.messageType == LANMessage::MSG_GAME_START_TIMER && msg.StartTimer.seconds >= 0 && msg.StartTimer.seconds <= 60)
			OnGameStartTimer(msg.StartTimer.seconds);
		else if (seat == 0 && msg.messageType == LANMessage::MSG_GAME_START)
			started(msg);
	}
	}
}

// Whether a message fits to the current room: its speed and, where one is given, the room's number. The host may go down to 30
// steps a second once, before the match; the message that does it must hold complete settings of this room.
Bool Lobby::belongsToRoom(const LANMessage &msg, Int rate, UnsignedInt from)
{
	LANGameInfo &room = *m_currentGame;
	if (!isForRoom(msg.messageType) || msg.messageType == LANMessage::MSG_CHAT)
		return true;
	if (msg.messageType == LANMessage::MSG_GAME_START || msg.messageType == LANMessage::MSG_GAME_START_TIMER)
		return rate == room.getSimulationRate() && (msg.StartTimer.fallbackProfile != LANMessage::native60Profile || msg.StartTimer.roomSeed == room.getSeed());
	if (msg.messageType != LANMessage::MSG_GAME_OPTIONS)
		return rate == room.getSimulationRate();

	const Bool stamped = msg.GameOptions.fallbackProfile == LANMessage::native60Profile;
	if (stamped && msg.GameOptions.roomSeed != room.getSeed())
		return false;
	if (rate == room.getSimulationRate())
		return true;
	if (!stamped || rate != BaseFps || !room.canFallBack() || m_starting || from != room.getHostIP() || AmIHost())
		return false;
	LANGameInfo next;
	if (!lobby::read(&next, msg.GameOptions.options, BaseFps, lobby::NETWORK) || next.getSeed() != room.getSeed() || next.getHostIP() != from)
		return false;
	room.setSimulationRate(BaseFps);
	room.setCRCInterval(next.getCRCInterval(), GameInfo::retailCRCInterval);
	room.resetAccepted();
	return true;
}

// ---- finding each other

void Lobby::askedWhere(const LANMessage &msg, UnsignedInt from, Int rate)
{
	if (m_inLobby)
	{
		LANMessage answer = message(LANMessage::MSG_LOBBY_ANNOUNCE);
		send(answer, from);
		m_lastResendTime = timeGetTime(); // stands for the next regular one
		if (LANPlayer *own = LookupPlayer(m_localIP))
			own->setLastHeard(m_lastResendTime);
		heardOfPlayer(msg, from);
	}
	else if (AmIHost())
	{
		LANMessage answer = message(LANMessage::MSG_GAME_ANNOUNCE);
		if (describeGame(answer))
			send(answer, from, rate == 60);
	}
}

void Lobby::heardOfPlayer(const LANMessage &msg, UnsignedInt from)
{
	const UnicodeString name = textOf(msg.name);
	if (m_inLobby && lobby::isGoodName(name))
		meetPlayer(from, name, msg.hostName, msg.userName);
}

void Lobby::heardOfGame(const LANMessage &msg, UnsignedInt from, Int rate)
{
	const UnicodeString name = textOf(msg.GameInfo.gameName);
	if (!m_inLobby || !lobby::isGoodName(name))
		return;
	LANGameInfo *known = LookupGame(name);
	if (m_pendingAction == ACT_JOIN && name.compare(m_joinName) == 0) // what was asked for must not change now
	{
		if (known && from == m_joinHost)
			known->setLastHeard(timeGetTime());
		return;
	}

	LANGameInfo *game = NEW LANGameInfo;
	game->setName(name);
	game->setSimulationRate(rate);
	Int count = 0;
	for (LANGameInfo *g = m_games; g; g = g->getNext())
		++count;
	// Only the one who announced a game first may change it, except that the host's own address counts more than any other.
	const auto announcer = known ? m_announcers.find(known) : m_announcers.end();
	Bool ok = (known || count < kMostGames) && ParseGameOptionsString(game, AsciiString(msg.GameInfo.options));
	if (ok && known && announcer != m_announcers.end() && announcer->second != from)
		ok = game->getHostIP() == from && announcer->second != known->getHostIP();
	if (!ok)
	{
		delete game;
		return;
	}
	if (known) // the lists on the screen point to the game, so it stays the same object
	{
		delete game;
		game = known;
		game->setSimulationRate(rate);
		ParseGameOptionsString(game, AsciiString(msg.GameInfo.options));
	}
	else
	{
		LANGameInfo *before = nullptr;
		for (LANGameInfo *g = m_games; g && g->getName().compareNoCase(name) <= 0; g = g->getNext())
			before = g;
		game->setNext(before ? before->getNext() : m_games);
		if (before)
			before->setNext(game);
		else
			m_games = game;
	}
	m_announcers[game] = from;
	game->setGameInProgress(msg.GameInfo.inProgress);
	game->setIsDirectConnect(msg.GameInfo.isDirectConnect);
	game->setLastHeard(timeGetTime());
	m_gamesChanged = true;
	if (m_pendingAction == ACT_JOINDIRECTCONNECT && from == m_directConnectRemoteIP)
		RequestGameJoin(game, from);
}

// ---- joining

void Lobby::askedToJoin(const LANMessage &msg, UnsignedInt from, Int rate)
{
	if (msg.GameToJoin.gameIP != m_localIP && !LANInterfaceDevice::isLocalHostAddress(msg.GameToJoin.gameIP))
		return; // to another host
	LANMessage answer = message(LANMessage::MSG_JOIN_DENY);
	const auto deny = [&](ReturnType reason)
	{
		if (m_currentGame)
			CopyWcharToWindowsWideChar(answer.GameNotJoined.gameName, m_currentGame->getName().str(), ARRAY_SIZE(answer.GameNotJoined.gameName) - 1);
		answer.GameNotJoined.gameIP = msg.GameToJoin.gameIP; // the address that the guest asked for
		answer.GameNotJoined.playerIP = from;
		answer.GameNotJoined.reason = reason;
		send(answer, from);
	};
	if (m_inLobby || !m_currentGame || !AmIHost())
		return deny(RET_GAME_GONE);
	LANGameInfo &room = *m_currentGame;
	if (room.isGameInProgress() || m_starting)
		return deny(RET_GAME_STARTED);

	// The speed. A late request for 60 may find the room at 30: then it only confirms a seat that is already there.
	const Bool flexible = msg.GameToJoin.fallbackProfile == LANMessage::native60Profile;
	const Bool sameRoom = msg.GameToJoin.roomSeed == room.getSeed();
	const Bool late = flexible && rate == 60 && room.getSimulationRate() == BaseFps;
	if (!rate || (flexible && !sameRoom) || msg.messageType != LANMessage::joinRequest(rate)
		|| (rate != room.getSimulationRate() && !(rate == BaseFps && room.canFallBack()) && !late))
		return deny(msg.messageType == LANMessage::MSG_REQUEST_JOIN ? RET_CRC_MISMATCH : RET_SIMULATION_MISMATCH);

	const UnicodeString name = textOf(msg.name);
	Bool compare = true;
#if defined(RTS_DEBUG)
	compare = TheGlobalData->m_netMinPlayers > 0;
#endif
	const Bool sameRules = msg.GameToJoin.exeCRC == simulationRulesStamp();
	if (compare && (!sameRules || msg.GameToJoin.iniCRC != TheGlobalData->m_iniCRC))
	{
		deny(sameRules ? RET_DATA_MISMATCH : RET_CRC_MISMATCH);
		static UnsignedInt toldAbout = 0, toldAt = 0; // the request comes twice, directly and as a broadcast
		if (toldAbout == from && timeGetTime() - toldAt <= 5000)
			return;
		toldAbout = from;
		toldAt = timeGetTime();
		fprintf(stderr, "ZHE join refused: rules %08X, here %08X, game data %08X, here %08X\n", msg.GameToJoin.exeCRC, simulationRulesStamp(), msg.GameToJoin.iniCRC,
			TheGlobalData->m_iniCRC);
		UnicodeString text;
		text.format(sameRules ? L"%ls could not join: their game files (INI) are different from yours." : L"%ls could not join: they have a different version of the game.",
			lobby::isGoodName(name) ? name.str() : L"?");
		tellSystem(text);
		return;
	}
	if (!lobby::isGoodName(name))
		return deny(RET_DUPLICATE_NAME); // the only reason about names that every build knows

	// One seat for each address. Who comes back under another name gets the old seat.
	Int seat = seatOf(from);
	for (Int i = 0; i < MAX_SLOTS; ++i)
		if (i != seat && room.getLANSlot(i)->isHuman() && room.getLANSlot(i)->getName().compare(name) == 0)
			return deny(RET_DUPLICATE_NAME);
	const Bool again = seat > 0 && room.getLANSlot(seat)->getName().compare(name) == 0;
	if (!again)
	{
		if (late)
			return deny(RET_SIMULATION_MISMATCH);
		for (Int i = 1; i < MAX_SLOTS && seat < 0; ++i)
			if (room.getLANSlot(i)->isOpen())
				seat = i;
		if (seat < 0)
			return deny(RET_GAME_FULL);
		if (room.canFallBack())
		{
			if (rate == BaseFps)
			{
				room.setSimulationRate(BaseFps);
				room.setCRCInterval(networkCRCIntervalForRate(BaseFps), GameInfo::retailCRCInterval);
				answer.setSimulationRate(BaseFps);
			}
			else if (!flexible)
				room.allowFallback(false);
		}
	}

	answer.messageType = LANMessage::MSG_JOIN_ACCEPT;
	CopyWcharToWindowsWideChar(answer.GameJoined.gameName, room.getName().str(), ARRAY_SIZE(answer.GameJoined.gameName) - 1);
	answer.GameJoined.slotPosition = seat;
	answer.GameJoined.gameIP = msg.GameToJoin.gameIP;
	answer.GameJoined.playerIP = from;
	answer.GameJoined.rules = simulationRulesStamp();
	if (late)
	{
		answer.GameJoined.fallbackProfile = LANMessage::native60Profile;
		answer.GameJoined.roomSeed = room.getSeed();
	}
	if (again)
	{
		room.getLANSlot(seat)->setLastHeard(timeGetTime());
		send(answer, from);
		return sendSettings();
	}
	LANGameSlot guest;
	guest.setState(SLOT_PLAYER, name, from);
	guest.setPort(NETWORK_BASE_PORT_NUMBER);
	guest.setLastHeard(timeGetTime());
	guest.setSerial(msg.GameToJoin.serial);
	room.setSlot(seat, guest);
	send(answer, from); // before the settings, which only somebody in the room understands
	OnPlayerJoin(seat, name);
}

static Bool isOurs(UnsignedInt address, UnsignedInt own)
{
	return address == own || LANInterfaceDevice::isLocalHostAddress(address);
}

void Lobby::letIn(const LANMessage &msg, UnsignedInt from, Int rate)
{
	const auto &yes = msg.GameJoined;
	if (m_pendingAction != ACT_JOIN || !isOurs(yes.playerIP, m_localIP) || yes.gameIP != m_joinHost || textOf(yes.gameName).compare(m_joinName) != 0
		|| yes.slotPosition <= 0 || yes.slotPosition >= MAX_SLOTS)
		return;
	if (yes.rules != simulationRulesStamp()) // an older host lets everybody in: step out again
	{
		fprintf(stderr, "ZHE left the room: the host's rules are %08X, here %08X\n", yes.rules, simulationRulesStamp());
		LANMessage goodbye = message(LANMessage::MSG_REQUEST_GAME_LEAVE);
		goodbye.setSimulationRate(rate);
		CopyWcharToWindowsWideChar(goodbye.GameToLeave.gameName, m_joinName.str(), ARRAY_SIZE(goodbye.GameToLeave.gameName) - 1);
		send(goodbye, from);
		endAction();
		return OnGameJoin(RET_CRC_MISMATCH, nullptr);
	}
	LANGameInfo *room = LookupGame(m_joinName);
	const Bool slower = rate == BaseFps && m_joinRate == 60 && yes.fallbackProfile == LANMessage::native60Profile && room && yes.roomSeed == room->getSeed();
	if (!room || room->getHostIP() != m_joinHost || room->getSimulationRate() != m_joinRate || !rate || (rate != m_joinRate && !slower))
	{
		endAction();
		return OnGameJoin(RET_SIMULATION_MISMATCH, nullptr);
	}
	if (slower)
	{
		room->setSimulationRate(BaseFps);
		room->setCRCInterval(networkCRCIntervalForRate(BaseFps), GameInfo::retailCRCInterval);
	}
	// The host knows this computer by another of its addresses: use that one. Not SetLocalIP, which would empty the buffers being read.
	if (LANInterfaceDevice::isRealLocalInterfaceAddress(yes.playerIP))
		m_localIP = yes.playerIP;

	m_currentGame = room;
	m_inLobby = m_starting = false;
	room->setLocalIP(m_localIP);
	room->allowFallback(true);
	const AsciiString settings = GameInfoToAsciiString(room);
	room->enterGame(); // forgets them
	ParseAsciiStringToGameInfo(room, settings, rate);
	room->setLastHeard(timeGetTime());

	LANGameSlot own;
	own.setState(SLOT_PLAYER, m_name, m_localIP);
	own.setPort(NETWORK_BASE_PORT_NUMBER);
	own.setLogin(m_userName);
	own.setHost(m_hostName);
	room->setSlot(yes.slotPosition, own);
	room->getLANSlot(0)->setHost(AsciiString(msg.hostName));
	room->getLANSlot(0)->setLogin(AsciiString(msg.userName));

	LANPreferences preferences;
	AsciiString entry;
	entry.format("%d.%d.%d.%d:%s", PRINTF_IP_AS_4_INTS(from), UnicodeStringToQuotedPrintable(room->getSlot(0)->getName()).str());
	preferences["RemoteIP0"] = entry;
	preferences.write();
	endAction();
	OnGameJoin(RET_OK, room);
}

void Lobby::refused(const LANMessage &msg)
{
	if (m_pendingAction != ACT_JOIN || !isOurs(msg.GameNotJoined.playerIP, m_localIP) || msg.GameNotJoined.gameIP != m_joinHost)
		return;
	endAction();
	OnGameJoin(msg.GameNotJoined.reason, LookupGame(m_joinName));
}

// ---- in the room

void Lobby::left(const LANMessage &msg, UnsignedInt from)
{
	if (m_inLobby) // earlier builds do not say which game, but nobody can close the game of another
	{
		for (LANGameInfo *game = m_games, *next; game; game = next)
		{
			next = game->getNext();
			const auto announcer = m_announcers.find(game);
			const Bool joining = m_pendingAction == ACT_JOIN && game->getName().compare(m_joinName) == 0;
			if (!joining && announcer != m_announcers.end() && announcer->second == from)
				dropGame(game);
		}
		return;
	}
	const Int seat = inRoom() && !m_starting ? seatOf(from) : -1;
	if (seat == 0)
		hostLeft();
	else if (seat > 0 && AmIHost())
		seatLeft(seat);
}

void Lobby::inactive(UnsignedInt from)
{
	const Int seat = seatOf(from);
	if (!AmIHost() || seat <= 0 || m_gameStartTime)
		return;
	m_currentGame->getSlot(seat)->unAccept();
	sendSettings();
	lanUpdateSlotList();
}

void Lobby::said(const LANMessage &msg, UnsignedInt from)
{
	const LANPlayer *player = m_inLobby ? LookupPlayer(from) : nullptr;
	const Int seat = m_inLobby ? -1 : seatOf(from);
	if (!player && (seat < 0 || textOf(msg.Chat.gameName).compare(m_currentGame->getName()) != 0))
		return;

	const UnsignedInt now = timeGetTime();
	auto &talk = m_talkers[from]; // only for people in the list or the room, so it stays short
	if (now - talk.first > 1000)
		talk = { now, 0 };
	if (++talk.second > 5)
		return;

	UnicodeString text;
	for (Int i = 0; i < g_lanMaxChatLength && msg.Chat.message[i]; ++i)
	{
		const WideCharWindows c = msg.Chat.message[i];
		text.concat(c < 0x20 || (c >= 0x7F && c <= 0x9F) || c == 0x2028 || c == 0x2029 ? L' ' : (WideChar)c);
	}
	if (player)
	{
		const UnicodeString name = LookupPlayer(from)->getName();
		LookupPlayer(from)->setLastHeard(now);
		OnChat(name, from, text, msg.Chat.chatType);
	}
	else
		OnChat(m_currentGame->getPlayerName(seat), from, text, msg.Chat.chatType);
}

void Lobby::started(const LANMessage &msg)
{
	StartSum host;
	memcpy(&host, (const char *)&msg + kStartSumAt, sizeof(host));
	if (host.mark == kStartMark && host.sum != lobby::sumOf(*m_currentGame))
	{
		// The settings and the start come twice. If the second pair does not fit either, playing would end in a mismatch.
		fprintf(stderr, "ZHE the start does not fit to the settings: %08X, here %08X\n", host.sum, lobby::sumOf(*m_currentGame));
		tellSystem(UnicodeString(L"The match has started with settings that did not reach this computer. Please leave the room."));
		return;
	}
	OnGameStart();
}

// ---- the settings as they are sent

AsciiString GenerateGameOptionsString()
{
	LANGameInfo *game = TheLAN ? TheLAN->GetMyGame() : nullptr;
	return game && game->amIHost() ? GameInfoToAsciiString(game) : AsciiString::TheEmptyString;
}

Bool ParseGameOptionsString(LANGameInfo *game, AsciiString options)
{
	if (!TheLAN || !game)
		return false;
	const Bool wasIn = game->isInGame() && game->getLocalSlotNum() >= 0;
	const UnsignedInt oldMap = game->getMapCRC();
	std::map<UnicodeString, std::pair<UnicodeString, UnicodeString>> computers; // not part of the text
	for (Int i = 0; i < MAX_SLOTS; ++i)
		if (LANPlayer *user = game->getLANSlot(i)->getUser())
			computers[user->getName()] = { user->getLogin(), user->getHost() };

	if (!lobby::read(game, options, game->getSimulationRate() == 60 ? 60 : BaseFps, lobby::NETWORK))
		return false;

	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		LANGameSlot *seat = game->getLANSlot(i);
		if (!seat->isHuman())
			continue;
		seat->setLastHeard(timeGetTime());
		const auto computer = computers.find(seat->getName());
		if (computer == computers.end())
			continue;
		seat->setLogin(computer->second.first);
		seat->setHost(computer->second.second);
	}
	const Bool isIn = game->isInGame() && game->getLocalSlotNum() >= 0;
	if (isIn && !TheLAN->AmIHost() && (oldMap != game->getMapCRC() || !wasIn))
	{
		TheLAN->RequestHasMap();
		lanUpdateSlotList();
		updateGameOptions();
	}
	return true;
}
