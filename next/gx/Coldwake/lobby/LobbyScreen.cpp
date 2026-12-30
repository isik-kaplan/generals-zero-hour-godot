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

// What the lobby does with the menus and with the start of the match. See Lobby.h.

#include "PreRTS.h"
#include "lobby/Lobby.h"
#include "lobby/LobbyCheck.h"
#include "lobby/SettingsText.h"

#include "Common/FileSystem.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/HostApp.h"
#include "Common/MessageStream.h"
#include "Common/MultiplayerSettings.h"
#include "Common/PlayerTemplate.h"
#include "Common/QuotedPrintable.h"
#include "Common/RandomValue.h"
#include "Common/UserPreferences.h"
#include "GameClient/GameInfoWindow.h"
#include "GameClient/GameText.h"
#include "GameClient/LanguageFilter.h"
#include "GameClient/MapUtil.h"
#include "GameClient/MessageBox.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/FileTransfer.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/NetworkInterface.h"
#include "Lib/PathUtil.h"

LANAPI *TheLAN = nullptr;
extern Bool LANbuttonPushed;

const Color playerColor = GameMakeColor(255, 255, 255, 255);
const Color gameColor = GameMakeColor(255, 255, 255, 255);
const Color gameInProgressColor = GameMakeColor(128, 128, 128, 255);
const Color chatNormalColor = GameMakeColor(50, 215, 230, 255);
const Color chatActionColor = GameMakeColor(255, 0, 255, 255);
const Color chatLocalNormalColor = GameMakeColor(255, 128, 0, 255);
const Color chatLocalActionColor = GameMakeColor(128, 255, 255, 255);
const Color chatSystemColor = GameMakeColor(255, 255, 255, 255);
const Color acceptTrueColor = GameMakeColor(0, 255, 0, 255);
const Color acceptFalseColor = GameMakeColor(255, 0, 0, 255);

// ---- the layouts

Bool LanIsOnline() { return TheHostApp.lobbyAddress != 0; }
const char *LanLobbyLayout() { return LanIsOnline() ? "Menus/WOLCustomLobby.wnd" : "Menus/LanLobbyMenu.wnd"; }
const char *LanRoomLayout() { return LanIsOnline() ? "Menus/GameSpyGameOptionsMenu.wnd" : "Menus/LanGameOptionsMenu.wnd"; }
const char *LanMapLayout() { return LanIsOnline() ? "Menus/WOLMapSelectMenu.wnd" : "Menus/LanMapSelectMenu.wnd"; }

static NameKeyType layoutKey(const char *layout, const char *name)
{
	AsciiString key;
	key.format("%s:%s", layout + strlen("Menus/"), name);
	return TheNameKeyGenerator->nameToKey(key);
}
NameKeyType LanLobbyKey(const char *name, const char *onlineName) { return layoutKey(LanLobbyLayout(), onlineName && LanIsOnline() ? onlineName : name); }
NameKeyType LanMapKey(const char *name, const char *onlineName) { return layoutKey(LanMapLayout(), onlineName && LanIsOnline() ? onlineName : name); }
NameKeyType LanRoomKey(const char *name, const char *onlineName) { return layoutKey(LanRoomLayout(), onlineName && LanIsOnline() ? onlineName : name); }

UnicodeString LANAPIInterface::getErrorStringFromReturnType(ReturnType ret)
{
	switch (ret)
	{
	case RET_OK: return TheGameText->fetch("LAN:OK");
	case RET_TIMEOUT: return TheGameText->fetch("LAN:ErrorTimeout");
	case RET_GAME_FULL: return TheGameText->fetch("LAN:ErrorGameFull");
	case RET_DUPLICATE_NAME: return TheGameText->fetch("LAN:ErrorDuplicateName");
	case RET_SERIAL_DUPE: return TheGameText->fetch("WOL:ChatErrorSerialDup");
	case RET_GAME_STARTED: return TheGameText->fetch("LAN:ErrorGameStarted");
	case RET_GAME_EXISTS: return TheGameText->fetch("LAN:ErrorGameExists");
	case RET_GAME_GONE: return TheGameText->fetch("LAN:ErrorGameGone");
	case RET_BUSY: return TheGameText->fetch("LAN:ErrorBusy");
	case RET_CRC_MISMATCH: return UnicodeString(L"The host has a different version of the game. Everybody in a match needs the same version: please update both computers.");
	case RET_DATA_MISMATCH: return UnicodeString(L"The host's game files (INI) are different from yours. Everybody in a match needs the same files and the same mods.");
	case RET_SIMULATION_MISMATCH:
		return TheGameText->FETCH_OR_SUBSTITUTE("LAN:SimulationProfileMismatch", L"All players must use the same simulation rate and compatible game builds.");
	default: return TheGameText->fetch("LAN:ErrorUnknown");
	}
}

