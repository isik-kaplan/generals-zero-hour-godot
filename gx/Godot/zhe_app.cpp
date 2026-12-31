// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"
#include "zhe_app.h"
#include "zhe_checks.h"
#include "zhe_stats.h"
#include "zhe_view.h"
#include "zhe_effects.h"

#include "Common/AiMatch.h"
#include "Common/FramePacer.h"
#include "Common/GameEngine.h"
#include "Common/GameLOD.h"
#include "Common/GlobalData.h"
#include "Common/HostApp.h"
#include "Common/PlayerTemplate.h"
#include "Common/Recorder.h"
#include "Common/GameState.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Armor.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Gadget.h"
#include "GameClient/InGameUI.h"
#include "GameClient/GameText.h"
#include "GameClient/HotKey.h"
#include "GameClient/Keyboard.h"
#include "GameClient/MetaEvent.h"
#include "GameClient/Mouse.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Shell.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/NetworkInterface.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/W3DView.h"
#include "WW3D2/camera.h"
#include "WW3D2/formconv.h"
#include "WW3D2/hostrender.h"
#include "WW3D2/texture.h"
#include "WW3D2/ww3d.h"

#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <sstream>

namespace
{
std::mutex s_inputLock;
std::vector<ZheInput> s_input; // filled by the other thread
std::deque<ZheInput> s_mouseInput, s_keyInput;
ZheAppFrame s_frame;
std::function<void(ZheAppFrame &)> s_onFrame;
struct SentImage { uint32_t version; uint32_t lastUsed; };
std::map<uint32_t, SentImage> s_images;
int s_fps = 60, s_wantedFps = 60;
ZheAppOptions::Agreed s_agreed;
uint32_t s_frames = 0, s_lastStep = 0xFFFFFFFF;

class HostMouse : public Mouse
{
public:
	void init() override { Mouse::init(); m_inputMovesAbsolute = TRUE; }
	void initCursorResources() override {}
	void draw() override { zheViewPointer(); drawCursorText(); if (m_visible) drawTooltip(); } // Godot draws the cursor alone
	void setCursor(MouseCursor cursor) override
	{
		Mouse::setCursor(cursor);
		m_currentCursor = cursor;
		s_frame.cursor.clear();
		if (cursor <= NONE || cursor >= NUM_MOUSE_CURSORS || !m_visible || m_cursorInfo[cursor].textureName.isEmpty()) return;
		s_frame.cursor = m_cursorInfo[cursor].textureName.str();
		const Int directions = m_cursorInfo[cursor].numDirections;
		if (directions <= 1) return;
		Int direction = 0; // 0 points right, then clockwise
		if (TheInGameUI && TheInGameUI->isScrolling())
		{
			const Coord2D by = TheInGameUI->getScrollAmount();
			if (by.x || by.y) direction = (Int)(fmod(atan2(by.y, by.x) + 2 * M_PI, 2 * M_PI) / (2 * M_PI / directions) + 0.5) % directions;
		}
		s_frame.cursor += std::to_string(direction);
	}

protected:
	void capture() override { onCursorCaptured(TRUE); } // the game scrolls at the edge of the screen only then
	void releaseCapture() override { onCursorCaptured(FALSE); }
	UnsignedByte getMouseEvent(MouseIO *out, Bool) override
	{
		if (s_mouseInput.empty()) return MOUSE_NONE;
		const ZheInput in = s_mouseInput.front(); s_mouseInput.pop_front();
		memset(out, 0, sizeof *out);
		out->pos.x = in.x; out->pos.y = in.y; out->time = timeGetTime();
		out->leftState = out->rightState = out->middleState = MBS_None;
		if (in.kind == ZHE_MOUSE_WHEEL) out->wheelPos = in.code; // 120 is one notch
		if (in.kind == ZHE_MOUSE_BUTTON)
		{
			const MouseButtonState state = !in.down ? MBS_Up : in.twice ? MBS_DoubleClick : MBS_Down;
			const UnsignedInt frame = TheGameLogic ? TheGameLogic->getFrame() : 1;
			if (in.code == 1) { out->leftState = state; out->leftFrame = frame; }
			else if (in.code == 2) { out->rightState = state; out->rightFrame = frame; }
			else { out->middleState = state; out->middleFrame = frame; }
			zheViewButton(in.code, in.down, in.x, in.y);
		}
		return MOUSE_OK;
	}
};

class HostKeyboard : public Keyboard
{
public:
	Bool getCapsState() override { return FALSE; }

protected:
	void getKey(KeyboardIO *key) override
	{
		key->key = KEY_NONE; key->status = KeyboardIO::STATUS_UNUSED; key->state = 0;
		// A press and its release never come in the same round: menus and movies look at one state per key.
		if (s_keyInput.empty() || (!s_keyInput.front().down && m_pressed.count(s_keyInput.front().code))) { m_pressed.clear(); return; }
		if (s_keyInput.front().down) m_pressed.insert(s_keyInput.front().code);
		key->key = (UnsignedByte)s_keyInput.front().code;
		key->state = s_keyInput.front().down ? KEY_STATE_DOWN : KEY_STATE_UP;
		s_keyInput.pop_front();
	}

private:
	std::set<int> m_pressed; // in this round
};

GameWindow *textField()
{
	GameWindow *w = TheWindowManager ? TheWindowManager->winGetFocus() : nullptr;
	return w && BitIsSet(w->winGetStyle(), GWS_ENTRY_FIELD) ? w : nullptr;
}

std::string s_barText; int s_barSide = -1; bool s_barNew = false; // under s_inputLock
unsigned s_barColors = 0;
std::string s_keysText; bool s_keysNew = false; std::vector<std::wstring> s_keyNames; // under s_inputLock
std::vector<ZheKeyEntry> s_keyList;

std::wstring withoutLetter(const UnicodeString &text)
{
	std::wstring s = text.str();
	s.erase(std::remove(s.begin(), s.end(), L'&'), s.end());
	return s;
}

void makeKeyList()
{
	for (const MetaMapRec *map = TheMetaMap->getFirstMetaMapRec(); map; map = map->m_next)
	{
		ZheKeyEntry e;
		Bool held, changeable;
		e.name = MetaMap::getKeyName(map, &held, &changeable).str();
		KeySettings::Key own;
		own.code = map->m_ownKey == MK_NONE ? 0 : map->m_ownKey;
		own.mods = (map->m_ownModState & CTRL ? KeySettings::CTRL : 0) | (map->m_ownModState & ALT ? KeySettings::ALT : 0) | (map->m_ownModState & SHIFT ? KeySettings::SHIFT : 0);
		if (map->m_ownUsableIn == COMMANDUSABLE_NONE || (held && map->m_transition != DOWN)) continue;
		e.own = KeySettings::keyText(own);
		e.text = map->m_displayName.str();
		e.where = map->m_ownUsableIn & 7;
		if (e.name == "toggle_fast_forward_replay") e.where = 4; // it does nothing in a match
		e.held = held; e.fixed = !changeable;
		s_keyList.push_back(e);
	}
	for (const char *way : {"up", "down", "left", "right"})
	{
		ZheKeyEntry e;
		e.name = std::string("scroll_") + way; e.own = way; e.where = 2; e.held = true;
		s_keyList.push_back(e);
	}
	std::map<std::string, ZheKeyEntry> buttons;
	const auto add = [&](const CommandButton *b) -> ZheKeyEntry * {
		const std::string name = KeySettings::lower(b->getTextLabel().str());
		if (!KeySettings::goodName(name) || name == "controlbar:stop" || b->getCommandType() == GUI_COMMAND_PURCHASE_SCIENCE || b->getName().startsWithNoCase("NonCommand")) return nullptr;
		ZheKeyEntry &e = buttons[name];
		if (!e.name.empty()) return &e;
		e.name = name;
		const UnicodeString text = TheGameText->fetch(b->getTextLabel());
		e.text = withoutLetter(text);
		AsciiString letter = TheHotKeyManager->searchHotKey(text);
		letter.toLower();
		KeySettings::Key own;
		if (letter.isNotEmpty()) own.code = KeySettings::codeOf([&](int c) { return TheKeyboard->getPrintableKey((KeyDefType)c, 0) == (WideChar)(UnsignedByte)letter.getCharAt(0); });
		e.own = KeySettings::keyText(own);
		return &e;
	};
	int number = 0;
	for (CommandSet *set = TheControlBar->friend_getCommandSets(); set; set = set->friend_getNext(), ++number)
	{
		const std::string name = set->getName().str();
		const bool power = name.find("SpecialPowerShortcut") != std::string::npos;
		for (int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
		{
			const CommandButton *b = set->getCommandButton(i);
			ZheKeyEntry *e = b ? add(b) : nullptr;
			if (!e) continue;
			e->armies |= (name.find("America") != std::string::npos || name.find("USA") != std::string::npos ? 1 : 0) | (name.find("China") != std::string::npos ? 2 : 0) | (name.find("GLA") != std::string::npos ? 4 : 0);
			e->power |= power;
			if (e->sets.empty() || e->sets.back() != number) e->sets.push_back(number);
		}
	}
	// Buttons that the engine shows without a set, for example to cancel a building.
	for (const char *name : {"Command_CancelConstruction", "Command_CancelUnitCreate", "Command_StructureExit", "Command_Evacuate"})
		if (const CommandButton *b = TheControlBar->findCommandButton(name)) add(b);
	for (const auto &b : buttons) s_keyList.push_back(b.second);
}

// The main menu goes while its page for the control bar shows the bar in its place.
void showBar(const std::string &text, int side)
{
	static const char *const factions[BarSettings::SIDES] = {"FactionAmerica", "FactionAmericaAirForceGeneral", "FactionAmericaLaserGeneral", "FactionAmericaSuperWeaponGeneral",
		"FactionChina", "FactionChinaNukeGeneral", "FactionChinaTankGeneral", "FactionChinaInfantryGeneral", "FactionGLA", "FactionGLAToxinGeneral", "FactionGLADemolitionGeneral", "FactionGLAStealthGeneral"};
	const BarSettings before = TheHostApp.bar;
	TheHostApp.bar = BarSettings::read(text);
	if (TheHostApp.bar.colors != before.colors) ++s_barColors;
	if (!TheGameLogic->isInShellGame() || !TheShell->top()) return; // the bar of the next match has them
	const PlayerTemplate *general = side >= 0 && side < BarSettings::SIDES ? ThePlayerTemplateStore->findPlayerTemplate(NAMEKEY(factions[side])) : nullptr;
	TheControlBar->showBarInMenu(general);
	TheShell->top()->hide(general != nullptr);
}

bool inMainMenu()
{
	if (!TheShell || TheNetwork || TheGameLogic->isLoadingMap() || (TheGameLogic->isInGame() && !TheGameLogic->isInShellGame())) return false;
	WindowLayout *top = TheShell->top();
	return top && !top->isHidden() && top->getFilename().endsWithNoCase("MainMenu.wnd");
}

void takeInput()
{
	{
		std::lock_guard<std::mutex> lock(s_inputLock);
		if (!s_keyNames.empty()) TheHostApp.keyNames.swap(s_keyNames);
		s_keyNames.clear();
		if (s_keysNew)
		{
			TheHostApp.keys = KeySettings::read(s_keysText);
			TheMetaMap->applyPlayersKeys();
			TheHotKeyManager->reset();
			TheControlBar->markUIDirty();
		}
		s_keysNew = false;
	}
	std::string text; int side = -1; bool changed;
	{ std::lock_guard<std::mutex> lock(s_inputLock); changed = s_barNew; s_barNew = false; text.swap(s_barText); side = s_barSide; }
	if (changed) showBar(text, side);
	std::vector<ZheInput> input;
	{ std::lock_guard<std::mutex> lock(s_inputLock); input.swap(s_input); }
	for (const ZheInput &in : input)
	{
		switch (in.kind)
		{
			case ZHE_MOUSE_MOVE: // only the last of several movements matters
				if (!s_mouseInput.empty() && s_mouseInput.back().kind == ZHE_MOUSE_MOVE) s_mouseInput.back() = in; else s_mouseInput.push_back(in);
				break;
			case ZHE_MOUSE_BUTTON: case ZHE_MOUSE_WHEEL: s_mouseInput.push_back(in); break;
			case ZHE_KEY: s_keyInput.push_back(in); break;
			case ZHE_TEXT: if (GameWindow *w = textField()) TheWindowManager->winSendInputMsg(w, GWM_IME_CHAR, (WindowMsgData)in.code, 0); break;
			case ZHE_FOCUS:
				if (in.down) { TheMouse->regainFocus(); } else { TheMouse->loseFocus(); TheKeyboard->resetKeys(); }
				break;
			case ZHE_SPEED: s_fps = std::max(s_wantedFps, in.code); TheFramePacer->setLogicTimeScaleFps(in.code); TheFramePacer->enableLogicTimeScale(TRUE); break;
			case ZHE_QUIT: TheGameEngine->setQuitting(TRUE); break;
			case ZHE_LOBBY:
				if (GameWindow *button = inMainMenu() ? TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY("MainMenu.wnd:ButtonOnline")) : nullptr)
					TheWindowManager->winSendSystemMsg(TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY("MainMenu.wnd:MainMenuParent")), GBM_SELECTED, (WindowMsgData)button, button->winGetWindowId());
				break;
		}
	}
}

