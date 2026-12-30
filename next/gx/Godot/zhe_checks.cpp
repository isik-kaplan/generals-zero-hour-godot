// SPDX-License-Identifier: GPL-3.0-or-later
// Tests of everything around a match: menus, missions, saved games. Without ZHE_CHECK nothing here runs.
// ZHE_CHECK is a list of commands with a space between them, done one after the other:
//   mission=USA|China|GLA,number from 1[,difficulty 0-2]     starts it as the menu does
//   challenge=number of the general 0-11,number from 1[,difficulty]
//   at=step  wait=ms  speed=steps per second  until=menu|game|game,skip|score|input (at most 120 s)
//   save  load[=file]  dump=name (all that is saved, as text, in the user folder)  loadraw=file (without looking at its header first)
//   win  lose  state  buttons (what can be pressed now)  press=Menu.wnd:Button (with the mouse)  move=x,y  set=Menu.wnd:Thing,number  get=Menu.wnd:Thing
//   open=Menus/Screen.wnd  map=file[,difficulty] (any map as a mission)  seed=number (of the match)  ground (all heights in one number)  flatten (81 barracks, each flattens its ground)  crater (nine holes)  put=Template,x,y[,me|foe[,health in percent]] (a unit or building at this place of the screen)  kill=word in the name  script=word (all scripts that contain it)
//   closing (windows that close themselves while the mouse presses or enters them)
//   hold=code  release=code  click=x,y  right=x,y  none (selects nothing)  chosen (how many are selected)  drawn[=word] (pictures on the ground and in the air)
//   type=text  key=code  drain=step (says when the match ends by itself)  quit
#include "PreRTS.h"
#include "zhe_api.h"
#include "zhe_app.h"
#include "zhe_checks.h"

#include "Common/FramePacer.h"
#include "Common/GameEngine.h"
#include "Common/GameState.h"
#include "Common/GameStateMap.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Radar.h"
#include "Common/RandomValue.h"
#include "Common/Recorder.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/XferCRC.h"
#include "Common/XferSave.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/ChallengeGenerals.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetSlider.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/Shell.h"
#include "GameClient/TerrainVisual.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/GhostObject.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptActions.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/SidesList.h"
#include "GameLogic/TerrainLogic.h"
#include "GameNetwork/GameInfo.h"

#include <cstdio>
#include <string>
#include <typeinfo>
#include <vector>

namespace
{
// Writes everything that goes through it as text, one value in a line, so that two states can be compared.
struct TextOut
{
	FILE *f = nullptr; int depth = 0;
	void line(const std::string &s) { fprintf(f, "%*s%s\n", depth, "", s.c_str()); }
	void bytes(const void *data, int size)
	{
		std::string s; char part[48]; const unsigned char *b = (const unsigned char *)data;
		if (size > 64) { unsigned h = 2166136261u; for (int i = 0; i < size; ++i) h = (h ^ b[i]) * 16777619u; snprintf(part, sizeof part, "%d bytes %08X", size, h); line(part); return; }
		for (int i = 0; i < size; ++i) { snprintf(part, sizeof part, "%02X", b[i]); s += part; }
		if (size == 4) { int i; float r; memcpy(&i, b, 4); memcpy(&r, b, 4); snprintf(part, sizeof part, " %d %g", i, r); s += part; }
		line(s);
	}
	void enter(Snapshot *of)
	{
		std::string name = typeid(*of).name();
		if (const Object *o = dynamic_cast<const Object *>(of)) name += " " + std::to_string((unsigned)o->getID()) + " " + o->getTemplate()->getName().str();
		else if (Drawable *d = dynamic_cast<Drawable *>(of)) name += " " + std::to_string((unsigned)d->getID()) + " " + d->getTemplate()->getName().str();
		line("[" + name); ++depth;
	}
	void leave() { --depth; line("]"); }
};
class SaveText : public XferSave
{
public:
	TextOut out;
	void xferSnapshot(Snapshot *s) override { out.enter(s); XferSave::xferSnapshot(s); out.leave(); }
	Int beginBlock() override { return 0; }
	void endBlock() override {}
	void skip(Int) override {}
	void xferAsciiString(AsciiString *s) override { out.line(std::string("\"") + s->str() + "\""); }
protected:
	void xferImplementation(void *data, Int size) override { out.bytes(data, size); }
};
class SumText : public XferCRC
{
public:
	TextOut out;
	void xferSnapshot(Snapshot *s) override { if (!s) return; out.enter(s); XferCRC::xferSnapshot(s); out.leave(); }
	void xferAsciiString(AsciiString *s) override { out.line(std::string("\"") + s->str() + "\""); }
protected:
	void xferImplementation(void *data, Int size) override { out.bytes(data, size); }
};

void dump(const std::string &name)
{
	const std::string base = std::string(TheGlobalData->getPath_UserData().str()) + name;
	SaveText save; save.out.f = fopen((base + ".save.txt").c_str(), "w");
	SumText sum; sum.out.f = fopen((base + ".sum.txt").c_str(), "w");
	if (!save.out.f || !sum.out.f) { printf("CHECK dump %s cannot be written\n", name.c_str()); return; }
	Snapshot *const parts[] = {TheCampaignManager, TheTerrainLogic, TheTeamFactory, ThePlayerList, TheGameLogic, TheRadar, TheScriptEngine, TheSidesList, TheTacticalView,
		TheGameClient, TheInGameUI, ThePartitionManager, TheParticleSystemManager, TheTerrainVisual, TheGhostObjectManager,
		&TheTerrainLogic->waterSurface(), TheTerrainVisual->getScenery()};
	for (Snapshot *p : parts) if (p->isXferEnabled()) save.xferSnapshot(p);
	fprintf(sum.out.f, "seed %08X\n", GetGameLogicRandomSeedCRC());
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject()) sum.xferSnapshot(o);
	sum.xferSnapshot(ThePartitionManager); sum.xferSnapshot(ThePlayerList); sum.xferSnapshot(TheAI);
	fclose(save.out.f); fclose(sum.out.f);
	printf("CHECK dump %s at step %u\n", name.c_str(), TheGameLogic->getFrame());
}

