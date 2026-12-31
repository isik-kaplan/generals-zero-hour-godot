// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: quick match in the online lobby. One against one; the search itself is in Godot/zhe_quick.h, this is only its screen.
// It uses the layout of the original menu of this name, without the parts that belonged to the old online service.
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/HostApp.h"
#include "Common/NameKeyGenerator.h"
#include "Common/PlayerTemplate.h"
#include "Common/QuotedPrintable.h"
#include "Common/MultiplayerSettings.h"
#include "Common/UserPreferences.h"
#include "GameClient/ChallengeGenerals.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Shell.h"
#include "GameClient/WindowLayout.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/LANGameInfo.h"
#include "GameNetwork/NetworkInterface.h"

extern Bool LANbuttonPushed;
extern Bool LANisShuttingDown;

namespace
{
GameWindow *buttonBack, *buttonStart, *buttonStop, *listMaps, *listText, *comboArmy, *textProgress;
Bool isShuttingDown, justEntered, leaving;
Int gadgetDelay;
HostApp::QuickState shown;
UnicodeString shownText;
std::vector<AsciiString> maps; // one for each row

const char armyKey[] = "QuickMatchArmy", withoutKey[] = "QuickMatchWithout"; // in Network.ini

GameWindow *part(const char *name)
{
	AsciiString key;
	key.format("WOLQuickMatchMenu.wnd:%s", name);
	return TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(key));
}

AsciiString withoutMap(const AsciiString &file) // the setting for a map that the player does not want
{
	const std::string path = file.str();
	AsciiString key(withoutKey);
	key.concat(AsciiStringToQuotedPrintable(path.substr(path.find_last_of("\\/") + 1).c_str()));
	return key;
}

void say(UnicodeString text, Color color) { GadgetListBoxAddEntryText(listText, text, color, -1, 0); }

void fillArmies(Int chosen)
{
	const Color color = TheMultiplayerSettings->getColor(PLAYERTEMPLATE_RANDOM)->getColor();
	GadgetComboBoxReset(comboArmy);
	Int row = GadgetComboBoxAddEntry(comboArmy, TheGameText->fetch("GUI:Random"), color), select = row;
	GadgetComboBoxSetItemData(comboArmy, row, (void *)(intptr_t)PLAYERTEMPLATE_RANDOM);
	std::vector<AsciiString> seen;
	for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
	{
		// The same ones as in the other lobbies, see PopulatePlayerTemplateComboBox.
		const PlayerTemplate *army = ThePlayerTemplateStore->getNthPlayerTemplate(i);
		if (!army || army->getStartingBuilding().isEmpty() || army->getName().compareNoCase("FactionBossGeneral") == 0)
			continue;
		const GeneralPersona *general = TheChallengeGenerals ? TheChallengeGenerals->getGeneralByTemplateName(army->getName()) : nullptr;
		if (general && !general->isStartingEnabled())
			continue;
		AsciiString side;
		side.format("SIDE:%s", army->getSide().str());
		if (std::find(seen.begin(), seen.end(), side) != seen.end())
			continue;
		seen.push_back(side);
		row = GadgetComboBoxAddEntry(comboArmy, TheGameText->fetch(side), color);
		GadgetComboBoxSetItemData(comboArmy, row, (void *)(intptr_t)i);
		if (i == chosen)
			select = row;
	}
	GadgetComboBoxSetSelectedPos(comboArmy, select);
}

void setMap(Int row, Bool allowed)
{
	const Image *image = TheMappedImageCollection->findImageByName(allowed ? "CustomMatch_selected" : "CustomMatch_deselected");
	const Int size = image ? std::min(image->getImageWidth(), GadgetListBoxGetColumnWidth(listMaps, 0)) : 10;
	const MapMetaData *map = TheMapCache->findMap(maps[row]);
	const Color color = allowed ? GameMakeColor(255, 255, 255, 255) : GameMakeColor(128, 128, 128, 255);
	const Int top = GadgetListBoxGetTopVisibleEntry(listMaps);
	GadgetListBoxAddEntryImage(listMaps, image, row, 0, size, size);
	GadgetListBoxAddEntryText(listMaps, map ? map->m_displayName : UnicodeString::TheEmptyString, color, row, 1);
	GadgetListBoxSetItemData(listMaps, (void *)(intptr_t)allowed, row, 0);
	GadgetListBoxSetTopVisibleEntry(listMaps, top);
}
Bool isAllowed(Int row) { return GadgetListBoxGetItemData(listMaps, row, 0) != nullptr; }

