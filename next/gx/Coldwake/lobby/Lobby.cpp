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

// The lobby's state: people, games, requests of this computer's player and what happens as time passes. See Lobby.h.

#include "PreRTS.h"
#include "lobby/Lobby.h"
#include "lobby/LobbyCheck.h"
#include "lobby/SettingsText.h"

#include "Common/GameState.h"
#include "Common/OptionPreferences.h"
#include "Common/Registry.h"
#include "Common/UserPreferences.h"
#include "Common/crc.h"
#include "GameClient/GameText.h"
#include "GameClient/MapUtil.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/LANInterfaceDevice.h"
#include "GameNetwork/SimulationRules.h"
#include "GameNetwork/networkutil.h"

extern Bool LANbuttonPushed;
extern Bool LANSocketErrorDetected;

static const UnsignedInt kRepeat = 10000;    // ms between two announcements
static const UnsignedInt kWait = 5000;       // for the answer to a request
static const UnsignedInt kLookEvery = 200;
static const UnsignedShort kPort = 8086;

LANAPI *newLobby()
{
	if (lobby::mode == lobby::OLD)
		return NEW LANAPI;
	return NEW Lobby;
}

Lobby::~Lobby()
{
	Lobby::reset();
	m_inLobby = false; // the goodbye is said, EA's destructor has nothing left to do
}

void Lobby::init()
{
	m_gameStartTime = 0;
	m_gameStartSeconds = 0;
	SetLocalIP(m_localIP);
	endAction();
	m_actionTimeout = kWait;
	m_inLobby = m_isInLANMenu = true;
	m_currentGame = nullptr;
	m_starting = false;
	m_lastGameopt = "";
	m_lastPeerProbeTime = 0;
	m_discoveryPeers.parse(OptionPreferences().getLANDiscoveryPeers().str());

#if TELL_COMPUTER_IDENTITY_IN_LAN_LOBBY
	char name[MAX_COMPUTERNAME_LENGTH + 1];
	DWORD size = ARRAY_SIZE(name);
	m_userName = "unknown";
	if (GetUserNameA(name, &size) && size > 0)
		m_userName.set(name, (int)size - 1);
	size = ARRAY_SIZE(name);
	m_hostName = "unknown";
	if (GetComputerNameA(name, &size) && size > 0)
		m_hostName.set(name, (int)size - 1);
#endif
	if (getenv("ZHE_LOBBY_CHECK"))
		lobby::check();
}

void Lobby::reset()
{
	if (m_inLobby)
		RequestLobbyLeave(false);
	m_transport->update();
	while (m_games)
		dropGame(m_games);
	while (LANPlayer *player = m_lobbyPlayers)
	{
		m_lobbyPlayers = player->getNext();
		delete player;
	}
	endAction();
	m_announcers.clear();
	m_talkers.clear();
	m_inLobby = m_isInLANMenu = true;
	m_currentGame = nullptr;
	m_starting = false;
}

Bool Lobby::SetLocalIP(UnsignedInt localIP)
{
	m_localIP = localIP;
	m_transport->reset();
#ifdef _WIN32
	const UnsignedInt bindTo = m_localIP;
#else
	const UnsignedInt bindTo = INADDR_ANY; // else broadcasts do not arrive
#endif
	const Bool open = m_transport->init(bindTo, kPort);
	m_transport->allowBroadcasts(true);
	return open;
}

void Lobby::SetLocalIP(AsciiString localIP)
{
	SetLocalIP(ResolveIP(localIP));
}

Bool Lobby::AmIHost()
{
	const UnsignedInt host = m_currentGame ? m_currentGame->getIP(0) : 0;
	return m_currentGame && (host == m_localIP || LANInterfaceDevice::isLocalHostAddress(host));
}

// ---- the lists. They are linked through their members, and the lists on the screen show them in this order.

template <class T, class Before>
static void insert(T *&first, T *item, Before before)
{
	T *after = nullptr;
	for (T *i = first; i && !before(item, i); i = i->getNext())
		after = i;
	item->setNext(after ? after->getNext() : first);
	if (after)
		after->setNext(item);
	else
		first = item;
}

