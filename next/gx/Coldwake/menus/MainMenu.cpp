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

// The main menu: its panels, the choice of a side and of the difficulty. After EA's MainMenu.cpp by Colin Day, October 2001.
#include "PreRTS.h"

#include "menus/menus.h"
#include "Common/HostApp.h"
#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/OptionPreferences.h"
#include "Common/RandomValue.h"
#include "Common/version.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/ChallengeGenerals.h"
#include "GameClient/Display.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameClient/HeaderTemplate.h"
#include "GameClient/InGameUI.h"
#include "GameClient/MapUtil.h"
#include "GameClient/MessageBox.h"
#include "GameClient/Mouse.h"
#include "GameClient/Shell.h"
#include "GameClient/ShellHooks.h"
#include "GameClient/WindowLayout.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptEngine.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GeneralsX/AI/AIStrategyRegistry.h"

using GeneralsX::AI::AIStrategyType;

#define W(name) "MainMenu.wnd:" name

enum Panel { PANEL_SINGLE, PANEL_MULTIPLAYER, PANEL_MAIN, PANEL_LOAD, PANEL_DIFFICULTY, PANEL_COUNT };

// The buttons with a side's sign beside them. Without a campaign there is only the sign.
struct Side
{
	const char *button;
	const char *sign;     // in the names of the transitions and windows
	const char *campaign;
};
static const Side s_sides[] =
{
	{ W("ButtonChallenge"), "Training", nullptr },
	{ W("ButtonSkirmish"), "Skirmish", nullptr },
	{ W("ButtonUSA"), "US", "USA" },
	{ W("ButtonGLA"), "GLA", "GLA" },
	{ W("ButtonChina"), "China", "China" },
};
static const Side &CHALLENGE = s_sides[0], &SKIRMISH = s_sides[1];

// Buttons that only change to another panel or menu.
struct Way
{
	const char *button;
	Panel panel;
	const char *gone;  // this transition is taken away
	const char *back;  // this one runs backwards
	const char *next;  // and this one begins
	const char *menu;  // or this menu opens
};
static const Way s_ways[] =
{
	{ W("ButtonSinglePlayer"), PANEL_SINGLE, "MainMenuDefaultMenu", "MainMenuDefaultMenuBack", "MainMenuSinglePlayerMenu" },
	{ W("ButtonMultiplayer"), PANEL_MULTIPLAYER, "MainMenuDefaultMenu", "MainMenuDefaultMenuBack", "MainMenuMultiPlayerMenu" },
	{ W("ButtonLoadReplay"), PANEL_LOAD, "MainMenuDefaultMenu", "MainMenuDefaultMenuBack", "MainMenuLoadReplayMenu" },
	{ W("ButtonSingleBack"), PANEL_MAIN, "MainMenuSinglePlayerMenu", "MainMenuSinglePlayerMenuBack", "MainMenuDefaultMenu" },
	{ W("ButtonMultiBack"), PANEL_MAIN, "MainMenuMultiPlayerMenu", "MainMenuMultiPlayerMenuReverse", "MainMenuDefaultMenu" },
	{ W("ButtonLoadReplayBack"), PANEL_MAIN, "MainMenuLoadReplayMenu", "MainMenuLoadReplayMenuBack", "MainMenuDefaultMenu" },
	{ W("ButtonCredits"), PANEL_MAIN, nullptr, "MainMenuDefaultMenu", nullptr, "Menus/CreditsMenu.wnd" },
	{ W("ButtonLoadGame"), PANEL_LOAD, nullptr, "MainMenuLoadReplayMenuBackTransition", nullptr, "Menus/SaveLoad.wnd" },
	{ W("ButtonReplay"), PANEL_LOAD, nullptr, "MainMenuLoadReplayMenuBackTransition", nullptr, "Menus/ReplayMenu.wnd" },
};