void toRgba(const HostPixels &p, std::vector<uint8_t> &out)
{
	out.resize((size_t)p.width * p.height * 4);
	uint8_t *o = out.data();
	for (unsigned y = 0; y < p.height; ++y)
	{
		const uint8_t *row = &p.data[(size_t)y * p.pitch];
		for (unsigned x = 0; x < p.width; ++x, o += 4)
		{
			uint16_t w = 0;
			switch (p.format)
			{
				case D3DFMT_A8R8G8B8: o[0] = row[x * 4 + 2]; o[1] = row[x * 4 + 1]; o[2] = row[x * 4]; o[3] = row[x * 4 + 3]; break;
				case D3DFMT_X8R8G8B8: o[0] = row[x * 4 + 2]; o[1] = row[x * 4 + 1]; o[2] = row[x * 4]; o[3] = 255; break;
				case D3DFMT_R8G8B8: o[0] = row[x * 3 + 2]; o[1] = row[x * 3 + 1]; o[2] = row[x * 3]; o[3] = 255; break;
				case D3DFMT_A4R4G4B4: memcpy(&w, row + x * 2, 2); o[0] = (w >> 8 & 15) * 17; o[1] = (w >> 4 & 15) * 17; o[2] = (w & 15) * 17; o[3] = (w >> 12) * 17; break;
				case D3DFMT_R5G6B5: memcpy(&w, row + x * 2, 2); o[0] = (w >> 11) * 255 / 31; o[1] = (w >> 5 & 63) * 255 / 63; o[2] = (w & 31) * 255 / 31; o[3] = 255; break;
				default: o[0] = o[1] = o[2] = o[3] = 255; break;
			}
		}
	}
}