template <class T>
static void unlink(T *&first, T *item)
{
	if (first == item)
		first = item->getNext();
	else
		for (T *i = first; i; i = i->getNext())
			if (i->getNext() == item)
			{
				i->setNext(item->getNext());
				break;
			}
}

LANGameInfo *Lobby::LookupGame(UnicodeString gameName)
{
	LANGameInfo *game = m_games;
	while (game && game->getName().compare(gameName) != 0)
		game = game->getNext();
	return game;
}

LANGameInfo *Lobby::LookupGameByListOffset(Int offset)
{
	if (offset < 0)
		return nullptr;
	LANGameInfo *game = m_games;
	while (game && offset-- > 0)
		game = game->getNext();
	return game;
}

LANGameInfo *Lobby::LookupGameByHost(UnsignedInt hostIP)
{
	LANGameInfo *latest = nullptr;
	for (LANGameInfo *game = m_games; game; game = game->getNext())
		if (game->getHostIP() == hostIP && (!latest || game->getLastHeard() >= latest->getLastHeard()))
			latest = game;
	return latest;
}

LANPlayer *Lobby::LookupPlayer(UnsignedInt playerIP)
{
	LANPlayer *player = m_lobbyPlayers;
	while (player && player->getIP() != playerIP)
		player = player->getNext();
	return player;
}

void Lobby::dropGame(LANGameInfo *game)
{
	if (!game)
		return;
	unlink(m_games, game);
	m_announcers.erase(game);
	if (game == m_currentGame)
		m_currentGame = nullptr;
	delete game;
	m_gamesChanged = true;
}

void Lobby::leaveRoom()
{
	dropGame(m_currentGame);
	m_inLobby = true;
	m_starting = false;
	ResetGameStartTimer();
}

void Lobby::meetPlayer(UnsignedInt address, const UnicodeString &name, const AsciiString &host, const AsciiString &login)
{
	LANPlayer *player = LookupPlayer(address);
	if (player)
		unlink(m_lobbyPlayers, player);
	else
	{
		Int known = 0;
		for (LANPlayer *p = m_lobbyPlayers; p; p = p->getNext())
			++known;
		if (known >= 100 && address != m_localIP) // somebody makes them up
			return;
		player = NEW LANPlayer;
		player->setIP(address);
	}
	player->setName(name);
	player->setHost(host);
	player->setLogin(login);
	player->setLastHeard(timeGetTime());
	insert(m_lobbyPlayers, player, [](LANPlayer *a, LANPlayer *b) { return a->getName().compareNoCase(b->getName()) < 0; });
	m_playersChanged = true;
}

void Lobby::forgetPlayer(LANPlayer *player)
{
	if (!player)
		return;
	unlink(m_lobbyPlayers, player);
	delete player;
	m_playersChanged = true;
}

Int Lobby::seatOf(UnsignedInt address)
{
	for (Int i = 0; m_currentGame && i < MAX_SLOTS; ++i)
		if (m_currentGame->getConstLANSlot(i)->isPlayer(address))
			return i;
	return -1;
}

// ---- what the player at this computer wants

void Lobby::RequestLocations()
{
	LANMessage msg = message(LANMessage::MSG_REQUEST_LOCATIONS);
	send(msg);
}

void Lobby::RequestSetName(UnicodeString newName)
{
	newName.trim();
	newName.truncateTo(g_lanPlayerNameLength); // so much is sent
	if (m_pendingAction != ACT_NONE || !m_inLobby)
	{
		if (m_pendingAction == ACT_NONE)
			m_lastResendTime = timeGetTime();
		return;
	}
	m_lastResendTime = timeGetTime();
	m_name = newName;
	LANMessage msg = message(LANMessage::MSG_LOBBY_ANNOUNCE);
	send(msg);
	meetPlayer(m_localIP, m_name, m_hostName, m_userName);
	OnNameChange(m_localIP, m_name);
}