int objects() { int n = 0; for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject()) ++n; return n; }
std::string windowName(GameWindow *w) { return TheNameKeyGenerator->keyToName((NameKeyType)w->winGetWindowId()).str(); }
bool visible(GameWindow *w) { for (; w; w = w->winGetParent()) if (w->winIsHidden()) return false; return true; }
bool usable(GameWindow *w) { for (GameWindow *p = w; p; p = p->winGetParent()) if (!p->winGetEnabled()) return false; return visible(w); }
GameWindow *find(const std::string &name) { return TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(name.c_str())); }
std::string narrow(const UnicodeString &u) { AsciiString a; a.translate(u); return a.str(); }

void describe(GameWindow *w, const char *word)
{
	const UnsignedInt style = w->winGetStyle(); std::string more;
	if (BitIsSet(style, GWS_CHECK_BOX)) more = GadgetCheckBoxIsChecked(w) ? " checked" : " not checked";
	else if (BitIsSet(style, GWS_HORZ_SLIDER) || BitIsSet(style, GWS_VERT_SLIDER)) more = " at " + std::to_string(GadgetSliderGetPosition(w));
	else if (BitIsSet(style, GWS_COMBO_BOX)) { Int at = -1; GadgetComboBoxGetSelectedPos(w, &at); more = " choice " + std::to_string(at) + " \"" + narrow(GadgetComboBoxGetText(w)) + "\""; }
	else if (BitIsSet(style, GWS_ENTRY_FIELD)) more = " \"" + narrow(GadgetTextEntryGetText(w)) + "\"";
	else if (BitIsSet(style, GWS_SCROLL_LISTBOX))
	{
		const Int rows = GadgetListBoxGetNumEntries(w); Int at = -1, *several = nullptr; if (((ListboxData *)w->winGetUserData())->multiSelect) { GadgetListBoxGetSelected(w, (Int *)&several); at = several[0]; } else GadgetListBoxGetSelected(w, &at); more = " " + std::to_string(rows) + " rows, chosen " + std::to_string(at);
		for (Int i = 0; i < rows && i < 12; ++i) more += "\n         " + narrow(GadgetListBoxGetText(w, i, 0));
	}
	else more = " \"" + narrow(w->winGetText()) + "\"";
	Int x, y, sx, sy; w->winGetScreenPosition(&x, &y); w->winGetSize(&sx, &sy);
	printf("%s %s%s%s [%d,%d %dx%d]\n", word, windowName(w).c_str(), more.c_str(), usable(w) ? "" : " (off)", x, y, sx, sy);
}
void list(GameWindow *w)
{
	for (; w; w = w->winGetNext())
	{
		if (w->winIsHidden()) continue;
		const UnsignedInt gadgets = GWS_PUSH_BUTTON | GWS_RADIO_BUTTON | GWS_CHECK_BOX | GWS_VERT_SLIDER | GWS_HORZ_SLIDER | GWS_SCROLL_LISTBOX | GWS_ENTRY_FIELD | GWS_STATIC_TEXT | GWS_COMBO_BOX;
		if (BitIsSet(w->winGetStyle(), gadgets) && windowName(w).size() > 0 && windowName(w).find("ControlBar.wnd") == std::string::npos) describe(w, "BUTTON");
		if (!BitIsSet(w->winGetStyle(), GWS_COMBO_BOX | GWS_SCROLL_LISTBOX)) list(w->winGetChild());
	}
}