void draw2D(const HostDraw2D &d)
{
	std::string file; uint32_t pixels = 0;
	if (d.texture)
	{
		if (const HostPixels *p = Host_Get_Pixels(d.texture))
		{
			pixels = p->id;
			const auto added = s_images.emplace(p->id, SentImage{0, 0});
			SentImage &sent = added.first->second;
			sent.lastUsed = s_frames;
			if (added.second || sent.version != p->version)
			{
				sent.version = p->version;
				ZheUiImage image{p->id, (int)p->width, (int)p->height, {}};
				toRgba(*p, image.rgba);
				s_frame.images.push_back(std::move(image));
			}
		}
		else file = d.texture->Get_Texture_Name().str();
	}
	const int blend = d.blend == HostDraw2D::ADD ? ZHE_UI_ADD : d.blend == HostDraw2D::SOLID ? ZHE_UI_SOLID : ZHE_UI_ALPHA;
	std::vector<ZheUiBatch> &all = s_frame.ui;
	if (all.empty() || all.back().texture != file || all.back().pixels != pixels || all.back().blend != blend || all.back().gray != d.grayscale)
	{
		all.emplace_back();
		all.back().texture = file; all.back().pixels = pixels; all.back().blend = blend; all.back().gray = d.grayscale;
	}
	ZheUiBatch &b = all.back();
	const int32_t first = (int32_t)b.vertices.size();
	const float w = TheDisplay->getWidth() * 0.5f, h = TheDisplay->getHeight() * 0.5f;
	const float half = WW3D::Is_Screen_UV_Biased() ? 0.5f : 0.0f; // the old graphics interface counts pixels from their middle
	for (int i = 0; i < d.vertexCount; ++i)
		b.vertices.push_back({(d.positions[i].X + 1) * w + half, (1 - d.positions[i].Y) * h + half, d.uvs[i].X, d.uvs[i].Y, (uint32_t)d.colors[i]});
	for (int i = 0; i < d.indexCount; ++i) b.indices.push_back(first + d.indices[i]);
}