void Lobby::RequestLobbyLeave(Bool forced)
{
	LANMessage msg = message(LANMessage::MSG_REQUEST_LOBBY_LEAVE);
	send(msg);
	if (forced)
		m_transport->update();
}

void Lobby::RequestGameJoin(LANGameInfo *game, UnsignedInt ip)
{
	if (m_pendingAction != ACT_NONE && m_pendingAction != ACT_JOINDIRECTCONNECT)
		return OnGameJoin(RET_BUSY, nullptr);
	if (!game)
		return OnGameJoin(RET_GAME_GONE, nullptr);
	if (!game->getSimulationRate())
	{
		endAction();
		return OnGameJoin(RET_SIMULATION_MISMATCH, nullptr);
	}

	m_joinName = game->getName();
	m_joinHost = game->getHostIP();
	m_joinRate = game->getSimulationRate();
	LANMessage msg = message(LANMessage::joinRequest(m_joinRate));
	msg.setSimulationRate(m_joinRate);
	msg.GameToJoin.gameIP = m_joinHost;
	msg.GameToJoin.exeCRC = simulationRulesStamp();
	msg.GameToJoin.iniCRC = TheGlobalData->m_iniCRC;
	msg.GameToJoin.fallbackProfile = LANMessage::native60Profile; // this computer can also play at 30 steps a second
	msg.GameToJoin.roomSeed = game->getSeed();
	AsciiString serial;
	GetStringFromRegistry("\\ergc", "", serial);
	strlcpy(msg.GameToJoin.serial, serial.str(), ARRAY_SIZE(msg.GameToJoin.serial));
	send(msg, ip ? ip : m_joinHost); // also directly: broadcasts do not reach everybody
	m_pendingAction = ACT_JOIN;
	m_expiration = timeGetTime() + m_actionTimeout;
}

void Lobby::RequestGameJoinDirectConnect(UnsignedInt ipaddress)
{
	if (m_pendingAction != ACT_NONE)
		return OnGameJoin(RET_BUSY, nullptr);
	if (!ipaddress)
		return OnGameJoin(RET_GAME_GONE, nullptr);
	m_directConnectRemoteIP = ipaddress;
	LANMessage msg = message(LANMessage::MSG_REQUEST_GAME_INFO);
	msg.PlayerInfo.ip = GetLocalIP();
	CopyWcharToWindowsWideChar(msg.PlayerInfo.playerName, m_name.str(), ARRAY_SIZE(msg.PlayerInfo.playerName) - 1);
	send(msg, ipaddress);
	m_pendingAction = ACT_JOINDIRECTCONNECT;
	m_expiration = timeGetTime() + m_actionTimeout;
}

void Lobby::RequestGameCreate(UnicodeString gameName, Bool isDirectConnect)
{
	if (m_pendingAction != ACT_NONE || (!isDirectConnect && (!m_inLobby || m_currentGame)))
		return OnGameCreate(RET_BUSY);

	LANGameInfo *game = NEW LANGameInfo;
	game->setSeed(GetTickCount());
	game->enterGame();
	const Int rate = OptionPreferences().getNativeSimulationRate();
	game->setSimulationRate(rate);
	game->allowFallback(true);
	game->setCRCInterval(networkCRCIntervalForRate(rate), GameInfo::crcIntervalForRate(rate));
	UnicodeString name; // address and number make it unique, the rest is cut off
	name.format(L"%8.8X%8.8X", m_localIP, game->getSeed());
	name.concat(gameName.isEmpty() ? m_name : gameName);
	name.truncateTo(g_lanGameNameLength);
	game->setName(name);
	game->setIsDirectConnect(isDirectConnect);

	LANGameSlot own;
	own.setState(SLOT_PLAYER, m_name, m_localIP);
	own.setPort(NETWORK_BASE_PORT_NUMBER);
	own.setLogin(m_userName);
	own.setHost(m_hostName);
	game->setSlot(0, own);
	game->setMap(LANPreferences().getPreferredMap());
	game->setLastHeard(timeGetTime());

	insert(m_games, game, [](LANGameInfo *a, LANGameInfo *b) { return a->getName().compareNoCase(b->getName()) < 0; });
	for (UnsignedInt &address : m_seated)
		address = 0;
	m_currentGame = game;
	m_inLobby = m_starting = m_saidStart = false;
	OnGameCreate(RET_OK);
}