// Buttons that tell the scripts of the menu's battle when the mouse comes, goes and presses.
struct Told { const char *button; Int pressed; };
static const Told s_told[] =
{
	{ W("ButtonOnline"), SHELL_SCRIPT_HOOK_MAIN_MENU_ONLINE_SELECTED },
	{ W("ButtonNetwork"), SHELL_SCRIPT_HOOK_MAIN_MENU_NETWORK_SELECTED },
	{ W("ButtonOptions"), SHELL_SCRIPT_HOOK_MAIN_MENU_OPTIONS_SELECTED },
	{ W("ButtonExit"), SHELL_SCRIPT_HOOK_MAIN_MENU_EXIT_SELECTED },
};

struct Difficulty { Int button; GameDifficulty level; AIStrategyType computer; GameWindow *added; };
static std::vector<Difficulty> s_difficulties; // the three of the file, then one for each kind of computer player that has a challenge
static Int s_addedHeight = 0;                  // by which each added button makes the panel higher
static Bool s_addedShown = FALSE;

static GameWindow *s_parent = nullptr, *s_credit = nullptr;
static GameWindow *s_panels[PANEL_COUNT];
static const Side *s_side = nullptr;       // whose difficulty is asked for, or whose sign waits
static Bool s_signWaits = FALSE;           // until the transition has ended
static Bool s_pushed = FALSE, s_chosen = FALSE, s_challenge = FALSE, s_starting = FALSE, s_leaving = FALSE, s_moving = FALSE;
static Bool s_firstTime = TRUE, s_asleep = TRUE; // asleep: only the battle is seen, until the mouse moves or a key is pressed
static Bool s_entered = FALSE;
static Int s_delay = 210;
Bool DontShowMainMenu = FALSE;

static AsciiString name(const char *a, const char *b, const char *c = "")
{
	AsciiString s;
	s.format("%s%s%s", a, b, c);
	return s;
}

static void quitGame()
{
	s_pushed = TRUE;
	SignalUIInteraction(SHELL_SCRIPT_HOOK_MAIN_MENU_EXIT_SELECTED);
	TheShell->pop();
	TheGameEngine->setQuitting(TRUE);
	if (TheGameLogic->isInGame()) TheGameLogic->exitGame();
}

void setupGameStart(AsciiString mapName, GameDifficulty diff)
{
	TheCampaignManager->setGameDifficulty(diff);
	if (s_challenge)
	{
		if (TheChallengeGenerals) TheChallengeGenerals->setCurrentDifficulty(diff);
		s_chosen = TRUE;
		TheShell->push("Menus/ChallengeMenu.wnd");
		TheTransitionHandler->reverse("MainMenuDifficultyMenuTraining");
		return;
	}
	s_starting = TRUE;
	TheWritableGlobalData->m_pendingFile = mapName;
	TheShell->reverseAnimatewindow();
	TheTransitionHandler->setGroup("FadeWholeScreen");
}

static void startWith(const Difficulty &d)
{
	if (TheChallengeGenerals) TheChallengeGenerals->setAIStrategyType(d.computer);
	s_moving = TRUE;
	OptionPreferences pref;
	pref.setCampaignDifficulty(d.level);
	pref.write();
	TheScriptEngine->setGlobalDifficulty(d.level);
	s_pushed = FALSE;
	TheTransitionHandler->reverse("MainMenuDifficultyMenuBack");
	setupGameStart(TheCampaignManager->getCurrentMap(), d.level);
}

static void startGame()
{
	s_starting = FALSE;
	if (TheGameLogic->isInGame()) TheGameLogic->clearGameData();
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_NEW_GAME);
	msg->appendIntegerArgument(GAME_SINGLE_PLAYER);
	msg->appendIntegerArgument(TheCampaignManager->getGameDifficulty());
	msg->appendIntegerArgument(TheCampaignManager->getRankPoints());
	InitRandom(0);
	s_leaving = TRUE;
}

