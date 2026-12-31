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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////////////
// FILE: LanLobbyMenu.cpp
// Author: Chris Huybregts, October 2001
// Description: Lan Lobby Menu
///////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <random>
#include "Common/HostApp.h"
#include "Common/crc.h"
#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/MultiplayerSettings.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerTemplate.h"
#include "Common/QuotedPrintable.h"
#include "Common/OptionPreferences.h"
#include "GameClient/AnimateWindowManager.h"
#include "GameClient/ClientInstance.h"
#include "GameClient/GameText.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Mouse.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/Gadget.h"
#include "GameClient/Shell.h"
#include "GameClient/ShellHooks.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/GameInfoWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/MessageBox.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/IPEnumeration.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/LANGameInfo.h"

Bool LANisShuttingDown = false;
Bool LANbuttonPushed = false;
Bool LANSocketErrorDetected = FALSE;
char *LANnextScreen = nullptr;

static Int	initialGadgetDelay = 2;
static Bool justEntered = FALSE;



LANPreferences::LANPreferences()
{
	loadFromIniFile();
}

LANPreferences::~LANPreferences()
{
}

Bool LANPreferences::loadFromIniFile()
{
	if (rts::ClientInstance::getInstanceId() > 1u)
	{
		AsciiString fname;
		fname.format("Network_Instance%.2u.ini", rts::ClientInstance::getInstanceId());
		return load(fname);
	}

	return load("Network.ini");
}

UnicodeString LANPreferences::getUserName()
{
	UnicodeString ret;

	LANPreferences::const_iterator it = find("UserName");
	if (it != end())
	{
		// Found an user name. Use it if valid.
		ret = QuotedPrintableToUnicodeString(it->second);
		ret.trim();
		// Up to 0.4.0 the lobby saved the computer's name when nobody had typed one.
		UnicodeString computer;
		computer.translate(IPEnumeration().getMachineName());
		computer.truncateTo(g_lanPlayerNameLength);
		if (!ret.isEmpty() && ret.compare(computer) != 0)
		{
			return ret;
		}
	}

	if (rts::ClientInstance::getInstanceId() > 1u)
	{
		// TheSuperHackers @feature Use the instance id as default user name
		// to avoid duplicate names for multiple client instances.
		ret.format(L"Instance%.2d", rts::ClientInstance::getInstanceId());
		return ret;
	}

	// Not the computer's name: strangers see this name online. The number keeps two new players apart.
	static const UnsignedInt number = 1000 + std::random_device{}() % 9000;
	ret.format(L"Player%u", number);
	return ret;
}

Int LANPreferences::getPreferredColor()
{
	Int ret;
	LANPreferences::const_iterator it = find("Color");
	if (it == end())
	{
		return -1;
	}

	ret = atoi(it->second.str());
	if (ret < -1 || ret >= TheMultiplayerSettings->getNumColors())
		ret = -1;

	return ret;
}

Int LANPreferences::getPreferredFaction()
{
	Int ret;
	LANPreferences::const_iterator it = find("PlayerTemplate");
	if (it == end())
	{
		return PLAYERTEMPLATE_RANDOM;
	}

	ret = atoi(it->second.str());
	if (ret == PLAYERTEMPLATE_OBSERVER || ret < PLAYERTEMPLATE_MIN || ret >= ThePlayerTemplateStore->getPlayerTemplateCount())
		ret = PLAYERTEMPLATE_RANDOM;

	if (ret >= 0)
	{
		const PlayerTemplate *fac = ThePlayerTemplateStore->getNthPlayerTemplate(ret);
		if (!fac)
			ret = PLAYERTEMPLATE_RANDOM;
		else if (fac->getStartingBuilding().isEmpty())
			ret = PLAYERTEMPLATE_RANDOM;
	}

	return ret;
}

Bool LANPreferences::usesSystemMapDir()
{
	OptionPreferences::const_iterator it = find("UseSystemMapDir");
	if (it == end())
		return TRUE;

	if (stricmp(it->second.str(), "yes") == 0) {
		return TRUE;
	}
	return FALSE;
}

AsciiString LANPreferences::getPreferredMap()
{
	AsciiString ret;
	LANPreferences::const_iterator it = find("Map");
	if (it == end())
	{
		ret = getDefaultMap(TRUE);
		return ret;
	}

	ret = QuotedPrintableToAsciiString(it->second);
	ret.trim();
	if (ret.isEmpty() || !isValidMap(ret, TRUE))
	{
		ret = getDefaultMap(TRUE);
		return ret;
	}

	return ret;
}

Int LANPreferences::getNumRemoteIPs()
{
	Int ret;
	LANPreferences::const_iterator it = find("NumRemoteIPs");
	if (it == end())
	{
		ret = 0;
		return ret;
	}

	ret = atoi(it->second.str());
	return ret;
}

UnicodeString LANPreferences::getRemoteIPEntry(Int i)
{
	UnicodeString ret;
	AsciiString key;
	key.format("RemoteIP%d", i);

	AsciiString ipstr;
	AsciiString asciientry;

	LANPreferences::const_iterator it = find(key.str());
	if (it == end())
	{
		asciientry = "";
		return ret;
	}

	asciientry = it->second;

	asciientry.nextToken(&ipstr, ":");
	asciientry.set(asciientry.str() + 1); // skip the ':'

	ret.translate(ipstr);
	if (!asciientry.isEmpty())
	{
		ret.concat(L"(");
		ret.concat(QuotedPrintableToUnicodeString(asciientry));
		ret.concat(L")");
	}

	return ret;
}

static const char superweaponRestrictionKey[] = "SuperweaponRestrict";

Bool LANPreferences::getSuperweaponRestricted() const
{
  LANPreferences::const_iterator it = find(superweaponRestrictionKey);
  if (it == end())
  {
    return false;
  }

  return ( it->second.compareNoCase( "yes" ) == 0 );
}

void LANPreferences::setSuperweaponRestricted( Bool superweaponRestricted )
{
  (*this)[superweaponRestrictionKey] = superweaponRestricted ? "Yes" : "No";
}

static const char startingCashKey[] = "StartingCash";
Money LANPreferences::getStartingCash() const
{
  LANPreferences::const_iterator it = find(startingCashKey);
  if (it == end())
  {
    return TheMultiplayerSettings->getDefaultStartingMoney();
  }

  Money money;
  money.deposit( strtoul( it->second.str(), nullptr, 10 ), FALSE, FALSE );

  return money;
}