// ---- lists

void LANDisplayGameList(GameWindow *gameListbox, LANGameInfo *gameList)
{
	if (!gameListbox)
		return;
	if (LanIsOnline())
		return LanShowOnlineGames(gameList);
	Int row = -1, again = -1;
	GadgetListBoxGetSelected(gameListbox, &row);
	const void *selected = row < 0 ? nullptr : GadgetListBoxGetItemData(gameListbox, row, 0); // only compared, the game may be gone
	GadgetListBoxReset(gameListbox);
	for (LANGameInfo *game = gameList; game; game = game->getNext())
	{
		const Bool playing = game->isGameInProgress();
		UnicodeString text;
		if (game->getSimulationRate())
			text.format(L"[%d Hz] ", game->getSimulationRate());
		text.concat(playing ? L"[" : L"");
		text.concat(game->getPlayerName(0));
		text.concat(playing ? L"]" : L"");
		row = GadgetListBoxAddEntryText(gameListbox, text, playing ? gameInProgressColor : gameColor, -1, -1);
		GadgetListBoxSetItemData(gameListbox, game, row, 0);
		if (game == selected)
			again = row;
	}
	if (again >= 0)
		GadgetListBoxSetSelected(gameListbox, again);
	else
		HideGameInfoWindow(TRUE);
}

void Lobby::OnGameList(LANGameInfo *gameList)
{
	if (m_inLobby)
		LANDisplayGameList(listboxGames, gameList);
}

void Lobby::OnPlayerList(LANPlayer *playerList)
{
	if (!m_inLobby || !listboxPlayers)
		return;
	if (LanIsOnline())
	{
		// By name, in the second column; the first is for a picture. This list allows several choices, so its choice must not be read as one number.
		std::vector<LANPlayer *> players;
		for (LANPlayer *p = playerList; p; p = p->getNext())
			players.push_back(p);
		std::stable_sort(players.begin(), players.end(), [](LANPlayer *a, LANPlayer *b) { return a->getName().compareNoCase(b->getName()) < 0; });
		const Int top = GadgetListBoxGetTopVisibleEntry(listboxPlayers);
		GadgetListBoxReset(listboxPlayers);
		for (LANPlayer *p : players)
		{
			// A name with an account comes from the server and has a mark, which nobody can give themselves.
			std::string account;
			const Bool known = TheHostApp.signedInAs && TheHostApp.signedInAs(p->getIP(), account);
			UnicodeString name = p->getName();
			if (known)
				name.translate(account.c_str());
			const Color color = p->getIP() == m_localIP ? GameMakeColor(255, 0, 0, 255) : known ? GameMakeColor(255, 194, 15, 255) : playerColor;
			const Int row = GadgetListBoxAddEntryText(listboxPlayers, UnicodeString(known ? L"*" : L" "), color, -1, 0);
			if (row < 0)
				break; // the list is full
			GadgetListBoxAddEntryText(listboxPlayers, name, color, row, 1);
			GadgetListBoxSetItemData(listboxPlayers, (void *)(uintptr_t)p->getIP(), row, 0);
		}
		GadgetListBoxSetTopVisibleEntry(listboxPlayers, top);
		return;
	}
	Int row = -1, again = -1;
	GadgetListBoxGetSelected(listboxPlayers, &row);
	const uintptr_t selected = row < 0 ? 0 : (uintptr_t)GadgetListBoxGetItemData(listboxPlayers, row, 0);
	GadgetListBoxReset(listboxPlayers);
	for (LANPlayer *player = playerList; player; player = player->getNext())
	{
		row = GadgetListBoxAddEntryText(listboxPlayers, player->getName(), playerColor, -1, -1);
		GadgetListBoxSetItemData(listboxPlayers, (void *)(uintptr_t)player->getIP(), row, 0);
		if (selected == player->getIP())
			again = row;
	}
	if (again >= 0)
		GadgetListBoxSetSelected(listboxPlayers, again);
}

void Lobby::OnNameChange(UnsignedInt IP, UnicodeString newName)
{
	OnPlayerList(m_lobbyPlayers);
}

// ---- chat

void Lobby::tellSystem(const UnicodeString &text)
{
	OnChat(UnicodeString(L"SYSTEM"), m_localIP, text, LANCHAT_SYSTEM);
}