void Lobby::RequestGameAnnounce()
{
	if (!m_currentGame || m_currentGame->getIsDirectConnect())
		return;
	LANMessage msg = message(LANMessage::MSG_GAME_ANNOUNCE);
	if (describeGame(msg))
		send(msg);
}

void Lobby::RequestGameLeave()
{
	if (!m_currentGame)
		return;
	LANMessage msg = message(LANMessage::MSG_REQUEST_GAME_LEAVE);
	CopyWcharToWindowsWideChar(msg.GameToLeave.gameName, m_currentGame->getName().str(), ARRAY_SIZE(msg.GameToLeave.gameName) - 1);
	send(msg);
	m_transport->update(); // now, before the menus begin anew
	if (AmIHost())
	{
		OnPlayerLeave(m_name);
		leaveRoom();
	}
	else
	{
		m_pendingAction = ACT_LEAVE;
		m_expiration = timeGetTime() + m_actionTimeout;
	}
}

void Lobby::RequestAccept()
{
	if (!inRoom())
		return;
	LANMessage msg = message(LANMessage::MSG_SET_ACCEPT);
	CopyWcharToWindowsWideChar(msg.Accept.gameName, m_currentGame->getName().str(), ARRAY_SIZE(msg.Accept.gameName) - 1);
	msg.Accept.isAccepted = true;
	send(msg);
}

UnsignedInt lobby::sumOfMapName(const AsciiString &map)
{
	const AsciiString portable = TheGameState->realMapPathToPortableMapPath(map);
	CRC sum;
	sum.computeCRC(portable.str(), portable.getLength());
	return sum.get();
}

void Lobby::RequestHasMap()
{
	const GameSlot *own = m_inLobby || !m_currentGame ? nullptr : m_currentGame->getConstSlot(m_currentGame->getLocalSlotNum());
	if (!own)
		return;
	LANMessage msg = message(LANMessage::MSG_MAP_AVAILABILITY);
	CopyWcharToWindowsWideChar(msg.MapStatus.gameName, m_currentGame->getName().str(), ARRAY_SIZE(msg.MapStatus.gameName) - 1);
	msg.MapStatus.mapCRC = lobby::sumOfMapName(m_currentGame->getMap());
	msg.MapStatus.hasMap = own->hasMap();
	send(msg);
	if (!own->hasMap())
		tellSystem(lobby::missingMap(m_currentGame->getMap(), nullptr));
}

void Lobby::RequestPlayerChat(UnicodeString message)
{
	if (message.startsWithNoCase(L"/me "))
		RequestChat(UnicodeString(message.str() + 4), LANCHAT_EMOTE);
	else
		RequestChat(message, LANCHAT_NORMAL);
}

void Lobby::RequestChat(UnicodeString text, ChatType format)
{
	LANMessage msg = message(LANMessage::MSG_CHAT);
	if (m_currentGame)
		CopyWcharToWindowsWideChar(msg.Chat.gameName, m_currentGame->getName().str(), ARRAY_SIZE(msg.Chat.gameName) - 1);
	msg.Chat.chatType = format;
	CopyWcharToWindowsWideChar(msg.Chat.message, text.str(), ARRAY_SIZE(msg.Chat.message) - 1);
	send(msg);
	OnChat(m_name, m_localIP, text, format);
}