void fillMaps(LANPreferences &pref)
{
	std::vector<const MapMetaData *> all;
	for (const auto &entry : *TheMapCache)
		if (entry.second.m_isOfficial && entry.second.m_isMultiplayer && entry.second.m_numPlayers == 2)
			all.push_back(&entry.second);
	std::sort(all.begin(), all.end(), [](const MapMetaData *a, const MapMetaData *b) { return a->m_displayName.compareNoCase(b->m_displayName) < 0; });
	maps.clear();
	GadgetListBoxReset(listMaps);
	GadgetListBoxSetListLength(listMaps, std::max<Int>(100, (Int)all.size()));
	for (const MapMetaData *map : all)
	{
		const Int row = GadgetListBoxAddEntryText(listMaps, map->m_displayName, GameMakeColor(255, 255, 255, 255), -1, 1);
		if (row != (Int)maps.size())
			break;
		maps.push_back(map->m_fileName);
		setMap(row, pref.find(withoutMap(map->m_fileName)) == pref.end());
	}
	GadgetListBoxSetTopVisibleEntry(listMaps, 0);
}

Int army()
{
	Int row = -1;
	GadgetComboBoxGetSelectedPos(comboArmy, &row);
	return row < 0 ? PLAYERTEMPLATE_RANDOM : (Int)(intptr_t)GadgetComboBoxGetItemData(comboArmy, row);
}

void saveChoices()
{
	LANPreferences pref;
	AsciiString text;
	text.format("%d", army());
	pref[armyKey] = text;
	for (Int i = 0; i < (Int)maps.size(); ++i)
	{
		if (isAllowed(i))
			pref.erase(withoutMap(maps[i]));
		else
			pref[withoutMap(maps[i])] = "1";
	}
	pref.write();
}

void showProgress(const UnicodeString &text)
{
	if (textProgress && shownText.compare(text) != 0)
		GadgetStaticTextSetText(textProgress, shownText = text);
}

void showState(HostApp::QuickState state)
{
	shown = state;
	const Bool idle = state == HostApp::QUICK_OFF;
	buttonStart->winHide(!idle);
	buttonStop->winHide(idle);
	buttonStop->winEnable(state != HostApp::QUICK_FINAL && state != HostApp::QUICK_STARTED);
	buttonBack->winEnable(state != HostApp::QUICK_FINAL && state != HostApp::QUICK_STARTED);
	comboArmy->winEnable(idle);
	listMaps->winEnable(idle);
	if (idle)
		showProgress(UnicodeString(L"Choose your army and the maps"));
}

void start()
{
	std::vector<std::string> allowed;
	for (Int i = 0; i < (Int)maps.size(); ++i)
		if (isAllowed(i))
			allowed.push_back(maps[i].str());
	if (allowed.empty())
	{
		say(UnicodeString(L"Allow at least one map"), GameMakeColor(255, 80, 80, 255));
		return;
	}
	saveChoices();
	if (TheHostApp.quickSearch(army(), allowed))
		showState(HostApp::QUICK_SEARCHING);
}