// The added buttons are there for the challenge only; the panel is higher as long as they are.
static void showAddedButtons(Bool shown)
{
	GameWindow *hard = menus::window(s_parent, W("ButtonHard")), *back = menus::window(s_parent, W("ButtonDiffBack"));
	if (s_difficulties.size() <= 3 || !hard || !back || s_addedHeight <= 0) return;
	if (shown != s_addedShown)
	{
		const Int more = s_addedHeight * ((Int)s_difficulties.size() - 3) * (shown ? 1 : -1);
		GameWindow *panel = hard->winGetParent();
		menus::grow(panel ? panel->winGetParent() : nullptr, more);
		menus::grow(panel, more);
		Int x, y;
		back->winGetPosition(&x, &y);
		back->winSetPosition(x, y + more);
		s_addedShown = shown;
	}
	if (!shown) for (const Difficulty &d : s_difficulties) menus::show(d.added, FALSE);
}

static void removeAddedButtons()
{
	showAddedButtons(FALSE);
	for (const Difficulty &d : s_difficulties)
		if (d.added) TheWindowManager->winDestroy(d.added);
	s_difficulties.clear();
	s_addedShown = FALSE;
	s_addedHeight = 0;
}

static void addDifficulties()
{
	removeAddedButtons();
	s_difficulties =
	{
		{ menus::id(W("ButtonEasy")), DIFFICULTY_EASY, AIStrategyType::Retail, nullptr },
		{ menus::id(W("ButtonMedium")), DIFFICULTY_NORMAL, AIStrategyType::Retail, nullptr },
		{ menus::id(W("ButtonHard")), DIFFICULTY_HARD, AIStrategyType::Retail, nullptr },
	};
	GameWindow *medium = menus::window(s_parent, W("ButtonMedium")), *hard = menus::window(s_parent, W("ButtonHard")), *back = menus::window(s_parent, W("ButtonDiffBack"));
	if (!medium || !hard || !back || !hard->winGetParent()) return;
	Int x, y, mediumY, backY, width, height;
	medium->winGetPosition(&x, &mediumY);
	back->winGetPosition(&x, &backY);
	hard->winGetPosition(&x, &y);
	hard->winGetSize(&width, &height);
	s_addedHeight = y > mediumY ? y - mediumY : backY > y ? backY - y : height + 4;

	Int count = 0, added = 0;
	const GeneralsX::AI::AIStrategyDescriptor *const *kinds = GeneralsX::AI::getRegisteredAIStrategies(count);
	for (Int i = 0; i < count; ++i)
	{
		const GeneralsX::AI::AIStrategyDescriptor *kind = kinds[i];
		if (!kind || !kind->challengeEnabled || !kind->challengeLabel) continue;
		const AsciiString button = name(W("ButtonAI_"), kind->id ? kind->id : "custom");
		if (GameWindow *old = menus::window(s_parent, button.str())) TheWindowManager->winDestroy(old);
		GameWindow *made = menus::copyButton(hard, button.str(), "", x, y + s_addedHeight * (added + 1));
		if (!made) continue;
		GadgetButtonSetText(made, UnicodeString(kind->challengeLabel));
		made->winHide(TRUE);
		TheTransitionHandler->addWindowToGroup("MainMenuDifficultyMenuTraining", button, BUTTON_TRANSITION_FLASH, 4 + added);
		TheTransitionHandler->addWindowToGroup("MainMenuDifficultyMenuTrainingBack", button, TRANSITION_FLASH, 0);
		TheTransitionHandler->addWindowToGroup("MainMenuDifficultyMenuBack", button, TRANSITION_FLASH, 0);
		s_difficulties.push_back({ made->winGetWindowId(), DIFFICULTY_HARD, kind->type, made });
		++added;
	}
}