void readCamera()
{
	ZheCameraView &out = s_frame.camera;
	const CameraClass *camera = TheTacticalView ? static_cast<W3DView *>(TheTacticalView)->get3DCamera() : nullptr;
	out.valid = camera != nullptr;
	if (!camera) return;
	const Matrix3D m = camera->Get_Transform();
	for (int c = 0; c < 4; ++c) { out.transform[c] = m[0][c]; out.transform[4 + c] = m[2][c]; out.transform[8 + c] = -m[1][c]; }
	Vector2 lo, hi;
	camera->Get_View_Plane(lo, hi);
	out.left = lo.X; out.bottom = lo.Y; out.right = hi.X; out.top = hi.Y;
	// The game's view ends above the control bar, the picture covers the whole screen: go on below it at the same scale.
	const int covered = TheTacticalView->getHeight();
	if (covered > 0 && TheDisplay) out.bottom = hi.Y - (hi.Y - lo.Y) * TheDisplay->getHeight() / covered;
}

ObjectID s_firstSpawned = INVALID_ID;

void stepStarts()
{
	static const bool lab = getenv("ZHE_LAB") != nullptr, watch = getenv("ZHE_WATCH") != nullptr; // see zhe_lab.cpp
	if (lab) zheLabStep(); else if (watch) zheWatchStep();
	if (TheGameLogic->isInGame()) zheLooks(TheGameLogic->getFrame(), true); // here and not while drawing: only now do new units find their barrels and flashes
	static const char *spawn = getenv("ZHE_SPAWN"); // for tests, alone only: things that appear in the middle of the view at step 60, name,name
	if (spawn && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && TheGameLogic->getFrame() == 60 && !TheNetwork && !s_firstSpawned)
	{
		Coord3D at = TheTacticalView->getPosition(); at.y -= 130;
		std::string name; float x = at.x - 60;
		for (const char *c = spawn;; ++c)
		{
			if (*c && *c != ',') { name += *c; continue; }
			const ThingTemplate *t = TheThingFactory->findTemplate(name.c_str());
			if (t) { Object *o = TheThingFactory->newObject(t, ThePlayerList->getLocalPlayer()->getDefaultTeam()); Coord3D p; p.set(x, at.y, TheTerrainLogic->getGroundHeight(x, at.y)); if (!s_firstSpawned) s_firstSpawned = o->getID(); o->setPosition(&p); printf("spawned %s at %.0f,%.0f\n", name.c_str(), p.x, p.y); }
			else printf("nothing is called %s\n", name.c_str());
			name.clear(); x += 120;
			if (!*c) break;
		}
	}
}

