// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"

#include "Common/FramePacer.h"
#include "Common/GlobalData.h"
#include "Common/HostApp.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Recorder.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Mouse.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/TerrainLogic.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/SimulationRules.h"
#include "zhe_replay.h"
#include "zhe_view.h"
#include <algorithm>
#include <cmath>

namespace
{
const double PI2 = 6.283185307179586;
enum { LEFT = 1, RIGHT = 2, MIDDLE = 4, BOX = 8, WORLD = 0, BAR = 1, MINIMAP = 2, POWERS = 100 };
ZhePlayerView s_mine; ZheLook s_now; uint8_t s_buttons = 0; bool s_writing = false;
std::vector<ZhePlayerView> s_views; bool s_follow = true;
const ZhePlayerView *s_followed = nullptr; ZheLook s_shown;
struct Click { double time; int button; float x, y; }; // of the last half second
const uint32_t MOST_LOOKS = 1u << 20;

double timeNow() { return (TheGameLogic->getFrame() + (double)TheFramePacer->getLogicFramePhase()) * 16; }

uint32_t mapNow()
{
	const MapMetaData *map = TheMapCache ? TheMapCache->findMap(TheGlobalData->m_mapName) : nullptr;
	return map ? map->m_CRC : 0;
}

uint32_t seedNow() { return TheGameInfo ? (uint32_t)TheGameInfo->getSeed() : 0; }

bool inside(const char *name, int x, int y)
{
	GameWindow *w = TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(name));
	return w && !w->winIsHidden() && w->winPointInWindow(x, y);
}

uint8_t under(int x, int y)
{
	if (inside("ControlBar.wnd:LeftHUD", x, y)) return MINIMAP;
	return TheWindowManager->getWindowUnderCursor(x, y) ? BAR : WORLD;
}

uint8_t page()
{
	GameWindow *w = TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey("GeneralsExpPoints.wnd:GenExpParent"));
	return w && !w->winIsHidden() ? (uint8_t)POWERS : (uint8_t)TheControlBar->getContext();
}

bool recording() { return TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && TheRecorder->getMode() == RECORDERMODETYPE_RECORD; }

// What is on the screen now, for the time of this picture.
ZheLook lookNow()
{
	ZheLook l; l.time = (uint32_t)std::max(0.0, timeNow());
	const Coord3D at = TheTacticalView->get3DCameraPosition(), dir = TheTacticalView->get3DCameraDirection();
	l.x = at.x; l.y = at.y; l.z = at.z;
	l.round = (float)(atan2(dir.y, dir.x) / PI2); l.up = (float)(asin(std::clamp(dir.z, -1.f, 1.f)) / PI2);
	const MouseIO *m = TheMouse->getMouseStatus();
	l.mouseX = (float)m->pos.x; l.mouseY = (float)m->pos.y;
	l.cursor = (uint8_t)std::max(0, (int)TheMouse->getMouseCursor());
	if (TheInGameUI->isScrolling())
	{
		const Coord2D by = TheInGameUI->getScrollAmount();
		if (by.x || by.y) l.arrow = (uint8_t)((int)(fmod(atan2(by.y, by.x) + PI2, PI2) / (PI2 / 8) + 0.5) % 8);
	}
	l.buttons = (uint8_t)(s_buttons | (TheInGameUI->isSelecting() ? BOX : 0));
	l.page = page();
	return l;
}

bool changed(const ZheLook &a, const ZheLook &b)
{
	return fabs(a.x - b.x) > .03 || fabs(a.y - b.y) > .03 || fabs(a.z - b.z) > .03 || fabs(a.round - b.round) > 1e-5 || fabs(a.up - b.up) > 1e-5
		|| a.mouseX != b.mouseX || a.mouseY != b.mouseY || a.cursor != b.cursor || a.arrow != b.arrow || a.buttons != b.buttons || a.page != b.page;
}
void put(const ZheLook &l) { if (s_mine.looks.size() < MOST_LOOKS && (s_mine.looks.empty() || l.time >= s_mine.looks.back().time)) s_mine.looks.push_back(l); }

const ZhePlayerView *followed()
{
	if (!s_follow || s_views.empty() || !TheRecorder->isPlaybackMode() || !TheGameLogic->isInGame() || TheGameLogic->isLoadingMap()) return nullptr;
	const Player *p = TheControlBar->getObserverLookAtPlayer();
	const int seat = p ? ThePlayerList->getSlotIndex(p->getPlayerIndex()) : -1;
	for (const ZhePlayerView &v : s_views) if (v.seat == seat && v.rate == getSimulationRate() && v.map == mapNow() && v.seed == seedNow()) return &v;
	return nullptr;
}