// Before every picture.
void follow()
{
	if (shown == HostApp::QUICK_OFF || shown == HostApp::QUICK_STARTED) // the latter: the match is over, its result is in front
		return;
	const HostApp::QuickState before = shown;
	const HostApp::Quick now = TheHostApp.quickStep();
	if (now.state != before)
		showState(now.state);
	if (now.oldServer)
		say(UnicodeString(L"The server does not know quick matches yet"), GameMakeColor(255, 80, 80, 255));
	UnicodeString text, opponent;
	for (const char16_t c : now.opponent)
		opponent.concat((WideChar)c);
	if (now.state >= HostApp::QUICK_COUNTING && before == HostApp::QUICK_SEARCHING)
	{
		text.format(L"Opponent found: %ls", opponent.str());
		say(text, GameMakeColor(255, 194, 15, 255));
	}
	if (now.state == HostApp::QUICK_SEARCHING && before >= HostApp::QUICK_COUNTING)
		say(UnicodeString(L"The opponent is gone. Looking for another one."), GameMakeColor(255, 255, 255, 255));
	switch (now.state)
	{
		case HostApp::QUICK_SEARCHING:
			if (now.connected)
				text.format(L"Searching for %d:%02d - %d %ls looking", now.seconds / 60, now.seconds % 60, now.looking, now.looking == 1 ? L"player is" : L"players are");
			else
				text = L"No connection to the server. Trying again...";
			break;
		case HostApp::QUICK_COUNTING:
			text.format(L"%ls - %ls. The match starts in %d", opponent.str(), now.rated ? L"rated" : L"not rated, as not both of you are signed in", now.left);
			break;
		case HostApp::QUICK_FINAL:
			text.format(L"%ls - %ls. The match starts now", opponent.str(), now.rated ? L"rated" : L"not rated, as not both of you are signed in");
			break;
		case HostApp::QUICK_STARTED:
			if (!TheNetwork) // it could not be loaded
				showState(HostApp::QUICK_OFF);
			return;
		default:
			return;
	}
	showProgress(text);
}

void shutdownComplete(WindowLayout *layout)
{
	isShuttingDown = FALSE;
	layout->hide(TRUE);
	TheShell->shutdownComplete(layout);
}
} // namespace

void LanQuickMatchMenuInit(WindowLayout *layout, void *)
{
	isShuttingDown = leaving = FALSE;
	shown = HostApp::QUICK_OFF;
	shownText.clear();
	buttonBack = buttonStart = buttonStop = listMaps = listText = comboArmy = textProgress = nullptr;
	// After the match, as from the screen of a hosted one: the lobby puts everything in order.
	if (!TheLAN || !TheHostApp.quickSearch || (TheLAN->GetMyGame() && TheLAN->GetMyGame()->isGameInProgress()))
	{
		TheShell->popImmediate();
		return;
	}
	buttonBack = part("ButtonBack");
	buttonStart = part("ButtonStart");
	buttonStop = part("ButtonStop");
	listMaps = part("ListBoxMapSelect");
	listText = part("ListboxQuickMatch");
	comboArmy = part("ComboBoxSide");
	textProgress = part("StaticTextMatchingProgress");
	if (!buttonBack || !buttonStart || !buttonStop || !listMaps || !listText || !comboArmy)
	{
		TheShell->popImmediate(); // the layout of a mod
		return;
	}

	for (const char *name : { "ButtonOptions", "ButtonBuddies", "ButtonWiden", "ParentStats", "StaticTextLadder", "StaticTextMaxDisconnects", "StaticTextMaxPing", "StaticTextNumPlayers", "StaticTextColor",
		"ComboBoxLadder", "ComboBoxMaxDisconnects", "ComboBoxMaxPing", "ComboBoxNumPlayers", "ComboBoxColor" })
		if (GameWindow *w = part(name)) w->winHide(TRUE);
	for (const char *name : { "ParentOptions", "StaticTextSide", "ComboBoxSide", "StaticTextAllowableMaps", "ListBoxMapSelect" })
		if (GameWindow *w = part(name)) w->winHide(FALSE);
	// The army takes the free place at the top left.
	const auto place = [](const char *name, const char *where) {
		GameWindow *w = part(name), *at = part(where);
		if (!w || !at || w->winGetParent() != at->winGetParent()) return;
		ICoord2D p;
		at->winGetPosition(&p.x, &p.y);
		w->winSetPosition(p.x, p.y);
	};
	place("StaticTextSide", "StaticTextNumPlayers");
	place("ComboBoxSide", "ComboBoxNumPlayers");
	GadgetButtonSetText(buttonStop, TheGameText->fetch("GUI:Cancel"));

	// A join that the lobby still waited for must not open a room over this screen; and the lobby said that this player left it.
	const UnicodeString name = TheLAN->GetMyName();
	TheLAN->reset();
	TheLAN->init();
	TheLAN->RequestSetName(name);
	LANbuttonPushed = false;
	LANisShuttingDown = false;

	LANPreferences pref;
	const auto saved = pref.find(armyKey);
	fillArmies(saved == pref.end() ? PLAYERTEMPLATE_RANDOM : atoi(saved->second.str()));
	fillMaps(pref);
	GadgetListBoxReset(listText);
	const Color white = GameMakeColor(255, 255, 255, 255);
	say(UnicodeString(L"One against one, 10000 money, on one of the maps that both players allow."), white);
	const Bool signedIn = TheHostApp.account && TheHostApp.account().state == HostApp::SIGNED_IN;
	say(UnicodeString(signedIn ? L"The match counts for your rating if your opponent is signed in too." : L"You are not signed in, so the match is not rated."), white);
	showState(HostApp::QUICK_OFF);

	layout->hide(FALSE);
	layout->bringForward();
	TheWindowManager->winSetFocus(part("WOLQuickMatchMenuParent"));
	justEntered = TRUE;
	gadgetDelay = 2;
	if (GameWindow *w = part("SubParent")) w->winHide(TRUE); // the fade shows it
}