void Lobby::OnChat(UnicodeString player, UnsignedInt ip, UnicodeString message, ChatType format)
{
	GameWindow *window = nullptr;
	if (m_inLobby)
		window = listboxChatWindow;
	else if (m_currentGame && !m_currentGame->isGameInProgress())
		window = listboxChatWindowLanGame;
	else if (m_currentGame && TheShell->isShellActive())
		window = listboxChatWindowScoreScreen;
	if (!window)
		return;

	UnicodeString line;
	Color color = chatSystemColor;
	if (format == LANCHAT_SYSTEM)
		line = message;
	else if (format == LANCHAT_EMOTE)
	{
		line = player;
		line.concat(L' ');
		line.concat(message);
		color = ip == m_localIP ? chatLocalActionColor : chatActionColor;
	}
	else
	{
		TheLanguageFilter->filterLine(message);
		line = L"[";
		line.concat(player);
		line.concat(L"] ");
		line.concat(message);
		const GameSlot *seat = m_currentGame ? m_currentGame->getConstSlot(m_currentGame->getSlotNum(player)) : nullptr;
		if (const MultiplayerColorDefinition *own = seat ? TheMultiplayerSettings->getColor(seat->getColor()) : nullptr)
			color = own->getColor();
	}
	GadgetListBoxSetItemData(window, (void *)-1, GadgetListBoxAddEntryText(window, line, color, -1, -1));
}

UnicodeString lobby::missingMap(const AsciiString &map, const UnicodeString *who)
{
	const MapMetaData *known = TheMapCache->findMap(map);
	UnicodeString name, text;
	if (known)
		name = known->m_displayName;
	else
		name.translate(TheGameState->getMapLeafName(map));
	if (TheLAN && TheLAN->GetMyGame() && TheLAN->GetMyGame()->getMap() == map && !CanSendMap(TheLAN->GetMyGame()))
		return MapRulesDifferText(who ? *who : UnicodeString::TheEmptyString, name, TheLAN->GetMyGame());
	const Bool comes = known ? !known->m_isOfficial : WouldMapTransfer(map);
	if (!who && comes && TheLAN && TheLAN->GetMyGame() && TheLAN->GetMyGame()->getMap() == map && (TheLAN->GetMyGame()->getMapContentsMask() & (4 | 16)))
		return TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:LocalPlayerNoMapRulesWillTransfer", L"You do not have the map \"%ls\". It brings rules of its own (map.ini) that change units or weapons in this match. If you accept, the host sends it to you.", name.str());
	if (who)
		text.format(TheGameText->fetch(comes ? "GUI:PlayerNoMapWillTransfer" : "GUI:PlayerNoMap"), who->str(), name.str());
	else
		text.format(TheGameText->fetch(comes ? "GUI:LocalPlayerNoMapWillTransfer" : "GUI:LocalPlayerNoMap"), name.str());
	return text;
}

// ---- entering and leaving a room

void Lobby::OnGameCreate(ReturnType ret)
{
	if (ret == RET_OK)
	{
		LANbuttonPushed = true;
		TheShell->push(LanRoomLayout());
		RequestLobbyLeave(false);
	}
	else if (m_inLobby && listboxChatWindow)
		GadgetListBoxAddEntryText(listboxChatWindow, getErrorStringFromReturnType(ret), chatSystemColor, -1, -1);
}

void Lobby::OnGameJoin(ReturnType ret, LANGameInfo *theGame)
{
	if (ret == RET_OK)
	{
		LANbuttonPushed = true;
		TheShell->push(LanRoomLayout());
		AsciiString text;
		text.format("PlayerTemplate=%d", LANPreferences().getPreferredFaction());
		RequestGameOptions(text, true);
		text.format("Color=%d", LANPreferences().getPreferredColor());
		RequestGameOptions(text, true);
		text.format("User=%s", m_userName.str());
		RequestGameOptions(text, true);
		text.format("Host=%s", m_hostName.str());
		RequestGameOptions(text, true);
		text.format("NAT=%d", FirewallHelperClass::FIREWALL_TYPE_SIMPLE);
		RequestGameOptions(text, true);
	}
	else if (ret != RET_BUSY)
		MessageBoxOk(TheGameText->fetch("LAN:JoinFailed"), getErrorStringFromReturnType(ret), nullptr);
}

void Lobby::OnPlayerJoin(Int slot, UnicodeString playerName)
{
	if (AmIHost())
	{
		if (slot >= 0 && slot < MAX_SLOTS)
			m_missing[slot] = 0;
		m_currentGame->resetAccepted();
		sendSettings();
	}
	lanUpdateSlotList();
}