// For tests, ZHE_VIEW_LOG=file: every picture's camera and mouse, to compare a match with its replay.
void log(const ZheLook &l)
{
	static FILE *f = getenv("ZHE_VIEW_LOG") ? fopen(getenv("ZHE_VIEW_LOG"), "w") : nullptr;
	if (!f || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame()) return;
	fprintf(f, "%.3f %.3f %.3f %.3f %.6f %.6f %.1f %.1f %d %d %d %d\n", timeNow(), l.x, l.y, l.z, l.round, l.up, l.mouseX, l.mouseY, l.cursor, l.buttons, l.page, s_followed != nullptr);
	fflush(f);
}
}

void zheViewDrawn()
{
	if (s_followed) { ZheLook l = lookNow(); l.mouseX = s_shown.mouseX; l.mouseY = s_shown.mouseY; l.cursor = s_shown.cursor; l.buttons = s_shown.buttons; l.page = s_shown.page; log(l); return; }
	if (!recording() || TheGameLogic->isLoadingMap() || TheGlobalData->m_loadScreenRender) return;
	const ZheLook l = lookNow();
	log(l);
	if (!s_writing || (!s_mine.looks.empty() && l.time + 32 < s_mine.looks.back().time)) // a new match, or an older state of it was loaded
	{
		s_mine = ZhePlayerView(); s_writing = true; s_buttons = 0;
		s_mine.rate = getSimulationRate(); s_mine.rules = simulationRules(); s_mine.map = mapNow(); s_mine.seed = seedNow();
		s_mine.seat = std::max(0, (int)ThePlayerList->getSlotIndex(ThePlayerList->getLocalPlayer()->getPlayerIndex()));
		s_mine.width = TheDisplay->getWidth(); s_mine.height = TheDisplay->getHeight();
	}
	if (s_mine.looks.empty()) { put(l); return; }
	const ZheLook &last = s_mine.looks.back();
	if (l.buttons == (last.buttons & (LEFT | RIGHT | MIDDLE | BOX)) && l.time < last.time + s_mine.rate / 10 * 16u) return;
	if (!changed(l, last)) return;
	ZheLook n = l; n.target = l.buttons != last.buttons ? under((int)l.mouseX, (int)l.mouseY) : last.target;
	put(n);
}

void zheViewButton(int button, bool down, int x, int y)
{
	const uint8_t bit = button == 1 ? LEFT : button == 2 ? RIGHT : MIDDLE;
	s_buttons = down ? s_buttons | bit : s_buttons & ~bit;
	if (!s_writing || s_mine.looks.empty() || !recording()) return;
	ZheLook l = lookNow(); l.mouseX = (float)x; l.mouseY = (float)y; l.target = under(x, y);
	put(l);
}

bool zheViewEnd(const std::string &file)
{
	bool good = false;
	if (s_writing && !s_mine.looks.empty())
	{
		ZheBytes b; zheViewWrite(s_mine, b);
		good = zheWriteFile(file, b);
		printf("VIEW %s: %s, %zu records, %zu bytes\n", good ? "written" : "NOT written", file.c_str(), s_mine.looks.size(), b.size()); fflush(stdout);
	}
	else remove(file.c_str()); // one of an earlier match would not belong to this replay
	s_writing = false; s_mine = ZhePlayerView();
	return good;
}

void zheViewsForget() { s_views.clear(); s_followed = nullptr; }
void zheViewFollow(bool on) { s_follow = on; }

bool zheViewAdd(const std::vector<uint8_t> &file)
{
	ZhePlayerView v;
	if (!zheViewRead(file, v) || v.rules != simulationRules()) return false;
	s_followed = nullptr; // may point into the list
	s_views.erase(std::remove_if(s_views.begin(), s_views.end(), [&](const ZhePlayerView &o) { return o.seat == v.seat; }), s_views.end());
	s_views.push_back(std::move(v));
	return true;
}

bool zheViewLoad(const std::string &file)
{
	ZheBytes b;
	if (!zheReadFile(file, 4u << 20, b)) return false;
	const bool good = zheViewAdd(b);
	printf("VIEW %s: %s\n", file.c_str(), good ? "loaded" : "cannot be used"); fflush(stdout);
	return good;
}

