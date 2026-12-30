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

// Choosing a map: for a battle against the computer, in a room (network and online) and for a custom mission. After EA's three menus for it.
#include "PreRTS.h"

#include "menus/menus.h"
#include "Common/MessageStream.h"
#include "Common/OptionPreferences.h"
#include "Common/RandomValue.h"
#include "GameClient/AnimateWindowManager.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetRadioButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Mouse.h"
#include "GameClient/Shell.h"
#include "GameClient/WindowLayout.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptEngine.h"
#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/LANAPICallbacks.h"

void positionStartSpots(AsciiString mapName, GameWindow *buttonMapStartPositions[], GameWindow *mapWindow);
void skirmishPositionStartSpots();
void skirmishUpdateSlotList();
extern WindowLayout *skirmishMapSelectLayout;

static AsciiString chosenMap(GameWindow *list, Int row)
{
	AsciiString map;
	if (const char *file = (const char *)GadgetListBoxGetItemData(list, row)) map = file;
	else map.translate(GadgetListBoxGetText(list, row, 0));
	return map;
}

// A double click in the list presses OK.
static void doubleClicked(GameWindow *menu, GameWindow *control, Int row, Int list, Int ok)
{
	if (control->winGetWindowId() != list || row < 0) return;
	GadgetListBoxSetSelected(control, row);
	TheWindowManager->winSendSystemMsg(menu, GBM_SELECTED, (WindowMsgData)TheWindowManager->winGetWindowFromId(menu, ok), ok);
}

// ---- over the settings of a battle or a room

static Bool s_room;                                   // of a room, not of a battle against the computer
static GameWindow *s_parent, *s_list, *s_preview, *s_starts[MAX_SLOTS];

static Int key(const char *name, const char *online = nullptr) // of a window of this menu
{
	if (s_room) return LanMapKey(name, online);
	AsciiString full;
	full.format("SkirmishMapSelectMenu.wnd:%s", name);
	return menus::id(full.str());
}
static GameWindow *part(const char *name) { return TheWindowManager->winGetWindowFromId(s_parent, key(name)); }
static GameInfo *battle() { return s_room ? (GameInfo *)TheLAN->GetMyGame() : TheSkirmishGameInfo; }

static void forget()
{
	if (s_preview) s_preview->winSetUserData(nullptr);
	s_parent = s_list = s_preview = nullptr;
	for (GameWindow *&start : s_starts) start = nullptr;
}

// The settings below this menu, while it is open
static void showBelow(Bool shown)
{
	static const char *parts[] = { "MapWindow", "StaticTextTeam", "StaticTextFaction", "StaticTextColor", "TextEntryMapDisplay", "ButtonSelectMap",
		"ButtonStart", "StaticTextMapPreview", nullptr };
	static const char *perPlayer[] = { "ComboBoxTeam", "ComboBoxColor", "ComboBoxPlayerTemplate", nullptr };
	const auto enable = [shown](GameWindow *button) { if (button) button->winEnable(shown); };
	if (s_room)
	{
		ShowUnderlyingGUIElements(shown, LanRoomLayout() + strlen("Menus/"), LanIsOnline() ? "GameSpyGameOptionsMenuParent" : "LanGameOptionsMenuParent", parts, perPlayer);
		enable(TheWindowManager->winGetWindowFromId(nullptr, LanRoomKey("ButtonBack")));
		return;
	}
	ShowUnderlyingGUIElements(shown, "SkirmishGameOptionsMenu.wnd", "SkirmishGameOptionsMenuParent", parts, perPlayer);
	enable(menus::window(nullptr, "SkirmishGameOptionsMenu.wnd:ButtonReset"));
	enable(menus::window(nullptr, "SkirmishGameOptionsMenu.wnd:ButtonBack"));
}

static void fillList(Bool official)
{
	TheMapCache->updateCache();
	const AsciiString now = battle()->getMap();
	if (s_room || official) populateMapListbox(s_list, official, TRUE, now);
	else
	{
		populateMapListbox(s_list, FALSE, FALSE, now); // against the computer also the player's maps for one
		populateMapListboxNoReset(s_list, FALSE, TRUE, now);
	}
}