// The button for the page "Control bar", above the credits. The files of the game do not have it.
static void addBarButton()
{
	GameWindow *button = menus::window(s_parent, W("ButtonGeneralsX"));
	GameWindow *credits = menus::window(s_parent, W("ButtonCredits")), *leave = menus::window(s_parent, W("ButtonExit"));
	if (!button && !TheHostApp.ownBar.empty() && credits && leave && credits->winGetParent())
	{
		Int x, y, leaveX, leaveY, width, height;
		credits->winGetPosition(&x, &y);
		credits->winGetSize(&width, &height);
		leave->winGetPosition(&leaveX, &leaveY);
		const Int more = leaveY > y ? leaveY - y : height + 4;
		menus::grow(credits->winGetParent()->winGetParent(), more);
		menus::grow(credits->winGetParent(), more);
		credits->winSetPosition(x, y + more);
		leave->winSetPosition(leaveX, leaveY + more);
		button = menus::copyButton(credits, W("ButtonGeneralsX"), "GUI:GeneralsXOptions", x, y);
	}
	if (!button) return;
	GadgetButtonSetText(button, UnicodeString(L"CONTROL BAR"));
	TheTransitionHandler->addWindowToGroup("MainMenuDefaultMenu", W("ButtonGeneralsX"), BUTTON_TRANSITION_FLASH, 11);
	TheTransitionHandler->addWindowToGroup("MainMenuDefaultMenuLogoFade", W("ButtonGeneralsX"), BUTTON_TRANSITION_FLASH, 11);
	TheTransitionHandler->addWindowToGroup("MainMenuDefaultMenuBack", W("ButtonGeneralsX"), TRANSITION_FLASH, 0);
}

// The name of the project, in the window for the version or else at the lower edge.
static void showCredit()
{
	const UnicodeString text = TheVersion ? TheVersion->getUnicodeProjectWatermark() : UnicodeString(L"GeneralsX - Multiplatform C&C Generals");
	if (GameWindow *label = menus::window(nullptr, W("LabelVersion")))
	{
		GadgetStaticTextSetText(label, text);
		return;
	}
	if (s_credit || !s_parent || !TheDisplay) return;
	WinInstanceData data;
	TextData textData;
	data.init();
	memset(&textData, 0, sizeof(textData));
	data.m_style = GWS_STATIC_TEXT | GWS_MOUSE_TRACK;
	data.m_textLabelString = "GeneralsXCreditLabel";
	s_credit = TheWindowManager->gogoGadgetStaticText(s_parent, WIN_STATUS_ENABLED, 8, TheDisplay->getHeight() - 36, TheDisplay->getUILayoutWidth() - 16, 28,
		&data, &textData, nullptr, FALSE);
	if (!s_credit) return;
	const float scale = (float)TheDisplay->getHeight() / 600.0f;
	const int size = std::max(12, scale > 1.0f ? (int)(12 * scale * 0.70f) : 12);
	s_credit->winSetFont(TheWindowManager->winFindFont("Arial", size, FALSE));
	s_credit->winSetEnabledTextColors(GameMakeColor(255, 220, 60, 255), GameMakeColor(0, 0, 0, 0));
	GadgetStaticTextSetText(s_credit, text);
}

static void removeAdded()
{
	if (s_credit) TheWindowManager->winDestroy(s_credit);
	s_credit = nullptr;
	removeAddedButtons();
}

static void shutdownComplete(WindowLayout *layout)
{
	s_leaving = FALSE;
	removeAdded();
	layout->hide(TRUE);
	TheShell->shutdownComplete(layout);
}