void frameDrawn()
{
	// The skirmish menu sets its own limit. A match that is behind may take more steps than pictures are wanted.
	TheFramePacer->setFramesPerSecondLimit(TheNetwork && TheNetwork->getBufferedFramesAvailable() > 1 ? 240 : s_fps);
	zheViewDrawn();
	readCamera();
	const bool map = TheTerrainRenderObject && TheTerrainRenderObject->getMap();
	s_frame.map = map ? TheHostApp.mapVersion : 0;
	s_frame.world = map && !TheGlobalData->m_loadScreenRender && TheGameLogic->isInGame() && !TheGameLogic->isLoadingMap();
	const uint32_t step = TheGameLogic->getFrame();
	s_frame.step = s_frame.world && step != s_lastStep;
	if (s_frame.step) s_lastStep = step;
	static const uint32_t loseAt = getenv("ZHE_LOSE") ? (uint32_t)atoi(getenv("ZHE_LOSE")) : 0; // for tests, alone only: this player's army is gone from that step on
	if (loseAt && s_frame.step && step == loseAt && !TheNetwork) ThePlayerList->getLocalPlayer()->killPlayer();
	if (s_frame.step && !TheNetwork) aiMatchCrowd(); // for speed tests
	static const char *spawn = getenv("ZHE_SPAWN");
	// ZHE_WALK=1: the spawned things go 300 to the right, and the real time they need is printed
	static std::map<ObjectID, std::pair<float, uint32_t>> walkers;
	static const bool walk = getenv("ZHE_WALK") != nullptr;
	if (walk && spawn && s_frame.step && !TheNetwork)
	{
		if (step == 62) for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getID() >= s_firstSpawned && s_firstSpawned && o->getAIUpdateInterface())
			{
				Coord3D to = *o->getPosition(); to.x += 300; walkers[o->getID()] = {to.x, timeGetTime()};
				o->getAIUpdateInterface()->aiMoveToPosition(&to, CMD_FROM_PLAYER);
			}
		for (auto w = walkers.begin(); w != walkers.end();)
		{
			const Object *o = TheGameLogic->findObjectByID(w->first);
			if (o && o->getPosition()->x < w->second.first - 30) { ++w; continue; }
			printf("WALK %s needed %.2f s\n", o ? o->getTemplate()->getName().str() : "?", (timeGetTime() - w->second.second) / 1000.0);
			w = walkers.erase(w);
		}
	}
	// For tests, alone only. ZHE_SAVELOAD=step: saves there and loads the save 300 steps later. ZHE_REPLAY=file: plays it from the menu.
	static const uint32_t saveAt = getenv("ZHE_SAVELOAD") ? (uint32_t)atoi(getenv("ZHE_SAVELOAD")) : 0;
	static int saved = 0; static AsciiString saveName;
	if (saveAt && s_frame.step && !TheNetwork)
	{
		if (!saved && step == saveAt)
		{
			const SaveResult r = TheGameState->saveGame("", UnicodeString(L"test"), SAVE_FILE_TYPE_NORMAL);
			saved = 1; saveName = r.filename;
			printf("SAVED code %d, step %u, %d steps a second, checksum %08X\n", (int)r.saveCode, step, getSimulationRate(), TheGameLogic->getCRC(CRC_RECALC)); fflush(stdout);
		}
		else if (saved == 1 && step == saveAt + 300)
		{
			AvailableGameInfo info; info.filename = saveName;
			info.prev = info.next = nullptr;
			TheGameState->getSaveGameInfoFromFile(saveName, &info.saveGameInfo);
			saved = 2;
			const int code = (int)TheGameState->loadGame(info, TRUE);
			printf("LOADED code %d, now step %u, %d steps a second, checksum %08X\n", code, TheGameLogic->getFrame(), getSimulationRate(), TheGameLogic->getCRC(CRC_RECALC)); fflush(stdout);
		}
	}
	zheChecks(step, s_frame.step);
	static const char *replay = getenv("ZHE_REPLAY");
	static bool replaying = false;
	if (replay && s_frames == 60) { TheShell->hideShell(); replaying = TheRecorder->playbackFile(replay); printf("REPLAY %s %s\n", replay, replaying ? "starts" : "cannot be opened"); fflush(stdout); }
	static const char *watched = getenv("ZHE_WATCHED"); // with ZHE_REPLAY: the seat of the player that the observer looks at
	if (replaying && watched && step == 2) TheControlBar->setObserverLookAtPlayer(ThePlayerList->getPlayerFromSlotIndex(atoi(watched)));
	if (replaying && s_frame.step && step % 300 == 0) { printf("REPLAY step %u, %u checksums compared, %s\n", step, TheRecorder->getCRCCompareCount(), TheRecorder->sawCRCMismatch() ? "DIFFERENT" : "all the same"); fflush(stdout); }
	static const bool logSpeed = getenv("ZHE_NET_LOG") != nullptr;
	static uint32_t speedStep = 0, speedPictures = 0, speedTime = 0, speedSync = 0;
	++speedPictures;
	if (logSpeed && timeGetTime() - speedTime >= 5000)
	{
		const uint32_t now = timeGetTime();
		if (speedTime && step > speedStep) printf("SPEED %.1f steps and %.1f pictures a second, animations at %.2f of real time, step %u\n", (step - speedStep) * 1000.0 / (now - speedTime), speedPictures * 1000.0 / (now - speedTime), (WW3D::Get_Sync_Time() - speedSync) / (double)(now - speedTime), step);
		fflush(stdout);
		speedTime = now; speedSync = WW3D::Get_Sync_Time(); speedStep = step; speedPictures = 0;
	}
	s_frame.phase = TheFramePacer->getLogicFramePhase();
	s_frame.typing = textField() != nullptr;
	s_frame.menu = inMainMenu();
	s_frame.barPage = TheHostApp.barPage; TheHostApp.barPage = false;
	s_frame.sunShadows = TheGlobalData->m_useShadowVolumes;
	s_frame.brightness = std::clamp(TheGlobalData->m_displayGamma, 0.6f, 6.0f);
	s_frame.step30 = step;
	s_frame.screenshot.swap(TheHostApp.screenshot);
	s_frame.sounds = TheHostApp.soundsStarted;
	for (auto it = s_images.begin(); it != s_images.end();)
	{
		if (s_frames - it->second.lastUsed < 300) { ++it; continue; }
		s_frame.dropped.push_back(it->first); it = s_images.erase(it);
	}
	++s_frames;
	zheAccountStep();
	if (s_frames >= 60 && s_agreed.map.empty()) zheOfferReturn();
	if (s_frames >= 60 && !s_agreed.map.empty() && !TheGameLogic->isLoadingMap() && !TheGlobalData->m_loadScreenRender)
	{
		const ZheAppOptions::Agreed agreed = std::move(s_agreed);
		s_agreed.map.clear();
		TheShell->hideShell();
		if (!zheStartAgreedMatch(agreed.map, agreed.seat, agreed.people, agreed.computers, agreed.seed, agreed.loss)) fprintf(stderr, "ZHE map not found: %s\n", agreed.map.c_str());
	}
	if (s_frames == 60 && TheAiMatchSettings.map.isNotEmpty())
	{
		TheShell->hideShell();
		if (getenv("ZHE_LAB")) { TheAiMatchSettings.humans = 2; TheAiMatchSettings.players = 0; } // the other player does nothing
		if (getenv("ZHE_WATCH")) TheAiMatchSettings.seed = atoi(getenv("ZHE_SEED") ? getenv("ZHE_SEED") : "1"); // see zhe_lab.cpp
		if (orderAiMatch()) fflush(stdout);
	}
	s_onFrame(s_frame);
	const std::string cursor = s_frame.cursor; // stays until it is changed
	s_frame = ZheAppFrame();
	s_frame.cursor = cursor;
	takeInput();
}
} // namespace