void zheViewStarts()
{
	const bool before = s_followed != nullptr;
	s_followed = followed();
	if (!s_followed)
	{
		if (before) TheTacticalView->setUserControlled(true); // goes on from where the player looked
		return;
	}
	const ZheLook l = s_shown = zheViewAt(*s_followed, timeNow());
	const double round = l.round * PI2, up = l.up * PI2;
	const Coord3D at = {l.x, l.y, l.z}, dir = {(Real)(cos(round) * cos(up)), (Real)(sin(round) * cos(up)), (Real)sin(up)};
	// The place in the middle of the picture, for the minimap's frame, for sounds, and for when the free camera takes over.
	Coord3D middle = at;
	if (dir.z < -0.05f) for (int i = 0; i < 4; ++i)
	{
		const Real away = (TheTerrainLogic->getGroundHeight(middle.x, middle.y) - at.z) / dir.z;
		middle.x = at.x + dir.x * away; middle.y = at.y + dir.y * away;
	}
	middle.z = 0;
	TheTacticalView->setUserControlled(false);
	TheTacticalView->setPosition(middle);
	TheTacticalView->setAngle((Real)(round - PI2 / 4));
	TheTacticalView->set3DCameraLookAt(at, dir, 0.0f);
}

void zheViewPointer()
{
	if (!s_followed) return;
	const double now = timeNow(), half = s_followed->rate / 2.0 * 16;
	const float sx = (float)TheDisplay->getWidth() / s_followed->width, sy = (float)TheDisplay->getHeight() / s_followed->height;
	const Int x = (Int)(s_shown.mouseX * sx), y = (Int)(s_shown.mouseY * sy);
	const std::vector<ZheLook> &all = s_followed->looks;
	auto next = std::upper_bound(all.begin(), all.end(), now, [](double t, const ZheLook &l) { return t < l.time; });
	bool box = (s_shown.buttons & BOX) != 0;
	for (auto l = next; l != all.begin();)
	{
		--l;
		const uint8_t before = l == all.begin() ? 0 : (l - 1)->buttons, pressed = l->buttons & ~before;
		if (box && (pressed & LEFT)) // the corner where it began
		{
			const Int x0 = (Int)(l->mouseX * sx), y0 = (Int)(l->mouseY * sy);
			TheDisplay->drawOpenRect(std::min(x0, x), std::min(y0, y), abs(x - x0), abs(y - y0), 1.0f, GameMakeColor(255, 255, 255, 230));
			box = false;
		}
		if (now - l->time < half && (pressed & (LEFT | RIGHT)))
		{
			const float age = (float)((now - l->time) / half), r = 6 + 16 * age;
			const Color c = (pressed & LEFT) ? GameMakeColor(120, 255, 120, (UnsignedByte)(255 * (1 - age))) : GameMakeColor(255, 160, 60, (UnsignedByte)(255 * (1 - age)));
			for (int i = 0; i < 16; ++i)
				TheDisplay->drawLine((Int)(l->mouseX * sx + r * cos(i * PI2 / 16)), (Int)(l->mouseY * sy + r * sin(i * PI2 / 16)), (Int)(l->mouseX * sx + r * cos((i + 1) * PI2 / 16)), (Int)(l->mouseY * sy + r * sin((i + 1) * PI2 / 16)), 2.0f, c);
		}
		if (!box && now - l->time >= half) break;
	}
	const Image *image = s_shown.cursor < Mouse::NUM_MOUSE_CURSORS && !TheMouse->m_cursorInfo[s_shown.cursor].imageName.isEmpty()
		? TheMappedImageCollection->findImageByName(TheMouse->m_cursorInfo[s_shown.cursor].imageName) : nullptr;
	if (image)
	{
		const ICoord2D spot = TheMouse->m_cursorInfo[s_shown.cursor].hotSpotPosition;
		TheDisplay->drawImage(image, x - spot.x, y - spot.y, x - spot.x + image->getImageWidth(), y - spot.y + image->getImageHeight());
		return;
	}
	for (int i = 0; i < 17; ++i) // an arrow
	{
		const Int wide = i < 12 ? i : (17 - i) * 2 - 1;
		TheDisplay->drawFillRect(x, y + i, wide + 2, 1, GameMakeColor(0, 0, 0, 255));
		if (wide > 1) TheDisplay->drawFillRect(x + 1, y + i, wide, 1, GameMakeColor(255, 230, 90, 255));
	}
}