// Which computers have been beaten on this map
static void medalTooltip(GameWindow *window, WinInstanceData *, UnsignedInt mouse)
{
	static const char *const texts[] = { "TOOLTIP:MapNoSuccess", "TOOLTIP:MapEasySuccess", "TOOLTIP:MapMediumSuccess", "TOOLTIP:MapHardSuccess", "TOOLTIP:MapMaxBrutalSuccess" };
	Int row, col;
	GadgetListBoxGetEntryBasedOnXY(window, LOLONGTOSHORT(mouse), HILONGTOSHORT(mouse), row, col);
	UnicodeString text;
	if (row != -1 && col != -1)
	{
		const Int medal = (Int)(intptr_t)GadgetListBoxGetItemData(window, row, 1);
		if (medal >= 0 && medal < ARRAY_SIZE(texts)) text = TheGameText->fetch(texts[medal]);
	}
	TheMouse->setCursorTooltip(text);
}

static void open(Bool room)
{
	s_room = room;
	s_parent = TheWindowManager->winGetWindowFromId(nullptr, room ? key("LanMapSelectMenuParent", "WOLMapSelectMenuParent") : key("SkrimishMapSelectMenuParent"));
	TheWindowManager->winSetFocus(s_parent);
	const MapMetaData *now = TheMapCache->findMap(battle()->getMap());
	const Bool official = now ? now->m_isOfficial : LANPreferences().usesSystemMapDir();
	s_preview = part("WinMapPreview");
	GadgetRadioSetSelection(part(official ? "RadioButtonSystemMaps" : "RadioButtonUserMaps"), FALSE);
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		AsciiString name;
		name.format("ButtonMapStartPosition%d", i);
		s_starts[i] = TheWindowManager->winGetWindowFromId(s_preview, key(name.str()));
		s_starts[i]->winHide(TRUE);
		s_starts[i]->winEnable(FALSE);
	}
	showBelow(FALSE);
	s_list = part("ListboxMap");
	if (!s_list) return;
	fillList(official);
	if (!room) s_list->winSetTooltipFunc(medalTooltip);
}

static void close()
{
	WindowLayout *&layout = s_room ? mapSelectLayout : skirmishMapSelectLayout;
	if (layout)
	{
		layout->destroyWindows();
		deleteInstance(layout);
		layout = nullptr;
	}
	forget();
	showBelow(TRUE);
}

static void take(AsciiString map)
{
	GameInfo *game = battle();
	const MapMetaData *data = TheMapCache->findMap(map);
	game->setMap(map);
	if (s_room)
	{
		if (data)
		{
			game->getSlot(0)->setMapAvailability(true);
			game->setMapCRC(data->m_CRC);
			game->setMapSize(data->m_filesize);
			game->resetStartSpots();
			game->adjustSlotsForMap();
		}
		close();
		PostToLanGameOptions(SEND_GAME_OPTS);
		return;
	}
	game->setMapCRC(data ? data->m_CRC : 0);
	game->setMapSize(data ? data->m_filesize : 0);
	for (Int i = 0; i < MAX_SLOTS; ++i) game->getSlot(i)->setStartPos(-1);
	GameWindow *name = menus::window(nullptr, "SkirmishGameOptionsMenu.wnd:TextEntryMapDisplay");
	if (name && data) GadgetStaticTextSetText(name, data->m_displayName);
	close();
	skirmishPositionStartSpots();
	skirmishUpdateSlotList();
}

static void pressed(Int button)
{
	const Bool official = button == key("RadioButtonSystemMaps");
	if (official || button == key("RadioButtonUserMaps"))
	{
		fillList(official);
		if (!s_room) return;
		LANPreferences pref;
		pref["UseSystemMapDir"] = official ? "yes" : "no";
		pref.write();
	}
	else if (button == key("ButtonBack"))
	{
		close();
		if (s_room) PostToLanGameOptions(MAP_BACK);
		else skirmishPositionStartSpots();
	}
	else if (button == key("ButtonOK"))
	{
		Int row = -1;
		if (s_list) GadgetListBoxGetSelected(s_list, &row);
		if (row != -1) take(chosenMap(s_list, row));
	}
}