void LANPreferences::setStartingCash( const Money & startingCash )
{
  AsciiString option;

  option.format( "%d", startingCash.countMoney() );

  (*this)[startingCashKey] = option;
}

// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////


// window ids ------------------------------------------------------------------------------
static NameKeyType parentLanLobbyID = NAMEKEY_INVALID;
static NameKeyType buttonBackID = NAMEKEY_INVALID;
static NameKeyType buttonClearID = NAMEKEY_INVALID;
static NameKeyType buttonHostID = NAMEKEY_INVALID;
static NameKeyType buttonJoinID = NAMEKEY_INVALID;
static NameKeyType buttonDirectConnectID = NAMEKEY_INVALID;
static NameKeyType buttonChatID = NAMEKEY_INVALID;
static NameKeyType staticToolTipID = NAMEKEY_INVALID;
static NameKeyType textEntryPlayerNameID = NAMEKEY_INVALID;
static NameKeyType textEntryChatID = NAMEKEY_INVALID;
static NameKeyType listboxPlayersID = NAMEKEY_INVALID;
static NameKeyType staticTextGameInfoID = NAMEKEY_INVALID;


// Window Pointers ------------------------------------------------------------------------
static GameWindow *parentLanLobby = nullptr;
static GameWindow *buttonBack = nullptr;
static GameWindow *buttonClear = nullptr;
static GameWindow *buttonHost = nullptr;
static GameWindow *buttonJoin = nullptr;
static GameWindow *buttonDirectConnect = nullptr;
static GameWindow *buttonChat = nullptr;
static GameWindow *staticToolTip = nullptr;
static GameWindow *textEntryPlayerName = nullptr;
static GameWindow *textEntryChat = nullptr;
static GameWindow *staticTextGameInfo = nullptr;

//external declarations of the Gadgets the callbacks can use
NameKeyType listboxChatWindowID = NAMEKEY_INVALID;
GameWindow *listboxChatWindow = nullptr;
GameWindow *listboxPlayers = nullptr;
NameKeyType listboxGamesID = NAMEKEY_INVALID;
GameWindow *listboxGames = nullptr;

// hack to disable framerate limiter in LAN games
//static Bool shellmapOn;
static Bool useFpsLimit;
static UnicodeString defaultName;

static void playerTooltip(GameWindow *window,
													WinInstanceData *instData,
													UnsignedInt mouse)
{
	Int x, y, row, col;
	x = LOLONGTOSHORT(mouse);
	y = HILONGTOSHORT(mouse);

	GadgetListBoxGetEntryBasedOnXY(window, x, y, row, col);

	if (row == -1 || col == -1)
	{
		//TheMouse->setCursorTooltip( TheGameText->fetch("TOOLTIP:LobbyPlayers") );
		return;
	}

	UnsignedInt playerIP = (UnsignedInt)(uintptr_t)GadgetListBoxGetItemData( window, row, 0 );
	LANPlayer *player = TheLAN->LookupPlayer(playerIP);
	if (!player)
	{
		DEBUG_CRASH(("No player info in listbox!"));
		//TheMouse->setCursorTooltip( TheGameText->fetch("TOOLTIP:LobbyPlayers") );
		return;
	}

	setLANPlayerTooltip(player);
}


// THE ONLINE LOBBY ///////////////////////////////////////////////////////////////////////////////
// The layout is the game's own for its old online service, arranged and coloured as players know it from there.
static NameKeyType buttonRefreshID = NAMEKEY_INVALID;
static NameKeyType buttonSortNewestID = NAMEKEY_INVALID;
static NameKeyType buttonSortMapID = NAMEKEY_INVALID;
static NameKeyType buttonAccountID = NAMEKEY_INVALID;
static NameKeyType buttonUploadsID = NAMEKEY_INVALID;
static NameKeyType buttonQuickMatchID = NAMEKEY_INVALID;
static GameWindow *buttonQuickMatch = nullptr;
static Int accountShown = -1; // state and switch, -1: not yet
static unsigned accountMessage = 0, accountPeople = 0;
static GameWindow *arrowNewest = nullptr;
static GameWindow *arrowMap = nullptr;
static Bool focusOnChat = FALSE;
static Bool sortByMap = FALSE;
static Bool sortAscending = FALSE; // the newest first

// The match in a row, or null. A row keeps a pointer, which counts only while the match is still in the list.
static LANGameInfo *gameInRow(Int row)
{
	const void *data = row >= 0 ? GadgetListBoxGetItemData(listboxGames, row, 0) : nullptr;
	for (Int i = 0; data; ++i)
	{
		LANGameInfo *game = TheLAN->LookupGameByListOffset(i);
		if (!game || game == data)
			return game;
	}
	return nullptr;
}

static UnicodeString mapOf(LANGameInfo *game)
{
	// Not findMap: for a name that is not there it searches all maps and the disk, and strangers can announce 200 made-up ones again and again
	for (const char slash : { '\\', '/' })
	{
		std::string key = game->getMap().str();
		for (char &c : key) c = c == '\\' || c == '/' ? slash : (char)tolower((unsigned char)c);
		const MapCache::const_iterator map = TheMapCache->find(AsciiString(key.c_str()));
		if (map != TheMapCache->end())
			return map->second.m_displayName;
	}
	UnicodeString text;
	text.translate(getFileName(game->getMap().str()));
	return text;
}

static void countSeats(LANGameInfo *game, Int &taken, Int &seats)
{
	taken = seats = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = game->getConstSlot(i);
		if (slot->isOccupied()) ++taken;
		if (slot->isOccupied() || slot->isOpen()) ++seats;
	}
}

static void updateOnlineButtons()
{
	Int row = -1;
	GadgetListBoxGetSelected(listboxGames, &row);
	const LANGameInfo *game = gameInRow(row);
	buttonJoin->winEnable(game && !game->isGameInProgress());
	if (arrowNewest) { arrowNewest->winHide(sortByMap); arrowNewest->winEnable(sortAscending); }
	if (arrowMap) { arrowMap->winHide(!sortByMap); arrowMap->winEnable(sortAscending); }
}