void state()
{
	const Coord3D &at = TheTacticalView->getPosition();
	const Player *me = ThePlayerList->getLocalPlayer();
	const Mission *mission = TheCampaignManager->getCurrentMission();
	printf("STATE step %u rate %d mode %d objects %d money %u view %.1f,%.1f angle %.3f pitch %.3f zoom %.3f height %.1f of %.1f/%.1f ground %.1f/%.1f input %d frozen %d letterbox %d ending %d won %d mission %s map %s difficulty %d seed %08X\n", TheGameLogic->getFrame(), getSimulationRate(), (int)TheGameLogic->getGameMode(),
		objects(), me ? me->getMoney()->countMoney() : 0, at.x, at.y, TheTacticalView->getAngle(), TheTacticalView->getPitch(), TheTacticalView->getZoom(), TheTacticalView->getHeightAboveGround(), TheTacticalView->getMaxHeightAboveGround(), TheGlobalData->m_maxCameraHeight, at.z, TheTacticalView->getTerrainHeightAtPivot(), TheInGameUI->getInputEnabled(), TheScriptEngine->isTimeFrozenScript(),
		TheScriptEngine->isLetterBoxActive(), TheScriptEngine->isGameEnding(), TheCampaignManager->isVictorious(), mission ? mission->m_name.str() : "-", TheGlobalData->m_mapName.str(), (int)TheScriptEngine->getGlobalDifficulty(), GetGameLogicRandomSeedCRC());
}

void startMission(const std::string &value, bool challenge)
{
	const size_t comma = value.find(',');
	int number = 1, difficulty = DIFFICULTY_NORMAL; sscanf(value.c_str() + comma + 1, "%d,%d", &number, &difficulty);
	const std::string who = value.substr(0, comma);
	if (!TheShell->isShellActive()) printf("CHECK the menu is not there\n");
	if (challenge)
	{
		if (!TheChallengeGameInfo) TheChallengeGameInfo = NEW SkirmishGameInfo;
		TheChallengeGameInfo->init(); TheChallengeGameInfo->clearSlotList(); TheChallengeGameInfo->reset(); TheChallengeGameInfo->enterGame();
		const GeneralPersona &g = TheChallengeGenerals->getChallengeGenerals()[atoi(who.c_str())];
		TheCampaignManager->setCampaign(g.getCampaign());
		const Int t = ThePlayerTemplateStore->getTemplateNumByName(g.getPlayerTemplateName());
		TheChallengeGenerals->setCurrentPlayerTemplateNum(t); TheChallengeGenerals->setCurrentDifficulty((GameDifficulty)difficulty);
		GameSlot slot; slot.setState(SLOT_PLAYER, ThePlayerTemplateStore->getNthPlayerTemplate(t)->getDisplayName()); slot.setPlayerTemplate(t); TheChallengeGameInfo->setSlot(0, slot);
	}
	else TheCampaignManager->setCampaign(who.c_str());
	for (int i = 1; i < number; ++i) TheCampaignManager->gotoNextMission();
	const Mission *m = TheCampaignManager->getCurrentMission();
	if (!m) { printf("CHECK %s has no mission %d\n", who.c_str(), number); return; }
	printf("CHECK %s mission %d is %s, map %s, movie \"%s\", next \"%s\", general \"%s\"\n", who.c_str(), number, m->m_name.str(), m->m_mapName.str(), m->m_movieLabel.str(), m->m_nextMission.str(), m->m_generalName.str());
	if (challenge) TheChallengeGameInfo->setMap(m->m_mapName);
	TheWritableGlobalData->m_pendingFile = m->m_mapName;
	if (TheGameLogic->isInGame()) TheGameLogic->clearGameData();
	TheCampaignManager->setGameDifficulty((GameDifficulty)difficulty); TheScriptEngine->setGlobalDifficulty((GameDifficulty)difficulty);
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_NEW_GAME);
	msg->appendIntegerArgument(GAME_SINGLE_PLAYER); msg->appendIntegerArgument(difficulty); msg->appendIntegerArgument(TheCampaignManager->getRankPoints());
	if (challenge) msg->appendIntegerArgument(TheGlobalData->m_framesPerSecondLimit);
	InitRandom(0);
}