void zheInput(const ZheInput &input)
{
	std::lock_guard<std::mutex> lock(s_inputLock);
	s_input.push_back(input);
}
std::string zheBarText(const std::string &text) { return BarSettings::read(text).text(); }
void zheSetBar(const std::string &text, int side)
{
	std::lock_guard<std::mutex> lock(s_inputLock);
	s_barText = text; s_barSide = side; s_barNew = true;
}
std::string zheKeysText(const std::string &text) { return KeySettings::read(text).text(); }
std::string zheKeyName(int code) { const char *name = KeySettings::codeName(code); return name ? name : ""; }
void zheSetKeys(const std::string &text)
{
	std::lock_guard<std::mutex> lock(s_inputLock);
	s_keysText = text; s_keysNew = true;
}
void zheSetKeyNames(std::vector<std::wstring> names)
{
	std::lock_guard<std::mutex> lock(s_inputLock);
	s_keyNames.swap(names);
}
const std::vector<ZheKeyEntry> &zheKeyList() { return s_keyList; }
unsigned zheBarColors() { return s_barColors * 16 + (TheHostApp.bar.colors.empty() ? 0 : TheHostApp.barSide + 1); } // the frame of the powers at the side has the colour of the bar in sight

// ZHE_STATS=<file with lines "W name">: prints the numbers that the running game holds, for check-stats.py
template<class T> const T *field(const void *of, const FieldParse *table, const char *name)
{
	for (; table && table->token; ++table) if (!strcmp(table->token, name)) return (const T *)((const char *)of + table->offset);
	return nullptr;
}
void printStats(const char *names)
{
	FILE *f = fopen(names, "r"); char kind; char n[200];
	while (f && fscanf(f, " %c %199s", &kind, n) == 2)
	{
		const auto say = [&](const char *what, double v) { printf("STAT %c %s %s %.9g\n", kind, n, what, v); };
		if (kind == 'W')
		{
			const WeaponTemplate *w = TheWeaponStore->findWeaponTemplate(n); if (!w) continue;
			const FieldParse *t = w->getFieldParse();
			for (const char *k : {"PrimaryDamage", "PrimaryDamageRadius", "SecondaryDamage", "SecondaryDamageRadius", "AttackRange", "MinimumAttackRange", "ScatterRadius", "ScatterRadiusVsInfantry", "ShockWaveAmount", "ShockWaveRadius"}) if (const Real *v = field<Real>(w, t, k)) say(k, *v);
			for (const char *k : {"ClipSize", "ContinuousFireOne", "ContinuousFireTwo"}) if (const Int *v = field<Int>(w, t, k)) say(k, *v);
			for (int rate : {30, 60})
			{
				const std::string r = std::to_string(rate);
				for (const char *k : {"ClipReloadTime", "PreAttackDelay"}) if (const auto *v = field<SimulationFrameValue<Int>>(w, t, k)) say((k + r).c_str(), v->atRate(rate));
				if (const auto *v = field<SimulationRateValue<Real>>(w, t, "WeaponSpeed")) say(("WeaponSpeed" + r).c_str(), v->atRate(rate));
				// The two delays follow the reload time of a clip in the class.
				if (const auto *v = field<SimulationFrameValue<Int>>(w, t, "ClipReloadTime")) { say(("DelayMin" + r).c_str(), v[1].atRate(rate)); say(("DelayMax" + r).c_str(), v[2].atRate(rate)); }
			}
			if (const DamageType *v = field<DamageType>(w, t, "DamageType")) printf("STAT W %s DamageType %s\n", n, DamageTypeFlags::getBitNames()[*v]);
		}
		else if (kind == 'A')
		{
			const ArmorTemplate *a = TheArmorStore->findArmorTemplate(n); if (!a) continue;
			for (int i = 0; i < DAMAGE_NUM_TYPES; ++i) say(DamageTypeFlags::getBitNames()[i], a->adjustDamage((DamageType)i, 1000.0f) / 1000.0);
		}
		else if (kind == 'L')
		{
			const LocomotorTemplate *l = ((const LocomotorStore *)TheLocomotorStore)->findLocomotorTemplate(NAMEKEY(n)); if (!l) continue;
			for (int rate : {30, 60})
			{
				const std::string r = std::to_string(rate);
				for (const char *k : {"Speed", "SpeedDamaged", "TurnRate"}) if (const auto *v = field<SimulationRateValue<Real>>(l, l->getFieldParse(), k)) say((k + r).c_str(), v->atRate(rate));
				for (const char *k : {"Acceleration", "Braking"}) if (const auto *v = field<SimulationValue<Real, -2>>(l, l->getFieldParse(), k)) say((k + r).c_str(), v->atRate(rate));
			}
		}
		else if (kind == 'T')
		{
			const ThingTemplate *t = TheThingFactory->findTemplate(n, FALSE); if (!t) continue;
			say("BuildCost", t->friend_getBuildCost()); if (const Real *v = field<Real>(t, t->getFieldParse(), "BuildTime")) say("BuildTime", *v); say("VisionRange", t->friend_calcVisionRange()); say("ShroudClearingRange", t->friend_calcShroudClearingRange());
			for (int i = 0; i < t->getBehaviorModuleInfo().getCount(); ++i)
				if (const ActiveBodyModuleData *b = dynamic_cast<const ActiveBodyModuleData *>(t->getBehaviorModuleInfo().getNthData(i))) { say("MaxHealth", b->m_maxHealth); say("InitialHealth", b->m_initialHealth); }
		}
	}
	if (f) fclose(f);
}