static WindowMsgHandledType system(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	GameWindow *control = (GameWindow *)mData1;
	switch (msg)
	{
		case GWM_CREATE: break;
		case GWM_DESTROY: forget(); break;
		case GWM_INPUT_FOCUS: if (mData1 == TRUE) *(Bool *)mData2 = TRUE; break;
		case GLM_DOUBLE_CLICKED: doubleClicked(window, control, (Int)mData2, key("ListboxMap"), key("ButtonOK")); break;
		case GBM_SELECTED: pressed(control->winGetWindowId()); break;
		case GLM_SELECTED:
			if (control->winGetWindowId() == key("ListboxMap"))
			{
				AsciiString map;
				if ((Int)mData2 >= 0) map = chosenMap(control, (Int)mData2);
				map.toLower();
				positionStartSpots(map, s_starts, s_preview);
			}
			break;
		default: return MSG_IGNORED;
	}
	return MSG_HANDLED;
}

static void shutdown(WindowLayout *layout)
{
	layout->hide(TRUE);
	forget();
	TheShell->shutdownComplete(layout);
}

void SkirmishMapSelectMenuInit(WindowLayout *, void *) { open(FALSE); }
void SkirmishMapSelectMenuUpdate(WindowLayout *, void *) {}
void SkirmishMapSelectMenuShutdown(WindowLayout *layout, void *) { shutdown(layout); }
WindowMsgHandledType SkirmishMapSelectMenuInput(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	return menus::escape(window, msg, mData1, mData2, "SkirmishMapSelectMenu.wnd:ButtonBack");
}
WindowMsgHandledType SkirmishMapSelectMenuSystem(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	return system(window, msg, mData1, mData2);
}

void LanMapSelectMenuInit(WindowLayout *, void *) { open(TRUE); }
void LanMapSelectMenuUpdate(WindowLayout *, void *) {}
void LanMapSelectMenuShutdown(WindowLayout *layout, void *) { shutdown(layout); }
WindowMsgHandledType LanMapSelectMenuInput(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	AsciiString back;
	back.format("%s:ButtonBack", LanMapLayout() + strlen("Menus/"));
	return menus::escape(window, msg, mData1, mData2, back.str());
}
WindowMsgHandledType LanMapSelectMenuSystem(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	return system(window, msg, mData1, mData2);
}

// ---- the custom missions, a screen of its own. Only the player's maps at first, as in the Steam version.

#define W(name) "MapSelectMenu.wnd:" name
static GameWindow *s_missions;
static Bool s_solo, s_leaving, s_starting, s_pressed;
static GameDifficulty s_difficulty = DIFFICULTY_NORMAL;
static const struct { const char *window; GameDifficulty difficulty; } s_difficulties[] =
{
	{ W("RadioButtonEasyAI"), DIFFICULTY_EASY },
	{ W("RadioButtonMediumAI"), DIFFICULTY_NORMAL },
	{ W("RadioButtonHardAI"), DIFFICULTY_HARD },
};

static void left(WindowLayout *layout)
{
	s_leaving = FALSE;
	layout->hide(TRUE);
	TheShell->shutdownComplete(layout);
}