void startMap(const std::string &value)
{
	const size_t comma = value.find(','); const int difficulty = comma == std::string::npos ? DIFFICULTY_NORMAL : atoi(value.c_str() + comma + 1);
	TheWritableGlobalData->m_pendingFile = value.substr(0, comma).c_str();
	if (TheGameLogic->isInGame()) TheGameLogic->clearGameData();
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_NEW_GAME);
	msg->appendIntegerArgument(GAME_SINGLE_PLAYER); msg->appendIntegerArgument(difficulty); msg->appendIntegerArgument(0);
	InitRandom(0);
}

void ground(const char *when)
{
	Region3D e; TheTerrainLogic->getExtent(&e); uint32_t h = 2166136261u; double sum = 0; int n = 0;
	for (Real y = e.lo.y; y <= e.hi.y; y += MAP_XY_FACTOR) for (Real x = e.lo.x; x <= e.hi.x; x += MAP_XY_FACTOR)
	{
		const Real z = TheTerrainLogic->getGroundHeight(x, y); uint32_t v; memcpy(&v, &z, 4); h = (h ^ v) * 16777619u; sum += z; ++n;
	}
	printf("GROUND %s step %u: %08X, %d points, mean %.4f\n", when, TheGameLogic->getFrame(), h, n, sum / n);
}

// Buildings and holes on a grid over the whole map, through the functions the game uses for them.
void change(bool holes)
{
	Region3D e; TheTerrainLogic->getExtent(&e); const int per = holes ? 4 : 10;
	const ThingTemplate *b = TheThingFactory->findTemplate("AmericaBarracks");
	for (int i = 1; i < per; ++i) for (int j = 1; j < per; ++j)
	{
		Object *o = TheThingFactory->newObject(b, ThePlayerList->getLocalPlayer()->getDefaultTeam());
		Coord3D c; c.x = e.lo.x + (e.hi.x - e.lo.x) * i / per + holes * 77; c.y = e.lo.y + (e.hi.y - e.lo.y) * j / per; c.z = TheTerrainLogic->getGroundHeight(c.x, c.y);
		o->setPosition(&c);
		if (holes) TheTerrainLogic->createCraterInTerrain(o); else TheTerrainLogic->flattenTerrain(o);
	}
	ground(holes ? "after craters" : "after buildings");
}

AsciiString s_saved;
void loadFile(AsciiString file, bool header)
{
	AvailableGameInfo info; info.filename = file; info.prev = info.next = nullptr;
	const bool inGame = TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
	try { if (header) TheGameState->getSaveGameInfoFromFile(file, &info.saveGameInfo); } catch (...) { printf("CHECK load: the header of %s cannot be read\n", file.str()); return; }
	if (!inGame) TheGameLogic->prepareNewGame(GAME_SINGLE_PLAYER, DIFFICULTY_NORMAL, 0);
	const int code = (int)TheGameState->loadGame(info, inGame);
	printf("CHECK loaded %s code %d checksum %08X\n", file.str(), code, TheGameLogic->isInGame() ? TheGameLogic->getCRC(CRC_RECALC) : 0);
	state();
}

bool scoreScreen() { GameWindow *w = find("ScoreScreen.wnd:ParentScoreScreen"); return w && visible(w); }
} // namespace