void Lobby::OnHostLeave()
{
	if (m_inLobby || !m_currentGame)
		return;
	LANbuttonPushed = true;
	TheShell->pop();
}

void Lobby::savePreferences()
{
	const Int own = m_currentGame ? m_currentGame->getLocalSlotNum() : -1;
	if (own < 0)
		return;
	LANPreferences preferences;
	AsciiString number;
	number.format("%d", m_currentGame->getLANSlot(own)->getPlayerTemplate());
	preferences["PlayerTemplate"] = number;
	number.format("%d", m_currentGame->getLANSlot(own)->getColor());
	preferences["Color"] = number;
	if (m_currentGame->amIHost())
	{
		preferences["Map"] = AsciiStringToQuotedPrintable(m_currentGame->getMap());
		if (m_starting)
		{
			preferences.setSuperweaponRestricted(m_currentGame->getSuperweaponRestriction() > 0);
			preferences.setStartingCash(m_currentGame->getStartingCash());
		}
	}
	preferences.write();
}

void Lobby::OnPlayerLeave(UnicodeString player)
{
	if (m_inLobby || !m_currentGame || m_currentGame->isGameInProgress())
		return;
	if (m_name.compare(player) == 0)
	{
		savePreferences();
		LANbuttonPushed = true;
		TheShell->pop();
	}
	else if (AmIHost()) // the menu has already emptied the seat
	{
		m_lastResendTime = 0;
		lanUpdateSlotList();
		sendSettings();
	}
}

// ---- in the room

void Lobby::OnAccept(UnsignedInt playerIP, Bool status)
{
	const Int seat = seatOf(playerIP);
	if (seat < 0)
		return;
	if (!AmIHost())
	{
		if (seat == 0)
			tellSystem(TheGameText->fetch("GUI:HostWantsToStart"));
		return;
	}
	if (status)
		m_currentGame->getLANSlot(seat)->setAccept();
	else
		m_currentGame->getLANSlot(seat)->unAccept();
	sendSettings();
	lanUpdateSlotList();
}

void Lobby::OnHasMap(UnsignedInt playerIP, Bool status)
{
	const Int seat = AmIHost() ? seatOf(playerIP) : -1;
	if (seat < 0)
		return;
	LANGameSlot *guest = m_currentGame->getLANSlot(seat);
	const UnsignedInt lacks = status ? 0 : m_currentGame->getMapCRC();
	const Bool news = lacks && lacks != m_missing[seat];
	m_missing[seat] = lacks;
	guest->setMapAvailability(status);
	const UnicodeString name = guest->getName();
	if (news)
		tellSystem(lobby::missingMap(m_currentGame->getMap(), &name));
	lanUpdateSlotList();
}

void Lobby::OnGameOptions(UnsignedInt playerIP, Int playerSlot, AsciiString options)
{
	if (!m_currentGame || m_currentGame->isGameInProgress() || m_starting || playerSlot < 0 || playerSlot >= MAX_SLOTS || m_currentGame->getIP(playerSlot) != playerIP)
		return;
	if (playerSlot == 0 && !m_currentGame->amIHost())
	{
		m_currentGame->setLastHeard(timeGetTime());
		const AsciiString before = GameInfoToAsciiString(m_currentGame);
		if (!ParseGameOptionsString(m_currentGame, options))
			return;
		lanUpdateSlotList();
		updateGameOptions();
		if (m_currentGame->getLocalSlotNum() < 1) // sent away
		{
			ParseAsciiStringToGameInfo(m_currentGame, before, m_currentGame->getSimulationRate()); // the own choices, to be remembered
			OnPlayerLeave(m_name);
		}
		return;
	}
	if (playerSlot > 0 && AmIHost())
		m_currentGame->setPlayerLastHeard(playerSlot, timeGetTime());
	const char *text = options.str(), *is = strchr(text, '=');
	if (is)
		guestAsks(playerSlot, std::string(text, is), is + 1);
}