void LanQuickMatchMenuShutdown(WindowLayout *layout, void *userData)
{
	if (listMaps && !leaving)
		TheHostApp.quickCancel();
	isShuttingDown = TRUE;
	if (*(Bool *)userData || !listMaps)
	{
		shutdownComplete(layout);
		return;
	}
	TheShell->reverseAnimatewindow();
	TheTransitionHandler->reverse("WOLQuickMatchMenuFade");
}

void LanQuickMatchMenuUpdate(WindowLayout *layout, void *)
{
	if (!listMaps)
		return;
	if (justEntered && --gadgetDelay == 0)
	{
		TheTransitionHandler->setGroup("WOLQuickMatchMenuFade");
		justEntered = FALSE;
	}
	if (isShuttingDown)
	{
		if (TheShell->isAnimFinished() && TheTransitionHandler->isFinished())
			shutdownComplete(layout);
		return;
	}
	if (TheLAN && !TheNetwork)
	{
		TheLAN->update();
		follow();
	}
}

WindowMsgHandledType LanQuickMatchMenuInput(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	if (msg != GWM_CHAR || (UnsignedByte)mData1 != KEY_ESC)
		return MSG_IGNORED;
	if (BitIsSet((UnsignedByte)mData2, KEY_STATE_UP) && buttonBack)
		TheWindowManager->winSendSystemMsg(window, GBM_SELECTED, (WindowMsgData)buttonBack, buttonBack->winGetWindowId());
	return MSG_HANDLED;
}

WindowMsgHandledType LanQuickMatchMenuSystem(GameWindow *, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	switch (msg)
	{
		case GWM_CREATE:
		case GWM_DESTROY:
			return MSG_HANDLED;
		case GWM_INPUT_FOCUS:
			if (mData1 == TRUE)
				*(Bool *)mData2 = TRUE;
			return MSG_HANDLED;
		case GLM_SELECTED:
		{
			const Int row = (Int)mData2;
			if (listMaps && (GameWindow *)mData1 == listMaps && row >= 0)
			{
				if (row < (Int)maps.size() && shown == HostApp::QUICK_OFF)
					setMap(row, !isAllowed(row));
				GadgetListBoxSetSelected(listMaps, -1);
			}
			return MSG_HANDLED;
		}
		case GBM_SELECTED:
		{
			GameWindow *control = (GameWindow *)mData1;
			if (!listMaps || isShuttingDown || leaving)
				return MSG_HANDLED;
			if (control == buttonStart && shown == HostApp::QUICK_OFF)
				start();
			else if (control == buttonStop && TheHostApp.quickCancel())
				showState(HostApp::QUICK_OFF);
			else if (control == buttonBack && TheHostApp.quickCancel())
			{
				leaving = TRUE;
				saveChoices();
				TheShell->pop();
			}
			return MSG_HANDLED;
		}
		default:
			return MSG_IGNORED;
	}
}