namespace
{
// What the game does when a window closes itself in the middle of a mouse event: nothing may point at it afterwards.
unsigned s_closeOn = 0;
WindowMsgHandledType closesItself(GameWindow *w, UnsignedInt msg, WindowMsgData, WindowMsgData)
{
	if (msg == s_closeOn) TheWindowManager->winDestroy(w);
	return MSG_HANDLED;
}
// What lies in the view beside the models: pictures, how many, their middle and colour. With a word: only those with it in the name.
void drawn(const std::string &word)
{
	ZheEffects e; zheEffects(e);
	for (const ZheGeometry &g : e.lines) if (g.texture.find(word) != std::string::npos)
	{
		const size_t n = g.positions.size() / 3; float x = 0, y = 0, z = 0, c[4] = {};
		for (size_t i = 0; i < n; ++i) { x += g.positions[i * 3]; z += g.positions[i * 3 + 1]; y -= g.positions[i * 3 + 2]; for (int k = 0; k < 4; ++k) c[k] += g.colors[i * 4 + k]; }
		printf("DRAWN line %s blend %d points %zu middle %.0f %.0f %.0f colour %.2f %.2f %.2f %.2f\n", g.texture.c_str(), g.blend, n, x / n, y / n, z / n, c[0] / n, c[1] / n, c[2] / n, c[3] / n);
	}
	for (const ZheSprites &b : e.sprites) for (const auto &l : b.layers) if (l.second.find(word) != std::string::npos)
	{
		size_t n = 0;
		for (size_t i = 0; i < b.data.size(); i += 16) n += (int)b.data[i + 9] == l.first;
		printf("DRAWN sorted %s floats %zu\n", l.second.c_str(), n * 16);
	}
	for (const ZheSprites &b : e.sprites) if (b.blend != ZHE_SORTED && b.texture.find(word) != std::string::npos) printf("DRAWN sprite %s blend %d flat %d floats %zu\n", b.texture.c_str(), b.blend, (int)b.flat, b.data.size());
}
void closing()
{
	for (int entering = 0; entering < 2; ++entering)
	{
		ICoord2D at = {30, 30}, none = {0, 0};
		GameWindow *w = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED | WIN_STATUS_ABOVE, 10, 10, 60, 60, nullptr);
		w->winSetInputFunc(closesItself);
		s_closeOn = entering ? GWM_MOUSE_ENTERING : GWM_LEFT_DOWN;
		TheWindowManager->winProcessMouseEvent(entering ? GWM_MOUSE_POS : GWM_LEFT_DOWN, &at, &none);
		const bool held = TheWindowManager->winGetGrabWindow() == w, over = TheWindowManager->winGetWindowUnderMouse() == w;
		printf("CHECK closing while the mouse %s: %s\n", entering ? "enters" : "presses", held ? "FAILED, still held" : over ? "FAILED, still under the mouse" : "ok");
		if (held || over) { fflush(stdout); _Exit(1); } // the next event would use freed memory
		TheWindowManager->update();
		TheWindowManager->winProcessMouseEvent(GWM_LEFT_UP, &at, &none);
	}
}
}

#include "test-deep.inl"
#include "test-trace.inl"
#include "test-deep-chance.inl"
#include "Common/AiMatch.h"
bool zhePlaying() { return TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && !TheGameLogic->isLoadingMap() && !TheGlobalData->m_loadScreenRender && TheGameLogic->getFrame() > 30 && TheInGameUI->getInputEnabled(); }
void zheDeepBattles()
{
	if (getenv("ZHE_LAB")) { TheAiMatchStepDone = [] { zheSceneStep(); zheDeepStep(); zheChanceStep(); }; return; }
	for (const char *name : {"ZHE_DEEP", "ZHE_DEEP_TEXT", "ZHE_DEEP_BREAK", "ZHE_CHANCE_MEMORY", "ZHE_CHANCE_NAMES", "ZHE_CHANCE_DRAWING", "ZHE_EVENTS"})
		if (getenv(name)) TheAiMatchStepDone = [] { zheDeepStep(); zheChanceStep(); };
}