std::string wholeFile(const std::string &name, size_t most = SIZE_MAX)
{
	std::string all; char part[4096];
	if (FILE *f = fopen(name.c_str(), "rb")) { for (size_t n; all.size() < most && (n = fread(part, 1, sizeof part, f)) > 0;) all.append(part, n); fclose(f); }
	return all;
}
bool shadowsChosen(const std::string &userDir) { const std::string s = wholeFile(userDir + "Options.ini"); return s.find("UseShadowVolumes") != std::string::npos || s.find("StaticGameLOD") != std::string::npos; }

// How much detail the player chose in Zero Hour, for what their Coldwake options do not name. Only this, and only values that make sense.
void borrowOptions(const std::string &file)
{
	static const std::string yesNo = "|yes|no|", levels = "|Low|Medium|High|VeryHigh|Custom|";
	static const std::map<std::string, std::string> known = {{"StaticGameLOD", levels}, {"IdealStaticGameLOD", levels}, {"TextureReduction", "|0|1|2|"}, {"MaxParticleCount", ""},
		{"DynamicLOD", yesNo}, {"ExtraAnimations", yesNo}, {"HeatEffects", yesNo}, {"ShowTrees", yesNo}, {"ShowSoftWaterEdge", yesNo}, {"UseCloudMap", yesNo},
		{"UseLightMap", yesNo}, {"UseShadowVolumes", yesNo}, {"UseShadowDecals", yesNo}, {"BuildingOcclusion", yesNo}};
	std::istringstream lines(wholeFile(file));
	for (std::string line; std::getline(lines, line);)
	{
		const auto trimmed = [](const std::string &s) { const size_t a = s.find_first_not_of(" \t\r"); return a == std::string::npos ? std::string() : s.substr(a, s.find_last_not_of(" \t\r") - a + 1); };
		const size_t equals = line.find('=');
		if (equals == std::string::npos) continue;
		const auto option = known.find(trimmed(line.substr(0, equals)));
		const std::string value = trimmed(line.substr(equals + 1));
		if (option == known.end() || value.empty() || value.size() > 8 || value.find('|') != std::string::npos) continue;
		if (option->second.empty())
		{
			if (value.find_first_not_of("0123456789") != std::string::npos || atoi(value.c_str()) < 100 || atoi(value.c_str()) > 5000) continue;
		}
		else if (option->second.find("|" + value + "|") == std::string::npos) continue;
		TheHostApp.borrowedOptions[option->first] = value;
	}
	if (!TheHostApp.borrowedOptions.empty()) printf("APP %zu settings for detail from the player's Zero Hour\n", TheHostApp.borrowedOptions.size());
}