void MainMenuInit(WindowLayout *layout, void *userData)
{
	TheWritableGlobalData->m_breakTheMovie = FALSE;
	TheShell->showShellMap(TRUE);
	TheMouse->setVisibility(TRUE);
	s_pushed = s_leaving = s_starting = FALSE;

	s_parent = menus::window(nullptr, W("MainMenuParent"));
	if (GameWindow *online = menus::window(s_parent, W("ButtonOnline"))) online->winEnable(TheHostApp.goOnline != nullptr);
	addBarButton();
	addDifficulties();

	static const char *const panels[PANEL_COUNT] = { W("MapBorder"), W("MapBorder1"), W("MapBorder2"), W("MapBorder3"), W("MapBorder4") };
	for (Int i = 0; i < PANEL_COUNT; ++i) menus::show(s_panels[i] = menus::window(s_parent, panels[i]), FALSE);
	menus::show(menus::window(s_parent, W("WinGrowMarker")), FALSE);
	for (const Side &side : s_sides)
		for (const char *size : { "", "Small", "Medium" })
			menus::show(menus::window(s_parent, name(W("WinFaction"), side.sign, size).str()), FALSE);
	for (const char *button : { W("ButtonUSARecentSave"), W("ButtonUSALoadGame"), W("ButtonGLARecentSave"), W("ButtonGLALoadGame"), W("ButtonChinaRecentSave"), W("ButtonChinaLoadGame") })
		menus::show(menus::window(s_parent, button), FALSE);

	showCredit();
	layout->hide(FALSE);
	if (TheMapCache) TheMapCache->updateCache();
	TheShell->loadScheme("MainMenu");

	GameWindow *ruler = menus::window(s_parent, W("MainMenuRuler"));
	menus::show(ruler, !s_firstTime);
	s_chosen = FALSE;
	if (s_firstTime)
	{
		TheMouse->setVisibility(FALSE);
		TheTransitionHandler->reverse("FadeWholeScreen");
		s_firstTime = FALSE;
	}
	else
	{
		s_entered = TRUE;
		s_delay = 2;
	}
	layout->bringForward();
	TheWindowManager->winSetFocus(s_parent);
}

void MainMenuShutdown(WindowLayout *layout, void *userData)
{
	if (!s_starting) s_leaving = TRUE;
	removeAdded();
	if (*(Bool *)userData) // at once, without the animation
		shutdownComplete(layout);
	else if (!s_starting)
		TheShell->reverseAnimatewindow();
}

// A new resolution of the options: it is kept, or the old one comes back.
extern DisplaySettings oldDispSettings, newDispSettings;
extern Bool dispChanged;

static void keepResolution()
{
	oldDispSettings = newDispSettings;
	dispChanged = FALSE;
}

static void takeBackResolution()
{
	if (!TheDisplay->setDisplayMode(oldDispSettings.xRes, oldDispSettings.yRes, oldDispSettings.bitDepth, oldDispSettings.windowed)) return;
	dispChanged = FALSE;
	newDispSettings = oldDispSettings;
	TheWritableGlobalData->m_xResolution = newDispSettings.xRes;
	TheWritableGlobalData->m_yResolution = newDispSettings.yRes;
	TheHeaderTemplateManager->onResolutionChanged();
	TheMouse->onResolutionChanged();

	AsciiString text;
	text.format("%d %d", newDispSettings.xRes, newDispSettings.yRes);
	OptionPreferences pref;
	pref["Resolution"] = text;
	pref.write();
	TheShell->recreateWindowLayouts();
	TheInGameUI->recreateControlBar();
}

void DoResolutionDialog()
{
	UnicodeString size, text = TheGameText->fetch("GUI:Resolution");
	size.format(L": %dx%d\n", newDispSettings.xRes, newDispSettings.yRes);
	text.concat(size);
	TheWindowManager->gogoMessageBox(10, 10, -1, -1, MSG_BOX_OK | MSG_BOX_CANCEL, TheGameText->fetch("GUI:Resolution"), text, nullptr, nullptr, keepResolution, takeBackResolution);
}

void MainMenuUpdate(WindowLayout *layout, void *userData)
{
	if (TheGameLogic->isInGame() && !TheGameLogic->isInShellGame()) return;
	if (DontShowMainMenu) s_entered = FALSE;
	if (s_entered && s_delay-- == 1)
	{
		TheTransitionHandler->setGroup("MainMenuDefaultMenuLogoFade");
		TheWindowManager->winSetFocus(s_parent);
		s_delay = 2;
		s_entered = FALSE;
	}
	if (s_moving && TheTransitionHandler->isFinished()) s_moving = FALSE;
	if (s_signWaits && !s_moving)
	{
		if (s_side) TheTransitionHandler->setGroup(name("MainMenuFaction", s_side->sign));
		s_signWaits = FALSE;
	}
	if (s_starting && TheShell->isAnimFinished() && TheTransitionHandler->isFinished()) startGame();
	if (s_leaving && TheShell->isAnimFinished() && TheTransitionHandler->isFinished()) shutdownComplete(layout);
}