void Lobby::RequestGameOptions(AsciiString gameOptions, Bool isPublic, UnsignedInt ip)
{
	if (!m_currentGame || gameOptions.isEmpty() || gameOptions.getLength() > m_lanMaxOptionsLength)
		return;
	LANMessage msg = message(LANMessage::MSG_GAME_OPTIONS);
	msg.GameOptions.fallbackProfile = LANMessage::native60Profile;
	msg.GameOptions.roomSeed = m_currentGame->getSeed();
	strlcpy(msg.GameOptions.options, gameOptions.str(), ARRAY_SIZE(msg.GameOptions.options));
	send(msg, ip);
	m_lastGameopt = gameOptions;

	if (AmIHost()) // whoever was sent away must hear it too, else they would sit there until they give up
		for (Int i = 1; i < MAX_SLOTS; ++i)
		{
			const LANGameSlot *seat = m_currentGame->getConstLANSlot(i);
			const UnsignedInt before = m_seated[i];
			m_seated[i] = seat->isHuman() ? seat->getIP() : 0;
			if (before && before != ip && seatOf(before) < 0)
				tellSettings(before);
		}
	const Int own = m_currentGame->getLocalSlotNum();
	if (own >= 0)
		OnGameOptions(m_currentGame->getIP(own), own, gameOptions);
}

void Lobby::sendSettings(UnsignedInt to)
{
	RequestGameOptions(GenerateGameOptionsString(), true, to);
}

void Lobby::RequestGameStartTimer(Int seconds)
{
	if (m_inLobby || !AmIHost())
		return;
	m_gameStartTime = timeGetTime() + 1000;
	m_gameStartSeconds = seconds > 0 ? seconds - 1 : 0;
	sendSettings(); // a lost message must not leave anybody with old settings
	LANMessage msg = message(LANMessage::MSG_GAME_START_TIMER);
	stampStart(msg, seconds);
	send(msg);
	m_transport->update();
	OnGameStartTimer(seconds);
}

void Lobby::RequestGameStart()
{
	if (m_inLobby || !AmIHost())
		return;
	LANMessage msg = message(LANMessage::MSG_GAME_START);
	for (int i = 0; i < 2; ++i) // twice, for the case that one of them is lost
	{
		sendSettings();
		stampStart(msg, 0);
		send(msg);
	}
	m_transport->update();
	m_saidStart = true;
	OnGameStart();
}

void Lobby::repeatGameStart()
{
	if (!m_saidStart || m_inLobby || !m_currentGame || !AmIHost())
		return;
	LANMessage msg = message(LANMessage::MSG_GAME_START);
	stampStart(msg, 0);
	send(msg);
	m_transport->update();
}

void Lobby::ResetGameStartTimer()
{
	m_gameStartTime = 0;
	m_gameStartSeconds = 0;
}

void Lobby::setIsActive(Bool isActive)
{
	if (m_isActive && !isActive && !m_inLobby && m_currentGame)
	{
		LANMessage msg = message(LANMessage::MSG_INACTIVE);
		send(msg);
	}
	m_isActive = isActive;
}

// ---- as time passes

void Lobby::update()
{
	const UnsignedInt now = timeGetTime();
	if (LANbuttonPushed || now - m_lastUpdate <= kLookEvery)
		return;
	m_lastUpdate = now;
	if (!m_transport->update() && m_isInLANMenu)
		LANSocketErrorDetected = true;

	for (TransportMessage &packet : m_transport->m_inBuffer)
	{
		if (LANbuttonPushed)
			break; // the menus change; the rest is read afterwards
		if (packet.length <= 0)
			continue;
		const Int length = packet.length;
		packet.length = 0;
		if (packet.addr != m_localIP && !LANInterfaceDevice::isLocalHostAddress(packet.addr))
			take(packet.data, length, packet.addr);
	}
	if (LANbuttonPushed)
		return;

	if (now - m_lastResendTime > kRepeat)
	{
		m_lastResendTime = now;
		if (m_inLobby)
			RequestSetName(m_name);
		else if (inRoom() && !AmIHost())
		{
#if TELL_COMPUTER_IDENTITY_IN_LAN_LOBBY
			AsciiString text;
			text.format("User=%s", m_userName.str());
			RequestGameOptions(text, true);
			text.format("Host=%s", m_hostName.str());
			RequestGameOptions(text, true);
#endif
			RequestGameOptions("HELLO", false);
		}
		else
		{
			if (inRoom())
				sendSettings();
			RequestGameAnnounce();
		}
	}
	if (m_inLobby && m_pendingAction == ACT_NONE && m_discoveryPeers.getCount() > 0 && now - m_lastPeerProbeTime > kRepeat)
	{
		m_lastPeerProbeTime = now;
		LANMessage msg = message(LANMessage::MSG_REQUEST_LOCATIONS);
		sendToPeers(msg, 0);
	}

	forgetTheSilent(now);
	if (LANbuttonPushed)
		return;
	if (m_playersChanged)
		OnPlayerList(m_lobbyPlayers);
	if (m_gamesChanged)
		OnGameList(m_games);
	m_playersChanged = m_gamesChanged = false;

	if (m_pendingAction != ACT_NONE && (Int)(now - m_expiration) > 0)
	{
		const PendingActionType action = m_pendingAction;
		endAction();
		if (action == ACT_LEAVE)
		{
			OnPlayerLeave(m_name);
			leaveRoom();
		}
		else
		{
			m_inLobby = true;
			OnGameJoin(RET_TIMEOUT, nullptr);
		}
	}
	countDown(now);
}