void LanShowOnlineGames(LANGameInfo *gameList)
{
	if (!listboxGames)
		return;
	Int row = -1;
	GadgetListBoxGetSelected(listboxGames, &row);
	const void *selected = row >= 0 ? GadgetListBoxGetItemData(listboxGames, row, 0) : nullptr;
	const Int top = GadgetListBoxGetTopVisibleEntry(listboxGames);

	struct Entry { LANGameInfo *game; UnicodeString map; };
	std::vector<Entry> games;
	for (LANGameInfo *game = gameList; game; game = game->getNext())
		games.push_back({game, mapOf(game)});
	std::sort(games.begin(), games.end(), [](const Entry &a, const Entry &b) {
		if (a.game->isGameInProgress() != b.game->isGameInProgress()) return !a.game->isGameInProgress();
		const Int byMap = sortByMap ? a.map.compareNoCase(b.map) : 0;
		if (byMap) return sortAscending ? byMap < 0 : byMap > 0;
		return sortAscending && !sortByMap ? a.game->getAge() < b.game->getAge() : a.game->getAge() > b.game->getAge();
	});

	GadgetListBoxReset(listboxGames);
	Int again = -1;
	for (size_t i = 0; i < games.size(); ++i)
	{
		LANGameInfo *game = games[i].game;
		Int taken, seats;
		countSeats(game, taken, seats);
		const Bool off = game->isGameInProgress() || !game->getSimulationRate();
		const Color color = off ? gameInProgressColor : i % 2 ? GameMakeColor(191, 198, 201, 255) : gameColor;
		const Color seatColor = off ? color : taken >= seats ? GameMakeColor(255, 80, 80, 255) : taken * 10 >= seats * 6 ? GameMakeColor(16, 173, 144, 255) : color;
		UnicodeString number;
		number.format(L"%d/%d", taken, seats);
		UnicodeString name = game->getPlayerName(0);
		if (game->isGameInProgress())
			name.concat(L" (playing)");
		const Int added = GadgetListBoxAddEntryText(listboxGames, name, color, -1, 0);
		if (added < 0)
			break;
		GadgetListBoxAddEntryText(listboxGames, games[i].map, color, added, 1);
		GadgetListBoxAddEntryText(listboxGames, number, seatColor, added, 3);
		GadgetListBoxSetItemData(listboxGames, game, added, 0);
		if (game == selected)
			again = added;
	}
	if (games.empty())
		GadgetListBoxAddEntryText(listboxGames, UnicodeString(L"No matches are open"), GameMakeColor(255, 194, 15, 255), -1, 0);
	if (again >= 0)
		GadgetListBoxSetSelected(listboxGames, again);
	GadgetListBoxSetTopVisibleEntry(listboxGames, top);
	updateOnlineButtons();
}

static void onlineGameTooltip(GameWindow *window, WinInstanceData *instData, UnsignedInt mouse)
{
	Int row, col;
	GadgetListBoxGetEntryBasedOnXY(window, LOLONGTOSHORT(mouse), HILONGTOSHORT(mouse), row, col);
	LANGameInfo *game = gameInRow(row);
	if (!game)
		return;
	UnicodeString text = mapOf(game);
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = game->getConstSlot(i);
		if (!slot->isOccupied())
			continue;
		text.concat(L"\n");
		text.concat(slot->getName());
	}
	TheMouse->setCursorTooltip(text);
}

static Bool signedIn() { return LanIsOnline() && TheHostApp.account && TheHostApp.account().state == HostApp::SIGNED_IN; }

// The row at the bottom. The button for signing in is only there when there is a website for it.
static void arrangeButtons(Bool account)
{
	GameWindow *sign = TheWindowManager->winGetWindowFromId(nullptr, buttonAccountID);
	if (!buttonQuickMatch || !buttonHost || !buttonJoin || !buttonBack)
		return;
	std::vector<GameWindow *> row = { buttonHost, buttonJoin, buttonQuickMatch };
	if (account && sign)
		row.push_back(sign);
	row.push_back(buttonBack);
	ICoord2D first, last, size;
	buttonHost->winGetPosition(&first.x, &first.y);
	buttonBack->winGetPosition(&last.x, &last.y);
	buttonBack->winGetSize(&size.x, &size.y);
	const Int whole = last.x + size.x - first.x, gap = whole / 60, count = (Int)row.size(), width = (whole - gap * (count - 1)) / count;
	for (Int i = 0; i < count; ++i)
	{
		const Int x = i == count - 1 ? last.x + size.x - width : first.x + i * (width + gap);
		row[i]->winSetPosition(x, first.y);
		row[i]->winSetSize(width, size.y);
	}
}

// It looks like the button for joining, which stands beside it.
static void makeQuickMatchButton()
{
	buttonQuickMatch = nullptr;
	buttonQuickMatchID = NAMEKEY_INVALID;
	if (!TheHostApp.quickSearch || !buttonJoin)
		return;
	ICoord2D at, size;
	buttonJoin->winGetPosition(&at.x, &at.y);
	buttonJoin->winGetSize(&size.x, &size.y);
	WinInstanceData data;
	data.init();
	data.m_id = buttonQuickMatchID = LanLobbyKey("ButtonQuickMatch");
	data.m_style = GWS_PUSH_BUTTON | GWS_MOUSE_TRACK;
	data.m_decoratedNameString = "WOLCustomLobby.wnd:ButtonQuickMatch";
	buttonQuickMatch = TheWindowManager->gogoGadgetPushButton(buttonJoin->winGetParent(), WIN_STATUS_ENABLED | WIN_STATUS_IMAGE, at.x, at.y, size.x, size.y, &data, buttonJoin->winGetFont(), FALSE);
	if (!buttonQuickMatch)
		return;
	for (Int i = 0; i < MAX_DRAW_DATA; ++i)
	{
		buttonQuickMatch->winSetEnabledImage(i, buttonJoin->winGetEnabledImage(i));
		buttonQuickMatch->winSetDisabledImage(i, buttonJoin->winGetDisabledImage(i));
		buttonQuickMatch->winSetHiliteImage(i, buttonJoin->winGetHiliteImage(i));
	}
	buttonQuickMatch->winSetEnabledTextColors(buttonJoin->winGetEnabledTextColor(), buttonJoin->winGetEnabledTextBorderColor());
	buttonQuickMatch->winSetDisabledTextColors(buttonJoin->winGetDisabledTextColor(), buttonJoin->winGetDisabledTextBorderColor());
	buttonQuickMatch->winSetHiliteTextColors(buttonJoin->winGetHiliteTextColor(), buttonJoin->winGetHiliteTextBorderColor());
	GadgetButtonSetText(buttonQuickMatch, TheGameText->fetch("GUI:QuickMatch"));
	buttonQuickMatch->winSetTooltip(UnicodeString(L"Finds an opponent for a match of one against one"));
	arrangeButtons(FALSE);
}