// A player of Generals Online gets the look they know. Its settings are only read.
bool generalsOnlineHasNoShadows()
{
	const char *folder = getenv("LOCALAPPDATA");
	if (!folder) return false;
	const std::string s = wholeFile(std::string(folder) + "/genonline/settings.client.json");
	size_t at = s.find("\"sun_shadows\"");
	if (at == std::string::npos) return false;
	at = s.find_first_not_of(" \t\r\n:", at + 13);
	return at != std::string::npos && s.compare(at, 5, "false") == 0;
}

bool zheRunApp(const ZheAppOptions &o, const std::function<void(ZheAppFrame &)> &onFrame, std::string &error)
{
	s_onFrame = onFrame;
	s_agreed = o.agreed;
	TheHostApp.createNetwork = zheCreateNetwork;
	if (!o.server.empty() && !zheUseServer(o.server, o.room)) fprintf(stderr, "ZHE the server %s was not found, using the local network\n", o.server.c_str());
	if (o.server.empty()) TheHostApp.goOnline = zheGoOnline;
	s_fps = s_wantedFps = o.fps;
	TheHostApp.runsUi = true;
	const char *steps = getenv("ZHE_STEPS");
	TheHostApp.stepsPerSecond = steps && atoi(steps) == 30 ? 30 : 60;
	TheHostApp.createMouse = []() -> Mouse * { return NEW HostMouse; };
	TheHostApp.createKeyboard = []() -> Keyboard * { return NEW HostKeyboard; };
	TheHostApp.viewStarts = zheViewStarts;
	TheHostApp.frameDrawn = frameDrawn; if (getenv("ZHE_LOOK") || getenv("ZHE_SPAWN") || getenv("ZHE_LAB") || getenv("ZHE_WATCH")) TheHostApp.stepStarts = stepStarts;
	TheHostApp.sound = o.sound == 2 ? HostApp::AUDIBLE : o.sound == 1 ? HostApp::SILENT : HostApp::NO_SOUND;
	TheHostRenderer.active = true; TheHostRenderer.width = o.width; TheHostRenderer.height = o.height;
	if (FILE *f = fopen((o.userDir + "mods.cfg").c_str(), "r")) // one archive name in each line that is not to be used
	{
		TheHostApp.skippedArchives = "\n";
		for (int c; (c = fgetc(f)) != EOF;) if (c != '\r') TheHostApp.skippedArchives += (char)tolower(c);
		TheHostApp.skippedArchives += "\n";
		fclose(f);
	}
	if (!o.oldOptions.empty()) borrowOptions(o.oldOptions);
	TheHostApp.ownBar = o.ownBar;
	TheHostApp.bar = BarSettings::read(wholeFile(o.userDir + "bar.cfg"));
	TheHostApp.keys = KeySettings::read(wholeFile(o.userDir + "keys.cfg", KeySettings::LARGEST_TEXT));
	Init_D3D_To_WW3_Conversion(); // normally done when a graphics device starts
#ifndef _WIN32
	{
		// The font library is built in and knows no computer but the one it was built on.
		const std::string conf = o.userDir + "/fonts.conf";
		if (FILE *f = fopen(conf.c_str(), "w"))
		{
			fputs("<?xml version=\"1.0\"?><fontconfig><dir>/System/Library/Fonts</dir><dir>/Library/Fonts</dir><dir>/usr/share/fonts</dir><dir>/usr/local/share/fonts</dir>"
				"<dir>~/Library/Fonts</dir><dir>~/.local/share/fonts</dir><cachedir>~/.cache/fontconfig</cachedir></fontconfig>\n", f);
			fclose(f);
			setenv("FONTCONFIG_FILE", conf.c_str(), 0);
		}
	}
#endif
	TheHostRenderer.draw2D = draw2D;
	std::vector<std::string> args = {"-headless", "-xres", std::to_string(o.width), "-yres", std::to_string(o.height)};
	args.insert(args.end(), o.args.begin(), o.args.end());
	if (!zheStartEngine(o.gameDir, o.baseDir, o.userDir, args, error)) return false;
	if (TheGameLODManager->getStaticLODLevel() == STATIC_GAME_LOD_UNKNOWN) TheGameLODManager->setStaticLODLevel(STATIC_GAME_LOD_VERY_HIGH); // not chosen by the player
	if (!shadowsChosen(o.userDir) && generalsOnlineHasNoShadows()) { TheWritableGlobalData->m_useShadowVolumes = FALSE; printf("APP no sun shadows, as in Generals Online on this computer\n"); }
	TheWritableGlobalData->m_useFpsLimit = TRUE;
	TheFramePacer->enableFramesPerSecondLimit(TRUE);
	TheFramePacer->setFramesPerSecondLimit(s_fps);
	makeKeyList();
	if (getenv("ZHE_STATS")) printStats(getenv("ZHE_STATS"));
	TheGameEngine->execute();
	zheStopRecording();
	return true;
}