void Lobby::forgetTheSilent(UnsignedInt now)
{
	for (LANPlayer *player = m_lobbyPlayers, *next; player; player = next)
	{
		next = player->getNext();
		if (now - player->getLastHeard() <= kRepeat * 2 || player->getLastHeard() > now)
			continue;
		forgetPlayer(player);
	}
	for (LANGameInfo *game = m_games, *next; game; game = next)
	{
		next = game->getNext();
		const Bool joining = m_pendingAction == ACT_JOIN && game->getHostIP() == m_joinHost && game->getName().compare(m_joinName) == 0;
		if (game != m_currentGame && !joining && game->getLastHeard() <= now && now - game->getLastHeard() > kRepeat * 2)
			dropGame(game);
	}
	for (auto t = m_talkers.begin(); t != m_talkers.end();)
		t = now - t->second.first > kRepeat ? m_talkers.erase(t) : std::next(t);

	if (!inRoom() || m_pendingAction == ACT_LEAVE)
		return;
	if (!AmIHost())
	{
		if (m_currentGame->getLastHeard() > now || now - m_currentGame->getLastHeard() <= kRepeat * 16)
			return;
		hostLeft();
		OnChat(UnicodeString::TheEmptyString, m_localIP, TheGameText->fetch("LAN:HostNotResponding"), LANCHAT_SYSTEM);
		return;
	}
	for (Int i = 1; i < MAX_SLOTS && m_currentGame; ++i)
	{
		const UnsignedInt heard = m_currentGame->getPlayerLastHeard(i);
		if (!m_currentGame->getLANSlot(i)->isHuman() || heard > now || now - heard <= kRepeat * 8)
			continue;
		UnicodeString text;
		text.format(TheGameText->fetch("LAN:PlayerDropped"), m_currentGame->getPlayerName(i).str());
		seatLeft(i);
		OnChat(UnicodeString::TheEmptyString, m_localIP, text, LANCHAT_SYSTEM);
	}
}

void Lobby::countDown(UnsignedInt now)
{
	if (!m_gameStartTime || (Int)(now - m_gameStartTime) < 0)
		return;
	if (m_gameStartSeconds)
		RequestGameStartTimer(m_gameStartSeconds);
	else
	{
		ResetGameStartTimer();
		RequestGameStart();
	}
}

// ---- somebody goes

void Lobby::seatLeft(Int seat)
{
	LANGameSlot empty;
	empty.setState(SLOT_OPEN);
	m_currentGame->setSlot(seat, empty);
	m_currentGame->resetAccepted(); // also stops the countdown
	if (AmIHost())
		sendSettings();
	lanUpdateSlotList();
}

void Lobby::hostLeft()
{
	OnHostLeave();
	leaveRoom();
	meetPlayer(m_localIP, m_name, m_hostName, m_userName);
}