WindowMsgHandledType MainMenuInput(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	if (!s_asleep) return MSG_IGNORED;
	if (msg == GWM_MOUSE_POS && TheGlobalData->m_shellMapOn)
	{
		const Int x = mData1 & 0xFFFF, y = mData1 >> 16;
		static const Int firstX = x, firstY = y;
		if (abs(x - firstX) <= 20 && abs(y - firstY) <= 20) return MSG_IGNORED;
	}
	else if (msg != GWM_MOUSE_POS && msg != GWM_CHAR) return MSG_IGNORED;
	s_delay = 1;
	menus::show(s_panels[PANEL_MAIN]);
	TheTransitionHandler->setGroup("MainMenuFade", TRUE);
	TheTransitionHandler->setGroup("MainMenuDefaultMenu");
	TheMouse->setVisibility(TRUE);
	s_asleep = FALSE;
	return MSG_HANDLED;
}

static void mouseOver(Int button, Bool comes)
{
	for (const Told &t : s_told)
		if (button == menus::id(t.button)) return SignalUIInteraction(t.pressed + (comes ? 1 : 2));
	for (const Side &side : s_sides)
	{
		if (button != menus::id(side.button)) continue;
		if (s_moving && !s_chosen && (comes || s_signWaits))
		{
			s_signWaits = comes;
			s_side = comes ? &side : nullptr;
		}
		if (s_chosen || s_moving) return;
		if (comes) TheTransitionHandler->setGroup(name("MainMenuFaction", side.sign));
		else TheTransitionHandler->reverse(name("MainMenuFaction", side.sign));
		return;
	}
}

// A campaign, or the challenge: asks for the difficulty.
static void chooseSide(const Side &side)
{
	const AsciiString sign = name("MainMenuFaction", side.sign);
	showAddedButtons(!side.campaign);
	if (side.campaign) TheCampaignManager->setCampaign(side.campaign);
	TheTransitionHandler->setGroup(sign);
	if (side.campaign) TheTransitionHandler->remove(sign, TRUE);
	menus::show(menus::window(s_parent, name(W("WinFaction"), side.sign).str()), FALSE);
	TheTransitionHandler->reverse(name("MainMenuSinglePlayerMenuBack", side.sign));
	TheTransitionHandler->setGroup(name("MainMenuDifficultyMenu", side.sign));
	s_chosen = TRUE;
	s_signWaits = FALSE;
	s_side = &side;
	if (!side.campaign) s_challenge = TRUE;
}

// A single battle, or the player's own missions.
static void openMaps(const char *menu, const char *back)
{
	s_pushed = s_chosen = TRUE;
	menus::show(s_panels[PANEL_SINGLE]);
	TheTransitionHandler->remove("MainMenuFactionSkirmish");
	TheTransitionHandler->reverse(TheTransitionHandler->hasGroup(back) ? back : "MainMenuSinglePlayerMenuBackSkirmish");
	TheShell->push(menu);
}

static void openLobby(Bool online)
{
	if (TheHostApp.goOnline && !TheHostApp.goOnline(online))
	{
		MessageBoxOk(UnicodeString(L"Online"), UnicodeString(L"The server does not answer. Is this computer connected to the internet?"), nullptr);
		return;
	}
	s_moving = s_pushed = TRUE;
	menus::show(s_panels[PANEL_MULTIPLAYER]);
	TheTransitionHandler->reverse("MainMenuMultiPlayerMenuTransitionToNext");
	TheShell->push(LanLobbyLayout());
	SignalUIInteraction(SHELL_SCRIPT_HOOK_MAIN_MENU_NETWORK_SELECTED);
}