// The two buttons of the account, the name, and what there is to tell. For every picture.
static void showAccount()
{
	if (!LanIsOnline() || !TheHostApp.account || !TheLAN)
		return;
	const HostApp::Account account = TheHostApp.account();
	if (account.messages != accountMessage)
	{
		accountMessage = account.messages;
		UnicodeString text;
		text.translate(account.message.c_str());
		GadgetListBoxAddEntryText(listboxChatWindow, text, chatSystemColor, -1, 0);
	}
	if (account.people != accountPeople)
	{
		accountPeople = account.people;
		TheLAN->OnPlayerList(nullptr);
	}
	const Int now = account.state * 3 + account.uploads;
	if (now == accountShown)
		return;
	const Bool wasSignedIn = accountShown >= HostApp::SIGNED_IN * 3;
	accountShown = now;
	const Bool isSignedIn = account.state == HostApp::SIGNED_IN;
	if (GameWindow *w = TheWindowManager->winGetWindowFromId(nullptr, buttonAccountID))
	{
		w->winHide(!account.there);
		arrangeButtons(account.there);
		GadgetButtonSetText(w, UnicodeString(isSignedIn ? L"Sign out" : account.state == HostApp::SIGNING_IN ? L"Cancel sign-in" : L"Sign in"));
		w->winSetTooltip(UnicodeString(isSignedIn ? L"After signing out you play as a guest, and matches do not count for your account" : L"Opens the Coldwake website in your browser"));
	}
	if (GameWindow *w = TheWindowManager->winGetWindowFromId(nullptr, buttonUploadsID))
	{
		w->winHide(!isSignedIn);
		GadgetButtonSetText(w, UnicodeString(account.uploads == 2 ? L"Upload: replay + my view" : account.uploads ? L"Upload: replay only" : L"Upload: nothing"));
		w->winSetTooltip(UnicodeString(L"What the website gets after an online match, besides the result. Everybody can watch it there. With my view, others can also see the match as you saw it: your camera, mouse and clicks"));
	}
	if (textEntryPlayerName && isSignedIn != wasSignedIn)
	{
		UnicodeString name;
		if (isSignedIn)
			name.translate(account.name.c_str());
		else
			name = LANPreferences().getUserName();
		name.truncateTo(g_lanPlayerNameLength);
		GadgetTextEntrySetText(textEntryPlayerName, name);
		textEntryPlayerName->winSetDisabledTextColors(textEntryPlayerName->winGetEnabledTextColor(), textEntryPlayerName->winGetEnabledTextBorderColor());
		textEntryPlayerName->winEnable(!isSignedIn);
		TheLAN->RequestSetName(name);
	}
}

static void initOnlineLobby()
{
	accountShown = -1;
	buttonQuickMatch = nullptr;
	buttonAccountID = buttonUploadsID = buttonQuickMatchID = NAMEKEY_INVALID;
	buttonRefreshID = buttonSortNewestID = buttonSortMapID = NAMEKEY_INVALID;
	arrowNewest = arrowMap = nullptr;
	if (!LanIsOnline())
		return;

	const auto part = [](const char *name) { return TheWindowManager->winGetWindowFromId(nullptr, LanLobbyKey(name)); };
	buttonRefreshID = LanLobbyKey("ButtonRefresh");
	buttonSortNewestID = LanLobbyKey("ButtonSortAlpha");
	buttonSortMapID = LanLobbyKey("ButtonSortPing");
	arrowNewest = part("WindowSortAlpha");
	arrowMap = part("WindowSortPing");
	if (GameWindow *w = part("ButtonSortAlpha")) GadgetButtonSetText(w, UnicodeString(L"Sort by Newest"));
	if (GameWindow *w = part("ButtonSortPing")) GadgetButtonSetText(w, UnicodeString(L"Sort by Map"));
	for (const char *name : { "ButtonBuddy", "ButtonSortBuddies", "WindowSortBuddies" })
		if (GameWindow *w = part(name)) w->winHide(TRUE);
	if (TheHostApp.account)
	{
		buttonAccountID = LanLobbyKey("ButtonBuddy");
		buttonUploadsID = LanLobbyKey("ButtonSortBuddies");
		if (GameWindow *w = part("ButtonBuddy")) w->winHide(FALSE);
	}
	listboxGames->winSetTooltipFunc(onlineGameTooltip);
	makeQuickMatchButton();

	// The name stands where the old service had its list of rooms, and looks like the line for the chat.
	GameWindow *rooms = part("ComboBoxGroupRooms");
	if (!rooms)
		return;
	rooms->winHide(TRUE);
	ICoord2D at, size;
	rooms->winGetPosition(&at.x, &at.y);
	rooms->winGetSize(&size.x, &size.y);
	const Int labelWidth = size.x * 3 / 10;

	WinInstanceData label, entry;
	TextData labelData;
	EntryData entryData;
	label.init();
	entry.init();
	memset(&labelData, 0, sizeof(labelData));
	memset(&entryData, 0, sizeof(entryData));
	labelData.centeredVertically = TRUE;
	entryData.maxTextLen = g_lanPlayerNameLength;
	label.m_style = GWS_STATIC_TEXT | GWS_MOUSE_TRACK;
	entry.m_id = textEntryPlayerNameID;
	entry.m_style = GWS_ENTRY_FIELD | GWS_MOUSE_TRACK | GWS_TAB_STOP;
	entry.m_decoratedNameString = "WOLCustomLobby.wnd:TextEntryPlayerName";
	GameFont *font = textEntryChat->winGetFont();
	if (GameWindow *w = TheWindowManager->gogoGadgetStaticText(rooms->winGetParent(), WIN_STATUS_ENABLED, at.x, at.y, labelWidth, size.y, &label, &labelData, font, FALSE))
	{
		w->winSetEnabledTextColors(GameMakeColor(254, 254, 254, 255), GameMakeColor(0, 0, 0, 255));
		GadgetStaticTextSetText(w, UnicodeString(L"Your name"));
	}
	textEntryPlayerName = TheWindowManager->gogoGadgetTextEntry(rooms->winGetParent(), WIN_STATUS_ENABLED | WIN_STATUS_IMAGE, at.x + labelWidth, at.y, size.x - labelWidth, size.y, &entry, &entryData, font, FALSE);
	if (!textEntryPlayerName)
		return;
	for (Int i = 0; i < 4; ++i)
	{
		textEntryPlayerName->winSetEnabledImage(i, textEntryChat->winGetEnabledImage(i));
		textEntryPlayerName->winSetDisabledImage(i, textEntryChat->winGetDisabledImage(i));
		textEntryPlayerName->winSetHiliteImage(i, textEntryChat->winGetHiliteImage(i));
	}
	textEntryPlayerName->winSetEnabledTextColors(textEntryChat->winGetEnabledTextColor(), textEntryChat->winGetEnabledTextBorderColor());
	textEntryPlayerName->winSetHiliteTextColors(textEntryChat->winGetHiliteTextColor(), textEntryChat->winGetHiliteTextBorderColor());
}