// The host answers every wish with the settings, also when it is refused: then the guest's screen shows what is true.
void Lobby::guestAsks(Int number, const std::string &key, const char *value)
{
	LANGameSlot *seat = m_currentGame->getLANSlot(number);
	if (key == "User")
		return seat->setLogin(AsciiString(value));
	if (key == "Host")
		return seat->setHost(AsciiString(value));
	Int wish;
	if (number == 0 || !AmIHost() || !lobby::readNumber(value, wish))
		return;

	const Bool watches = seat->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER;
	Bool reconsider = false; // everybody has to accept again
	if (key == "Color")
	{
		if (wish == seat->getColor())
			return;
		if (!watches && wish >= -1 && wish < TheMultiplayerSettings->getNumColors() && (wish < 0 || !m_currentGame->isColorTaken(wish, number)))
			seat->setColor(wish);
	}
	else if (key == "PlayerTemplate")
	{
		if (wish == seat->getPlayerTemplate())
			return;
		const PlayerTemplate *army = wish >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate(wish) : nullptr;
		if (wish >= PLAYERTEMPLATE_MIN && lobby::isPlayable(wish) && !(army && m_currentGame->oldFactionsOnly() && !army->isOldFaction()))
		{
			seat->setPlayerTemplate(wish);
			if (wish == PLAYERTEMPLATE_OBSERVER)
			{
				seat->setColor(-1);
				seat->setStartPos(-1);
				seat->setTeamNumber(-1);
			}
			reconsider = true;
		}
	}
	else if (key == "StartPos")
	{
		if (wish == seat->getStartPos())
			return;
		const Int places = m_currentGame->getMaxPlayers();
		if (!watches && wish >= -1 && wish < (places > 0 ? places : MAX_SLOTS) && (wish < 0 || !m_currentGame->isStartPositionTaken(wish, number)))
		{
			seat->setStartPos(wish);
			reconsider = true;
		}
	}
	else if (key == "Team")
	{
		if (wish == seat->getTeamNumber())
			return;
		if (!watches && wish >= -1 && wish < MAX_SLOTS / 2)
		{
			seat->setTeamNumber(wish);
			reconsider = true;
		}
	}
	else if (key == "NAT" && wish >= FirewallHelperClass::FIREWALL_TYPE_SIMPLE && wish <= FirewallHelperClass::FIREWALL_TYPE_DESTINATION_PORT_DELTA)
		seat->setNATBehavior((FirewallHelperClass::FirewallBehaviorType)wish);
	else
		return;
	if (reconsider)
		m_currentGame->resetAccepted();
	sendSettings();
	lanUpdateSlotList();
}

// ---- the start

void Lobby::OnGameStartTimer(Int seconds)
{
	UnicodeString text;
	text.format(TheGameText->fetch(seconds == 1 ? "LAN:GameStartTimerSingular" : "LAN:GameStartTimerPlural"), seconds);
	tellSystem(text);
}

void Lobby::OnGameStart()
{
	if (!m_currentGame || m_starting || m_currentGame->isGameInProgress())
		return;
	m_starting = true;
	m_isInLANMenu = false;
	savePreferences();
	m_currentGame->allowFallback(false);

	delete TheNetwork;
	TheNetwork = NetworkInterface::createNetwork(m_currentGame->getSimulationRate());
	TheNetwork->init();
	TheNetwork->setLocalAddress(m_localIP, NETWORK_BASE_PORT_NUMBER);
	TheNetwork->initTransport();
	TheNetwork->parseUserList(m_currentGame);
	if (TheGameLogic->isInGame())
		TheGameLogic->clearGameData();

	const Bool all = DoAnyMapTransfers(m_currentGame);
	TheMapCache->updateCache();
	const MapMetaData *map = TheMapCache->findMap(m_currentGame->getMap());
	const Bool same = map && map->m_CRC == m_currentGame->getMapCRC() && map->m_filesize == m_currentGame->getMapSize();
	if (map && !same)
		fprintf(stderr, "ZHE the map is not the one of the settings: %08X of %u bytes, wanted %08X of %u\n", map->m_CRC, map->m_filesize, m_currentGame->getMapCRC(), m_currentGame->getMapSize());
	if (!all || !same || !isMapPathMatching(m_currentGame->getMap().str(), map->m_fileName.str()) || !TheFileSystem->doesFileExist(map->m_fileName.str()))
	{
		OnPlayerLeave(m_name);
		leaveRoom();
		delete TheNetwork;
		TheNetwork = nullptr;
		OnChat(UnicodeString::TheEmptyString, 0, TheGameText->fetch("GUI:CouldNotTransferMap"), LANCHAT_SYSTEM);
		return;
	}
	m_currentGame->startGame(0);
	TheWritableGlobalData->m_pendingFile = map->m_fileName;
	TheMessageStream->appendMessage(GameMessage::MSG_NEW_GAME)->appendIntegerArgument(GAME_LAN);
	InitRandom(m_currentGame->getSeed());
}