static void pressed(Int button)
{
	const auto is = [button](const char *name) { return button == menus::id(name); };
	const auto difficulty = std::find_if(s_difficulties.begin(), s_difficulties.end(), [button](const Difficulty &d) { return d.button == button; });

	// these work at any time
	if (TheTransitionHandler->isFinished() && difficulty == s_difficulties.end()) s_challenge = FALSE; // a slip of the mouse during a transition does not count
	if (is(W("ButtonGeneralsX"))) { TheHostApp.barPage = true; return; }
	if (is(W("ButtonWorldBuilder")))
	{
		if (_spawnl(_P_NOWAIT, "WorldBuilder.exe", "WorldBuilder.exe", nullptr) < 0)
			MessageBoxOk(TheGameText->fetch("GUI:WorldBuilder"), TheGameText->fetch("GUI:WorldBuilderLoadFailed"), nullptr);
		return;
	}
	if (is(W("ButtonExit")))
	{
		if (TheGlobalData->m_windowed) quitGame();
		else QuitMessageBoxYesNo(TheGameText->fetch("GUI:QuitPopupTitle"), TheGameText->fetch("GUI:QuitPopupMessage"), quitGame, nullptr);
		return;
	}

	if (s_moving) return;
	if (difficulty != s_difficulties.end()) return startWith(Difficulty(*difficulty));
	if (is(W("ButtonOnline")) || is(W("ButtonNetwork"))) return openLobby(is(W("ButtonOnline")));
	if (is(W("ButtonOptions")))
	{
		s_moving = TRUE;
		SignalUIInteraction(SHELL_SCRIPT_HOOK_MAIN_MENU_OPTIONS_SELECTED);
		WindowLayout *options = TheShell->getOptionsLayout(TRUE);
		options->runInit();
		options->hide(FALSE);
		options->bringForward();
		return;
	}
	if (is(W("ButtonDiffBack")))
	{
		s_moving = TRUE;
		TheCampaignManager->setCampaign(AsciiString::TheEmptyString);
		if (s_side && s_side != &SKIRMISH)
		{
			TheTransitionHandler->reverse(name("MainMenuDifficultyMenu", s_side->sign, "Back"));
			TheTransitionHandler->setGroup(name("MainMenuSinglePlayer", s_side->campaign ? s_side->campaign : s_side->sign, "MenuFromDiff"));
		}
		s_chosen = FALSE;
		return;
	}
	for (const Way &way : s_ways)
	{
		if (!is(way.button)) continue;
		if (s_chosen && is(W("ButtonSingleBack"))) return;
		s_moving = TRUE;
		s_pushed = way.menu != nullptr;
		menus::show(s_panels[way.panel]);
		if (way.gone) TheTransitionHandler->remove(way.gone);
		TheTransitionHandler->reverse(way.back);
		if (way.next) TheTransitionHandler->setGroup(way.next);
		if (way.menu) TheShell->push(way.menu);
		return;
	}

	if (s_chosen) return;
	if (is(W("ButtonCustomMission"))) return openMaps("Menus/MapSelectMenu.wnd", "MainMenuSinglePlayerMenuBackCustomMission");
	if (is(SKIRMISH.button))
	{
		openMaps("Menus/SkirmishGameOptionsMenu.wnd", "MainMenuSinglePlayerMenuBackSkirmish");
		return SignalUIInteraction(SHELL_SCRIPT_HOOK_MAIN_MENU_SKIRMISH_SELECTED);
	}
	for (const Side &side : s_sides)
		if (is(side.button)) return chooseSide(side);
}

WindowMsgHandledType MainMenuSystem(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	switch (msg)
	{
		case GWM_CREATE:
		case GWM_DESTROY:
			return MSG_HANDLED;
		case GWM_INPUT_FOCUS:
			if (mData1 == TRUE) *(Bool *)mData2 = TRUE;
			return MSG_HANDLED;
		case GBM_MOUSE_ENTERING:
		case GBM_MOUSE_LEAVING:
			mouseOver(((GameWindow *)mData1)->winGetWindowId(), msg == GBM_MOUSE_ENTERING);
			return MSG_HANDLED;
		case GBM_SELECTED:
			if (!s_pushed) pressed(((GameWindow *)mData1)->winGetWindowId());
			return MSG_HANDLED;
	}
	return MSG_IGNORED;
}