void zheChecks(uint32_t step, bool newStep)
{
	if (newStep) zheDeepStep();
	static const char *wanted = getenv("ZHE_CHECK");
	if (!wanted || TheNetwork) return;
	static std::vector<std::string> commands;
	static size_t next = 0;
	static uint32_t due = 0, since = 0, pictures = 0;
	if (commands.empty())
	{
		std::string c;
		for (const char *p = wanted;; ++p) { if (*p && *p != ' ') { c += *p; continue; } if (!c.empty()) commands.push_back(c); c.clear(); if (!*p) break; }
		commands.push_back("nothing");
	}
	if (++pictures < 60) return;
	static bool busy = false; // a load draws its own pictures
	if (busy) return;
	struct Busy { Busy() { busy = true; } ~Busy() { busy = false; } } now;

	// What happens, in short.
	static int mode = -1; static bool letterbox = false, ending = false, input = true, frozen = false, score = false; static uint32_t started = 0;
	const int modeNow = TheGameLogic->isInGame() ? (int)TheGameLogic->getGameMode() : -1;
	const auto event = [&](const char *what) { printf("EVENT step %u, %.1f s: %s\n", step, (timeGetTime() - started) / 1000.0, what); fflush(stdout); };
	if (modeNow != mode) { mode = modeNow; started = timeGetTime(); event(("game mode " + std::to_string(mode) + ", map " + TheGlobalData->m_mapName.str()).c_str()); }
	if (TheScriptEngine->isLetterBoxActive() != letterbox) { letterbox = !letterbox; event(letterbox ? "film scene begins" : "film scene ends"); }
	if (TheInGameUI->getInputEnabled() != input) { input = !input; event(input ? "the player may act" : "the player may not act"); }
	if (TheScriptEngine->isTimeFrozenScript() != frozen) { frozen = !frozen; event(frozen ? "time stands still" : "time goes on"); }
	if (TheScriptEngine->isGameEnding() != ending) { ending = !ending; if (ending) event(TheCampaignManager->isVictorious() ? "VICTORY" : "DEFEAT"); }
	if (scoreScreen() != score) { score = !score; event(score ? "score screen" : "score screen is gone"); }

	const bool playing = TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && modeNow != GAME_NONE && step > 0 && !TheGameLogic->isLoadingMap() && !TheGlobalData->m_loadScreenRender;
	while (next < commands.size() && timeGetTime() >= due)
	{
		const std::string &c = commands[next];
		const size_t eq = c.find('=');
		const std::string name = c.substr(0, eq), value = eq == std::string::npos ? "" : c.substr(eq + 1);
		if (!since) since = timeGetTime();
		const bool late = timeGetTime() - since > 120000;
		if (name == "at" && (step < (uint32_t)atoi(value.c_str()) || !playing) && !late) return;
		if (name == "until" && !late)
		{
			const bool there = value == "menu" ? TheShell->isShellActive() && !score && !TheGameLogic->isLoadingMap() : value.compare(0, 4, "game") == 0 ? playing :
				value == "score" ? score : value == "input" ? input && playing && step > 30 : true;
			if (!there)
			{
				static uint32_t pressed = 0, shown = 0; // game,skip: past the briefing's movie. Pressed late, Escape would open the menu and stop the game
				if (!TheGlobalData->m_loadScreenRender) shown = timeGetTime();
				if (value == "game,skip" && TheGlobalData->m_loadScreenRender && timeGetTime() - shown > 700 && timeGetTime() - pressed > 15000) { pressed = timeGetTime(); zheInput({ZHE_KEY, 0, 0, 1, true}); zheInput({ZHE_KEY, 0, 0, 1, false}); }
				return;
			}
		}
		if ((name == "at" || name == "until") && late) printf("CHECK gave up waiting for %s\n", c.c_str());
		since = 0; ++next;
		if (name == "wait") due = timeGetTime() + atoi(value.c_str());
		else if (name == "speed") zheInput({ZHE_SPEED, 0, 0, atoi(value.c_str())});
		else if (name == "mission" || name == "challenge") startMission(value, name == "challenge");
		else if (name == "map") startMap(value);
		else if (name == "open") TheShell->push(value.c_str()); // a screen that no button of this menu leads to
		else if (name == "put") // on the ground under this place of the screen
		{
			char thing[128] = "", whose[8] = "me"; int x = 0, y = 0; float health = 100; sscanf(value.c_str(), "%127[^,],%d,%d,%7[^,],%f", thing, &x, &y, whose, &health);
			Player *me = ThePlayerList->getLocalPlayer(), *owner = strcmp(whose, "me") ? nullptr : me;
			for (Int i = 0; !owner && i < ThePlayerList->getPlayerCount(); ++i) { Player *p = ThePlayerList->getNthPlayer(i); if (p != me && me->getRelationship(p->getDefaultTeam()) == ENEMIES) owner = p; }
			const ThingTemplate *t = TheThingFactory->findTemplate(thing); const ICoord2D at = {x, y}; Coord3D ground;
			if (!t || !owner) printf("CHECK cannot put %s\n", value.c_str());
			else
			{
				TheTacticalView->screenToTerrain(&at, &ground);
				Object *o = TheThingFactory->newObject(t, owner->getDefaultTeam()); o->setPosition(&ground);
				BodyModuleInterface *body = o->getBodyModule(); if (health < 100) body->internalChangeHealth(body->getMaxHealth() * (health - 100) / 100);
				printf("CHECK put %s at %.0f,%.0f, health %.0f of %.0f\n", thing, ground.x, ground.y, body->getHealth(), body->getMaxHealth());
			}
		}
		else if (name == "kill") // everything whose name holds the word
		{
			int n = 0;
			for (Object *o = TheGameLogic->getFirstObject(), *after; o; o = after) { after = o->getNextObject(); if (strstr(o->getTemplate()->getName().str(), value.c_str()) && !o->isKindOf(KINDOF_WAVEGUIDE)) { o->kill(); ++n; } }
			printf("CHECK killed %d times %s\n", n, value.c_str());
		}
		else if (name == "script") // what the script with this name waits for and does; _ for a space
		{
			std::string want = value; for (char &c : want) if (c == '_') c = ' ';
			const auto show = [&](Script *x)
			{
				for (; x; x = x->getNext())
				{
					std::string all = x->getName().str(); // the word may be in its name, conditions or actions
					for (OrCondition *o = x->getOrCondition(); o; o = o->getNextOrCondition()) for (Condition *k = o->getFirstAndCondition(); k; k = k->getNext()) all += std::string("\n   if ") + k->getUiText().str();
					for (ScriptAction *a = x->getAction(); a; a = a->getNext()) all += std::string("\n   do ") + a->getUiText().str();
					if (all.find(want) != std::string::npos) printf("SCRIPT %s\n", all.c_str());
				}
			};
			for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
				if (ScriptList *l = TheSidesList->getSideInfo(i)->getScriptList()) { show(l->getScript()); for (ScriptGroup *g = l->getScriptGroup(); g; g = g->getNext()) show(g->getScript()); }
		}
		else if (name == "seed") InitRandom(atoi(value.c_str()));
		else if (name == "ground") ground("asked");
		else if (name == "flatten" || name == "crater") change(name == "crater");
		else if (name == "state") state();
		else if (name == "dump") dump(value);
		else if (name == "win") TheScriptEngine->debugVictory();
		else if (name == "lose") TheScriptActions->executeAction(newInstance(ScriptAction)(ScriptAction::DEFEAT));
		else if (name == "save")
		{
			const SaveResult r = TheGameState->saveGame("", UnicodeString(L"test"), SAVE_FILE_TYPE_NORMAL);
			s_saved = r.filename; printf("CHECK saved %s code %d checksum %08X\n", r.filename.str(), (int)r.saveCode, TheGameLogic->getCRC(CRC_RECALC)); state();
		}
		else if (name == "load") loadFile(value.empty() ? s_saved : AsciiString(value.c_str()), true);
		else if (name == "loadraw") loadFile(value.c_str(), false);
		else if (name == "buttons") { puts("BUTTONS"); list(TheWindowManager->winGetWindowList()); }
		else if (name == "press")
		{
			GameWindow *w = find(value);
			if (!w || !usable(w)) printf("CHECK %s cannot be pressed (%s)\n", value.c_str(), w ? "hidden or off" : "not there");
			else
			{
				Int x, y, sx, sy; w->winGetScreenPosition(&x, &y); w->winGetSize(&sx, &sy); x += BitIsSet(w->winGetStyle(), GWS_CHECK_BOX) ? sy / 2 : sx / 2; y += sy / 2;
				zheInput({ZHE_MOUSE_MOVE, x, y}); zheInput({ZHE_MOUSE_BUTTON, x, y, 1, true}); zheInput({ZHE_MOUSE_BUTTON, x, y, 1, false});
				printf("CHECK pressed %s at %d,%d\n", value.c_str(), x, y);
			}
			due = timeGetTime() + 300;
		}
		else if (name == "set" || name == "get")
		{
			const size_t comma = value.find(','); GameWindow *w = find(value.substr(0, comma)); const int n = comma == std::string::npos ? 0 : atoi(value.c_str() + comma + 1);
			if (!w) { printf("CHECK %s is not there\n", value.c_str()); }
			else
			{
				const UnsignedInt style = w->winGetStyle();
				if (name == "set")
				{
					if (BitIsSet(style, GWS_COMBO_BOX)) GadgetComboBoxSetSelectedPos(w, n);
					else if (BitIsSet(style, GWS_SCROLL_LISTBOX)) GadgetListBoxSetSelected(w, n);
					else if (BitIsSet(style, GWS_HORZ_SLIDER) || BitIsSet(style, GWS_VERT_SLIDER))
					{
						GadgetSliderSetPosition(w, n); // and what the slider says when it is moved by hand
						TheWindowManager->winSendSystemMsg(w->winGetOwner(), GSM_SLIDER_TRACK, (WindowMsgData)w, (WindowMsgData)n);
					}
					else if (BitIsSet(style, GWS_CHECK_BOX)) GadgetCheckBoxSetChecked(w, n);
				}
				describe(w, name == "set" ? "SET" : "GET");
			}
		}
		else if (name == "move") { int x = 0, y = 0; sscanf(value.c_str(), "%d,%d", &x, &y); zheInput({ZHE_MOUSE_MOVE, x, y}); due = timeGetTime() + 200; }
		else if (name == "type") for (char t : value) zheInput({ZHE_TEXT, 0, 0, t == '_' ? ' ' : t});
		else if (name == "key") { zheInput({ZHE_KEY, 0, 0, atoi(value.c_str()), true}); zheInput({ZHE_KEY, 0, 0, atoi(value.c_str()), false}); due = timeGetTime() + 200; }
		else if (name == "hold" || name == "release") { zheInput({ZHE_KEY, 0, 0, atoi(value.c_str()), name == "hold"}); due = timeGetTime() + 100; }
		else if (name == "click" || name == "right")
		{
			const size_t comma = value.find(','); const int x = atoi(value.c_str()), y = atoi(value.c_str() + comma + 1), button = name == "click" ? 1 : 2;
			zheInput({ZHE_MOUSE_MOVE, x, y}); zheInput({ZHE_MOUSE_BUTTON, x, y, button, true}); zheInput({ZHE_MOUSE_BUTTON, x, y, button, false}); due = timeGetTime() + 300;
		}
		else if (name == "double" || name == "drag" || name == "pull") // x,y: a double click; x,y,x2,y2 with the left or the right button
		{
			int x = 0, y = 0, x2 = 0, y2 = 0; const int n = sscanf(value.c_str(), "%d,%d,%d,%d", &x, &y, &x2, &y2), button = name == "pull" ? 2 : 1;
			zheInput({ZHE_MOUSE_MOVE, x, y}); zheInput({ZHE_MOUSE_BUTTON, x, y, button, true});
			if (n == 4) for (int i = 1; i <= 4; ++i) zheInput({ZHE_MOUSE_MOVE, x + (x2 - x) * i / 4, y + (y2 - y) * i / 4});
			else { x2 = x; y2 = y; zheInput({ZHE_MOUSE_BUTTON, x, y, button, false}); zheInput({ZHE_MOUSE_BUTTON, x, y, button, true, true}); }
			zheInput({ZHE_MOUSE_BUTTON, x2, y2, button, false}); due = timeGetTime() + 300;
		}
		else if (name == "wheel") zheInput({ZHE_MOUSE_WHEEL, 800, 400, atoi(value.c_str())});
		else if (name == "chosen") printf("CHECK %d things are selected, waypoint mode %d\n", TheInGameUI->getSelectCount(), (int)TheInGameUI->isInWaypointMode());
		else if (name == "none") { TheInGameUI->deselectAllDrawables(); due = timeGetTime() + 100; }
		else if (name == "drawn") drawn(value);
		else if (name == "closing") closing();
		else if (name == "quit") zheInput({ZHE_QUIT});
		else if (name == "finish") { printf("STEPS DONE by the script\n"); fflush(stdout); fflush(nullptr); _Exit(0); }
		else if (name != "at" && name != "until" && name != "nothing") printf("CHECK does not know %s\n", c.c_str());
		if (name != "nothing") fflush(stdout);
	}
}