void MapSelectMenuInit(WindowLayout *layout, void *)
{
	s_solo = TRUE;
	s_pressed = s_leaving = s_starting = FALSE;
	TheShell->showShellMap(TRUE);
	layout->hide(FALSE);
	s_missions = menus::window(nullptr, W("ListboxMap"));
	if (s_missions)
	{
		TheMapCache->updateCache();
		populateMapListbox(s_missions, FALSE, FALSE);
	}
	GameWindow *parent = menus::window(nullptr, W("MapSelectMenuParent"));
	TheWindowManager->winSetFocus(parent);
	TheShell->registerWithAnimateManager(menus::window(nullptr, W("ButtonBack")), WIN_ANIMATION_SLIDE_RIGHT, TRUE, 0);
	TheShell->registerWithAnimateManager(menus::window(nullptr, W("ButtonOK")), WIN_ANIMATION_SLIDE_LEFT, TRUE, 0);
	for (const auto &d : s_difficulties)
		if (d.difficulty == TheScriptEngine->getGlobalDifficulty())
		{
			GadgetRadioSetSelection(menus::window(parent, d.window), FALSE);
			s_difficulty = d.difficulty;
		}
	GadgetRadioSetSelection(menus::window(parent, W("RadioButtonUserMaps")), FALSE);
}

void MapSelectMenuShutdown(WindowLayout *layout, void *userData)
{
	if (!s_starting) s_leaving = TRUE;
	if (*(Bool *)userData) left(layout); // at once, without the animation
	else if (!s_starting) TheShell->reverseAnimatewindow();
}

void MapSelectMenuUpdate(WindowLayout *layout, void *)
{
	if (s_starting && TheShell->isAnimFinished())
	{
		s_starting = FALSE;
		if (TheGameLogic->isInGame()) TheGameLogic->clearGameData();
		// the difficulty goes with the message: set here it would be missing in replays
		GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_NEW_GAME);
		msg->appendIntegerArgument(GAME_SINGLE_PLAYER);
		msg->appendIntegerArgument(s_difficulty);
		msg->appendIntegerArgument(0);
		InitRandom(0);
		s_leaving = TRUE;
	}
	if (s_leaving && TheShell->isAnimFinished()) left(layout);
}

WindowMsgHandledType MapSelectMenuInput(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	return s_pressed ? MSG_IGNORED : menus::escape(window, msg, mData1, mData2, W("ButtonBack"));
}

static void missionPressed(Int button)
{
	const auto is = [button](const char *name) { return button == menus::id(name); };
	const Bool official = is(W("RadioButtonSystemMaps"));
	if (is(W("ButtonSinglePlayer")) || is(W("ButtonMultiplayer")))
	{
		s_solo = is(W("ButtonSinglePlayer"));
		populateMapListbox(s_missions, OptionPreferences().usesSystemMapDir(), !s_solo);
	}
	else if (official || is(W("RadioButtonUserMaps")))
	{
		TheMapCache->updateCache();
		populateMapListbox(s_missions, official, !s_solo);
		OptionPreferences pref;
		pref["UseSystemMapDir"] = official ? "yes" : "no";
		pref.write();
	}
	else if (is(W("ButtonBack")))
	{
		TheShell->pop();
		s_pressed = TRUE;
	}
	else if (is(W("ButtonOK")))
	{
		Int row;
		GadgetListBoxGetSelected(s_missions, &row);
		if (row == -1) return;
		s_pressed = TRUE;
		TheCampaignManager->setCampaign("");
		if (const char *map = (const char *)GadgetListBoxGetItemData(s_missions, row))
		{
			s_starting = TRUE;
			TheWritableGlobalData->m_pendingFile = map;
			TheShell->reverseAnimatewindow();
		}
	}
	else for (const auto &d : s_difficulties)
		if (is(d.window)) s_difficulty = d.difficulty;
}

WindowMsgHandledType MapSelectMenuSystem(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	GameWindow *control = (GameWindow *)mData1;
	switch (msg)
	{
		case GWM_CREATE:
		case GWM_DESTROY: break;
		case GWM_INPUT_FOCUS: if (mData1 == TRUE) *(Bool *)mData2 = TRUE; break;
		case GBM_SELECTED: if (!s_pressed) missionPressed(control->winGetWindowId()); break;
		case GLM_DOUBLE_CLICKED: if (!s_pressed) doubleClicked(window, control, (Int)mData2, menus::id(W("ListboxMap")), menus::id(W("ButtonOK"))); break;
		default: return MSG_IGNORED;
	}
	return MSG_HANDLED;
}