// The buttons which only the online lobby has. True: it was one of them.
static Bool onlineButton(Int id)
{
	if (!LanIsOnline())
		return FALSE;
	if (id == buttonRefreshID)
	{
		static UnsignedInt last = 0;
		const UnsignedInt now = timeGetTime();
		if (!last || now - last > 3000)
		{
			last = now;
			TheLAN->RequestLocations();
		}
		return TRUE;
	}
	if (buttonQuickMatch && id == buttonQuickMatchID)
	{
		TheShell->push("Menus/WOLQuickMatchMenu.wnd");
		return TRUE;
	}
	if (id == buttonAccountID || id == buttonUploadsID)
	{
		TheHostApp.accountWish(id == buttonAccountID ? HostApp::SIGN_IN_OR_OUT : HostApp::SWITCH_UPLOADS);
		return TRUE;
	}
	if (id != buttonSortNewestID && id != buttonSortMapID)
		return FALSE;
	const Bool map = id == buttonSortMapID;
	sortAscending = map == sortByMap ? !sortAscending : map; // maps begin at A, matches with the newest
	sortByMap = map;
	LanShowOnlineGames(TheLAN->LookupGameByListOffset(0));
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Initialize the Lan Lobby Menu */
//-------------------------------------------------------------------------------------------------
void LanLobbyMenuInit( WindowLayout *layout, void *userData )
{
	LANnextScreen = nullptr;
	LANbuttonPushed = false;
	LANisShuttingDown = false;

	// get the ids for our controls
	parentLanLobbyID = LanLobbyKey( "LanLobbyMenuParent", "WOLLobbyMenuParent" );
	buttonBackID = LanLobbyKey( "ButtonBack" );
	buttonClearID = LanLobbyKey( "ButtonClear" );
	buttonHostID = LanLobbyKey( "ButtonHost" );
	buttonJoinID = LanLobbyKey( "ButtonJoin" );
	buttonDirectConnectID = LanLobbyKey( "ButtonDirectConnect" );
	buttonChatID = LanLobbyKey( "ButtonEmote" ); // TODO Rename ButtonEmote to ButtonChat in .wnd file
	staticToolTipID = LanLobbyKey( "StaticToolTip" );
	textEntryPlayerNameID = LanLobbyKey( "TextEntryPlayerName" );
	textEntryChatID = LanLobbyKey( "TextEntryChat" );
	listboxPlayersID = LanLobbyKey( "ListboxPlayers" );
	listboxChatWindowID = LanLobbyKey( "ListboxChatWindowLanLobby", "ListboxChat" );
	listboxGamesID = LanLobbyKey( "ListboxGames", "ListboxGamesLarge" );
	staticTextGameInfoID = LanLobbyKey( "StaticTextGameInfo" );


	// Get pointers to the window buttons
	parentLanLobby = TheWindowManager->winGetWindowFromId( nullptr, parentLanLobbyID );
	buttonBack = TheWindowManager->winGetWindowFromId( nullptr,  buttonBackID);
	buttonClear = TheWindowManager->winGetWindowFromId( nullptr,  buttonClearID);
	buttonHost = TheWindowManager->winGetWindowFromId( nullptr, buttonHostID );
	buttonJoin = TheWindowManager->winGetWindowFromId( nullptr, buttonJoinID );
	buttonDirectConnect = TheWindowManager->winGetWindowFromId( nullptr, buttonDirectConnectID );
	buttonChat = TheWindowManager->winGetWindowFromId( nullptr,buttonChatID  );
	staticToolTip = TheWindowManager->winGetWindowFromId( nullptr, staticToolTipID );
	textEntryPlayerName = TheWindowManager->winGetWindowFromId( nullptr, textEntryPlayerNameID );
	textEntryChat = TheWindowManager->winGetWindowFromId( nullptr, textEntryChatID );
	listboxPlayers = TheWindowManager->winGetWindowFromId( nullptr, listboxPlayersID );
	listboxChatWindow = TheWindowManager->winGetWindowFromId( nullptr, listboxChatWindowID );
	listboxGames = TheWindowManager->winGetWindowFromId( nullptr, listboxGamesID );
	staticTextGameInfo = TheWindowManager->winGetWindowFromId( nullptr, staticTextGameInfoID );
	initOnlineLobby();
	listboxPlayers->winSetTooltipFunc(playerTooltip);

	// Show Menu
	layout->hide( FALSE );

	// Init LAN API Singleton
	if (!TheLAN)
	{
		TheLAN = NEW LANAPI();	/// @todo clh delete TheLAN and
		useFpsLimit = TheGlobalData->m_useFpsLimit;
	}
	else
	{
		TheWritableGlobalData->m_useFpsLimit = useFpsLimit;
		TheLAN->reset();
	}

	// Choose an IP address, then initialize the LAN singleton
	OptionPreferences optionPrefs;
	UnsignedInt preferredLANIP = optionPrefs.getLANIPAddress();
	UnsignedInt IP = preferredLANIP ? preferredLANIP : TheGlobalData->m_defaultIP;
	IPEnumeration IPs;
	EnumeratedIP *IPlist = IPs.getAddresses();
	const WideChar* IPSource;
	Bool foundPreferredIP = FALSE;

	for (EnumeratedIP *candidate = IPlist; candidate != nullptr; candidate = candidate->getNext())
	{
		/* 		fprintf(stderr, "[LAN86] LanLobbyMenuInit enumerated candidate %d.%d.%d.%d\n",
			PRINTF_IP_AS_4_INTS(candidate->getIP()));
		fflush(stderr); */
		if (candidate->getIP() == IP)
		{
			foundPreferredIP = TRUE;
			break;
		}
	}
	/* 	fprintf(stderr, "[LAN86] LanLobbyMenuInit preferredLANIP=%d.%d.%d.%d globalDefaultIP=%d.%d.%d.%d foundPreferred=%d\n",
		PRINTF_IP_AS_4_INTS(preferredLANIP), PRINTF_IP_AS_4_INTS(TheGlobalData->m_defaultIP), foundPreferredIP);
	fflush(stderr); */

	if (IP != 0 && foundPreferredIP)
	{
		IPSource = (preferredLANIP == IP) ? L"Options LAN IP" : L"Global default LAN IP";
		// GeneralsX @build GitHubCopilot 12/04/2026 Make LAN lobby explicitly honor configured LAN IP preference when it is still valid.
		/* 		fprintf(stderr, "[LAN86] LanLobbyMenuInit - using preferred LAN IP %d.%d.%d.%d from %ls\n",
			PRINTF_IP_AS_4_INTS(IP), IPSource);
		fflush(stderr); */
	}
	else
	{
		/*
		while (IPlist && IPlist->getNext())
		{
			IPlist = IPlist->getNext();
		}
		*/
		DEBUG_ASSERTCRASH(IPlist, ("No IP addresses found!"));
		if (!IPlist)
		{
			/// @todo: display error and exit lan lobby if no IPs are found
		}

		IPSource = L"Enumerated LAN IP fallback";
		IP = IPlist->getIP();
		// GeneralsX @build GitHubCopilot 11/04/2026 Log auto-selected LAN IP to diagnose cross-platform discovery failures.
		/* 		fprintf(stderr, "[LAN86] LanLobbyMenuInit - auto-selected LAN IP %d.%d.%d.%d from enumeration\n",
			PRINTF_IP_AS_4_INTS(IP));
		fprintf(stderr, "[LAN86] LanLobbyMenuInit fallback IP %d.%d.%d.%d preferred=%d.%d.%d.%d found=%d\n",
			PRINTF_IP_AS_4_INTS(IP), PRINTF_IP_AS_4_INTS(preferredLANIP), foundPreferredIP);
		fflush(stderr); */
	}

	if (foundPreferredIP)
	{
		/* 		fprintf(stderr, "[LAN86] LanLobbyMenuInit preferred IP source=%ls ip=%d.%d.%d.%d\n",
			IPSource, PRINTF_IP_AS_4_INTS(IP));
		fflush(stderr); */
	}
#if defined(RTS_DEBUG)
	UnicodeString str;
	str.format(L"%s: %d.%d.%d.%d", IPSource, PRINTF_IP_AS_4_INTS(IP));
	GadgetListBoxAddEntryText(listboxChatWindow, str, chatSystemColor, -1, 0);
#endif

	// TheLAN->init() sets us to be in a LAN menu screen automatically.
	TheLAN->init();
	// GeneralsX @build GitHubCopilot 11/04/2026 Log LAN bind attempt from lobby startup path.
	/* 	fprintf(stderr, "[LAN86] LanLobbyMenuInit SetLocalIP begin %d.%d.%d.%d\n", PRINTF_IP_AS_4_INTS(IP));
	fflush(stderr); */
	if (TheLAN->SetLocalIP(IP) == FALSE) {
		LANSocketErrorDetected = TRUE;
		// GeneralsX @build GitHubCopilot 11/04/2026 Explicit failure breadcrumb for LAN socket initialization.
		/* 		fprintf(stderr, "[LAN86] LanLobbyMenuInit SetLocalIP failed %d.%d.%d.%d\n", PRINTF_IP_AS_4_INTS(IP));
		fflush(stderr); */
	}
	else
	{
		// GeneralsX @build GitHubCopilot 11/04/2026 Explicit success breadcrumb for LAN socket initialization.
		/* 		fprintf(stderr, "[LAN86] LanLobbyMenuInit SetLocalIP ok %d.%d.%d.%d\n", PRINTF_IP_AS_4_INTS(IP));
		fflush(stderr); */
	}

	//Initialize the gadgets on the window
	//UnicodeString	txtInput;
	//txtInput.translate(IPs.getMachineName());
	LANPreferences prefs;
	defaultName = prefs.getUserName();
	defaultName.truncateTo(g_lanPlayerNameLength);

	if (textEntryPlayerName)
		GadgetTextEntrySetText( textEntryPlayerName, defaultName);
	// Clear the text entry line
	GadgetTextEntrySetText(textEntryChat, UnicodeString::TheEmptyString);

	GadgetListBoxReset(listboxPlayers);
	GadgetListBoxReset(listboxGames);
	if (LanIsOnline())
		LanShowOnlineGames(nullptr);

	defaultName.truncateTo(g_lanPlayerNameLength);
	TheLAN->RequestSetName(defaultName);
	// GeneralsX @build GitHubCopilot 11/04/2026 Trace initial LAN discovery request from menu bootstrap.
	/* 	fprintf(stderr, "[LAN86] LanLobbyMenuInit RequestLocations initial\n");
	fflush(stderr); */
	TheLAN->RequestLocations();

	/*
	UnicodeString unicodeChat;

	unicodeChat = L"Local IP list:";
	GadgetListBoxAddEntryText(listboxChatWindow, unicodeChat, chatSystemColor, -1, 0);

	IPlist = IPs.getAddresses();
	while (IPlist)
	{
		unicodeChat.translate(IPlist->getIPstring());
		GadgetListBoxAddEntryText(listboxChatWindow, unicodeChat, chatSystemColor, -1, 0);
		IPlist = IPlist->getNext();
	}
	*/

	// Set Keyboard to Main Parent
	//TheWindowManager->winSetFocus( parentLanLobby );
	TheWindowManager->winSetFocus( textEntryChat );
	if (!LanIsOnline())
		CreateLANGameInfoWindow(staticTextGameInfo);

	//TheShell->showShellMap(FALSE);
	//shellmapOn = FALSE;
	// coming out of a game, re-load the shell map
	TheShell->showShellMap(TRUE);

	// check for MOTD
	TheLAN->checkMOTD();
	layout->hide(FALSE);
	layout->bringForward();

	justEntered = TRUE;
	focusOnChat = LanIsOnline();
	initialGadgetDelay = 2;
	GameWindow *win = TheWindowManager->winGetWindowFromId(nullptr, LanLobbyKey("GadgetParent"));
	if(win)
		win->winHide(TRUE);


	// animate controls
	//TheShell->registerWithAnimateManager(parentLanLobby, WIN_ANIMATION_SLIDE_TOP, TRUE);
//	TheShell->registerWithAnimateManager(buttonHost, WIN_ANIMATION_SLIDE_LEFT, TRUE, 600);
//	TheShell->registerWithAnimateManager(buttonJoin, WIN_ANIMATION_SLIDE_LEFT, TRUE, 400);
//	TheShell->registerWithAnimateManager(buttonDirectConnect, WIN_ANIMATION_SLIDE_LEFT, TRUE, 200);
//	//TheShell->registerWithAnimateManager(buttonOptions, WIN_ANIMATION_SLIDE_LEFT, TRUE, 1);
//	TheShell->registerWithAnimateManager(buttonBack, WIN_ANIMATION_SLIDE_RIGHT, TRUE, 1);

}

//-------------------------------------------------------------------------------------------------
/** This is called when a shutdown is complete for this menu */
//-------------------------------------------------------------------------------------------------
static void shutdownComplete( WindowLayout *layout )
{

	LANisShuttingDown = false;

	// hide the layout
	layout->hide( TRUE );

	// our shutdown is complete
	TheShell->shutdownComplete( layout, (LANnextScreen != nullptr) );

	if (LANnextScreen != nullptr)
	{
		TheShell->push(LANnextScreen);
	}

	LANnextScreen = nullptr;

}

//-------------------------------------------------------------------------------------------------
/** Lan Lobby menu shutdown method */
//-------------------------------------------------------------------------------------------------
void LanLobbyMenuShutdown( WindowLayout *layout, void *userData )
{
	LANPreferences prefs;
	if (textEntryPlayerName && !signedIn()) // the guest's name stays as it was
		prefs["UserName"] = UnicodeStringToQuotedPrintable(GadgetTextEntryGetText( textEntryPlayerName ));
	prefs.write();

	DestroyGameInfoWindow();
	// hide menu
	//layout->hide( TRUE );

	TheLAN->RequestLobbyLeave( true );

	// Reset the LAN singleton
	//TheLAN->reset();

	// our shutdown is complete
	//TheShell->shutdownComplete( layout );
	TheWritableGlobalData->m_useFpsLimit = useFpsLimit;

	LANisShuttingDown = true;

	// if we are shutting down for an immediate pop, skip the animations
	Bool popImmediate = *(Bool *)userData;

	LANSocketErrorDetected = FALSE;

	if( popImmediate )
	{

		shutdownComplete( layout );
		return;

	}

	TheShell->reverseAnimatewindow();
	TheTransitionHandler->reverse(LanIsOnline() ? "WOLCustomLobbyFade" : "LanLobbyFade");
	//if(	shellmapOn)
//		TheShell->showShellMap(TRUE);
}


//-------------------------------------------------------------------------------------------------
/** Lan Lobby menu update method */
//-------------------------------------------------------------------------------------------------
void LanLobbyMenuUpdate( WindowLayout * layout, void *userData)
{
	if (TheGameLogic->isInShellGame() && TheGameLogic->getFrame() == 1)
	{
		SignalUIInteraction(SHELL_SCRIPT_HOOK_LAN_ENTERED_FROM_GAME);
	}

	if(justEntered)
	{
		if(initialGadgetDelay == 1)
		{
			TheTransitionHandler->setGroup(LanIsOnline() ? "WOLCustomLobbyFade" : "LanLobbyFade");
			initialGadgetDelay = 2;
			justEntered = FALSE;
		}
		else
			initialGadgetDelay--;
	}

	if (focusOnChat && !justEntered && TheTransitionHandler->isFinished()) // the fade hides everything, which takes the focus away
	{
		focusOnChat = FALSE;
		if (!LANisShuttingDown && !TheWindowManager->winGetFocus())
			TheWindowManager->winSetFocus(textEntryChat);
	}

	if(LANisShuttingDown && TheShell->isAnimFinished() && TheTransitionHandler->isFinished())
		shutdownComplete(layout);

	if (TheShell->isAnimFinished() && !LANbuttonPushed && TheLAN)
		TheLAN->update();

	if (!justEntered && !LANbuttonPushed && !LANisShuttingDown)
		showAccount();

	if (LANSocketErrorDetected == TRUE) {
		LANSocketErrorDetected = FALSE;
		DEBUG_LOG(("SOCKET ERROR!  BAILING!"));
		MessageBoxOk(TheGameText->fetch("GUI:NetworkError"), TheGameText->fetch("GUI:SocketError"), nullptr);

		// we have a socket problem, back out to the main menu.
		TheWindowManager->winSendSystemMsg(buttonBack->winGetParent(), GBM_SELECTED,
																			 (WindowMsgData)buttonBack, buttonBackID);
	}


}

//-------------------------------------------------------------------------------------------------
/** Lan Lobby menu input callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType LanLobbyMenuInput( GameWindow *window, UnsignedInt msg,
																			 WindowMsgData mData1, WindowMsgData mData2 )
{
	switch( msg )
	{

		// --------------------------------------------------------------------------------------------
		case GWM_CHAR:
		{
			UnsignedByte key = mData1;
			UnsignedByte state = mData2;
			if (LANbuttonPushed)
				break;

			switch( key )
			{

				// ----------------------------------------------------------------------------------------
				case KEY_ESC:
				{

					//
					// send a simulated selected event to the parent window of the
					// back/exit button
					//
					if( BitIsSet( state, KEY_STATE_UP ) )
					{
						TheWindowManager->winSendSystemMsg( window, GBM_SELECTED,
																							(WindowMsgData)buttonBack, buttonBackID );

					}

					// don't let key fall through anywhere else
					return MSG_HANDLED;

				}

			}

		}

	}

	return MSG_IGNORED;
}

//-------------------------------------------------------------------------------------------------
/** Lan Lobby menu window system callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType LanLobbyMenuSystem( GameWindow *window, UnsignedInt msg,
														 WindowMsgData mData1, WindowMsgData mData2 )
{
	UnicodeString txtInput;

	switch( msg )
	{


		case GWM_CREATE:
			{
				SignalUIInteraction(SHELL_SCRIPT_HOOK_LAN_OPENED);
				break;
			}

		case GWM_DESTROY:
			{
				SignalUIInteraction(SHELL_SCRIPT_HOOK_LAN_CLOSED);
				break;
			}

		case GWM_INPUT_FOCUS:
			{
				// if we're givin the opportunity to take the keyboard focus we must say we want it
				if( mData1 == TRUE )
					*(Bool *)mData2 = TRUE;

				return MSG_HANDLED;
			}
		case GLM_DOUBLE_CLICKED:
			{
				if (LANbuttonPushed)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
				if( controlID == listboxGamesID )
				{
					int rowSelected = mData2;

					if (rowSelected >= 0)
					{
						LANGameInfo * theGame = gameInRow(rowSelected);
						if (theGame)
						{
							TheLAN->RequestGameJoin(theGame);
						}
					}
				}
				break;
			}
		case GLM_SELECTED:
			{
				if (LANbuttonPushed)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
				if( controlID == listboxGamesID )
				{
					int rowSelected = mData2;
					if (LanIsOnline())
					{
						updateOnlineButtons();
						break;
					}
					if( rowSelected < 0 )
					{
						HideGameInfoWindow(TRUE);
						break;
					}
					LANGameInfo * theGame = gameInRow(rowSelected);
					if (theGame)
						RefreshGameInfoWindow(theGame, theGame->getName());
					else
						HideGameInfoWindow(TRUE);

				}
				break;
			}
		case GBM_SELECTED:
			{
				if (LANbuttonPushed)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();

				if ( controlID == buttonBackID )
				{
					//shellmapOn = TRUE;
					LANbuttonPushed = true;
					DEBUG_LOG(("Back was hit - popping to main menu"));
					TheShell->pop();
					delete TheLAN;
					TheLAN = nullptr;
					//TheTransitionHandler->reverse("LanLobbyFade");

				}
				else if ( controlID == buttonHostID )
				{
					TheLAN->RequestGameCreate( L"", FALSE);

				}
				else if ( controlID == buttonClearID )
				{
					GadgetTextEntrySetText(textEntryPlayerName, UnicodeString::TheEmptyString);
					TheWindowManager->winSendSystemMsg( window,
																						GEM_UPDATE_TEXT,
																						(WindowMsgData)textEntryPlayerName,
																						0 );

				}
				else if ( controlID == buttonJoinID )
				{

					//TheShell->push( "Menus/LanGameOptionsMenu.wnd" );

					int rowSelected = -1;
					GadgetListBoxGetSelected( listboxGames, &rowSelected );

					if (rowSelected >= 0)
					{
						LANGameInfo * theGame = gameInRow(rowSelected);
						if (theGame)
						{
							TheLAN->RequestGameJoin(theGame);
						}
					}
					else
					{
						GadgetListBoxAddEntryText(listboxChatWindow, TheGameText->fetch("LAN:ErrorNoGameSelected") , chatSystemColor, -1, 0);
					}

				}
				else if ( controlID == buttonChatID )
				{
					// read the user's input
					txtInput.set(GadgetTextEntryGetText( textEntryChat ));
					// Clear the text entry line
					GadgetTextEntrySetText(textEntryChat, UnicodeString::TheEmptyString);
					// Clean up the text (remove leading/trailing chars, etc)
					txtInput.trim();
					// Echo the user's input to the chat window
					if (!txtInput.isEmpty()) {
						TheLAN->RequestPlayerChat(txtInput);
					}
				}
				else if (onlineButton(controlID))
				{
				}
				else if (controlID == buttonDirectConnectID)
				{
					TheLAN->RequestLobbyLeave( false );
					TheShell->push("Menus/NetworkDirectConnect.wnd");
				}

				break;
			}

		case GEM_UPDATE_TEXT:
			{
				if (LANbuttonPushed)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();

				if ( controlID == textEntryPlayerNameID )
				{
					// grab the user's name
					txtInput.set(GadgetTextEntryGetText( textEntryPlayerName ));

					// Clean up the text (remove leading/trailing chars, etc)
					const WideChar *c = txtInput.str();
					while (c && (iswspace(*c)))
						c++;

					if (c)
						txtInput = UnicodeString(c);
					else
						txtInput = UnicodeString::TheEmptyString;

					txtInput.truncateTo(g_lanPlayerNameLength);

					if (!txtInput.isEmpty() && txtInput.getCharAt(txtInput.getLength()-1) == L',')
						txtInput.removeLastChar(); // we use , for strtok's so we can't allow them in names.  :(

					if (!txtInput.isEmpty() && txtInput.getCharAt(txtInput.getLength()-1) == L':')
						txtInput.removeLastChar(); // we use : for strtok's so we can't allow them in names.  :(

					if (!txtInput.isEmpty() && txtInput.getCharAt(txtInput.getLength()-1) == L';')
						txtInput.removeLastChar(); // we use ; for strtok's so we can't allow them in names.  :(

					// send it over the network
					if (!txtInput.isEmpty())
						TheLAN->RequestSetName(txtInput);
					else
						{
							TheLAN->RequestSetName(defaultName);
						}

					// Put the whitespace-free version in the box
					GadgetTextEntrySetText( textEntryPlayerName, txtInput );

				}
				break;
			}
		case GEM_EDIT_DONE:
			{
				if (LANbuttonPushed)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();

				// Take the user's input and echo it into the chat window as well as
				// send it to the other clients on the lan
				if ( controlID == textEntryChatID )
				{

					// read the user's input
					txtInput.set(GadgetTextEntryGetText( textEntryChat ));
					// Clear the text entry line
					GadgetTextEntrySetText(textEntryChat, UnicodeString::TheEmptyString);
					// Clean up the text (remove leading/trailing chars, etc)
					while (!txtInput.isEmpty() && iswspace(txtInput.getCharAt(0)))
						txtInput = UnicodeString(txtInput.str()+1);

					// Echo the user's input to the chat window
					if (!txtInput.isEmpty())
					{
						TheLAN->RequestPlayerChat(txtInput);
					}

				}
				/*
				else if ( controlID == textEntryPlayerNameID )
				{
					// grab the user's name
					txtInput.set(GadgetTextEntryGetText( textEntryPlayerName ));

					// Clean up the text (remove leading/trailing chars, etc)
					txtInput.trim();

					// send it over the network
					if (!txtInput.isEmpty())
						TheLAN->RequestSetName(txtInput);

					// Put the whitespace-free version in the box
					GadgetTextEntrySetText( textEntryPlayerName, txtInput );

				}
				*/
				break;
			}
		default:
			return MSG_IGNORED;

	}

	return MSG_HANDLED;
}
