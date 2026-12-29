// SPDX-License-Identifier: GPL-3.0-or-later
// For pictures, alone only: brings something rarely seen before the camera. ZHE_LOOK is a list of commands, done one after the other:
//   wait=steps
//   look=name        at the first thing whose template has this in its name
//   break=name       destroys all such things and looks at the last one (break=Dam: the water of CHI03, GLA01 and USA06 comes)
//   put=template     one of the player's own on open ground, where the view goes (put=AmericaTankMicrowave: hot air)
//   crush            a tank drives over a tree
//   clear=template   a building stands where the most trees and props were
//   place=template   the player is choosing a place for a building, beside another one
//   gray=steps  color=steps          black and white, and back
//   blur=in|out|jump[,bright]        jump: to the other side of the map
//   say=steps        prints every step what the picture is changed by, for so long
#include "PreRTS.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/TerrainVisual.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/Module/W3DTreeDraw.h"
#include "W3DDevice/GameClient/Scenery.h"

#include "zhe_api.h"
#include "zhe_checks.h"
#include "zhe_app.h"
#include <sstream>

namespace
{
Object *put(const char *name, Coord3D at)
{
	const ThingTemplate *t = TheThingFactory->findTemplate(name);
	if (!t) return nullptr;
	Object *o = TheThingFactory->newObject(t, ThePlayerList->getLocalPlayer()->getDefaultTeam());
	at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
	o->setPosition(&at);
	return o;
}
Coord3D beside(Coord3D at, Real x) { at.x += x; return at; }
void look(const Coord3D &at) { TheTacticalView->setUserControlled(false); TheTacticalView->lookAt(&at); }

bool run(const std::string &name, const std::string &value)
{
	const auto &pieces = TheScenery.pieces();
	if (name == "look" || name == "break")
	{
		Coord3D at; bool found = false;
		for (Object *o = TheGameLogic->getFirstObject(), *next; o; o = next)
		{
			next = o->getNextObject();
			if (o->isKindOf(KINDOF_WAVEGUIDE) || // it makes the wave, and must live
				 strstr(o->getTemplate()->getName().str(), value.c_str()) == nullptr || (found && name == "look")) continue;
			at = *o->getPosition(); found = true;
			if (name == "break")
			{
				o->getBodyModule()->setIndestructible(FALSE); // USA06 protects its dam until late in the mission
				o->kill();
			}
		}
		if (found) look(at);
		return found;
	}
	if (name == "put")
	{
		// The nearest place in the middle direction of the map with nothing else within 100
		Region3D e; TheTerrainLogic->getExtent(&e);
		Coord3D at = TheTacticalView->getPosition(), way; way.x = (e.lo.x + e.hi.x) / 2 - at.x; way.y = (e.lo.y + e.hi.y) / 2 - at.y;
		const Real length = sqrtf(way.x * way.x + way.y * way.y);
		for (int i = 0; i < 20 && length > 1; ++i)
		{
			bool open = !TheTerrainLogic->isUnderwater(at.x, at.y);
			for (Object *o = TheGameLogic->getFirstObject(); o && open; o = o->getNextObject()) open = sqr(o->getPosition()->x - at.x) + sqr(o->getPosition()->y - at.y) > sqr(100.0f);
			if (open) break;
			at.x += way.x / length * 40; at.y += way.y / length * 40;
		}
		look(at);
		return put(value.c_str(), at) != nullptr;
	}
	if (name == "crush")
	{
		Region3D e; TheTerrainLogic->getExtent(&e);
		const Real x = (e.lo.x + e.hi.x) / 2, y = (e.lo.y + e.hi.y) / 2;
		const Scenery::Piece *best = nullptr; Real nearest = 1e18f;
		for (const auto &p : pieces)
		{
			const Real d = sqr(p.location.x - x) + sqr(p.location.y - y);
			if (!p.tree || !p.tree->m_doTopple || p.state != Scenery::Piece::UPRIGHT || d > nearest || TheTerrainLogic->isUnderwater(p.location.x, p.location.y)) continue;
			best = &p; nearest = d;
		}
		if (!best) return false;
		const Coord3D tree = best->location, to = beside(tree, 80);
		Object *tank = put("AmericaTankPaladin", beside(tree, -60));
		if (!tank) return false;
		tank->getAI()->aiMoveToPosition(&to, CMD_FROM_PLAYER);
		look(tree);
		return true;
	}
	if (name == "clear")
	{
		const ThingTemplate *t = TheThingFactory->findTemplate(value.c_str());
		Coord3D at; int most = 0;
		for (const auto &p : pieces)
		{
			int n = 0;
			for (const auto &q : pieces) n += sqr(p.location.x - q.location.x) + sqr(p.location.y - q.location.y) < sqr(40.0f);
			if (n > most) { most = n; at = p.location; }
		}
		if (!t || !most) return false;
		TheTerrainVisual->removeTreesAndPropsForConstruction(&at, t->getTemplateGeometryInfo(), 0);
		put(value.c_str(), at);
		look(at);
		return true;
	}
	if (name == "place")
	{
		const Coord3D at = TheTacticalView->getPosition();
		Object *dozer = put("AmericaVehicleDozer", beside(at, -60));
		if (!dozer || !put(value.c_str(), beside(at, 60))) return false;
		TheInGameUI->placeBuildAvailable(TheThingFactory->findTemplate(value.c_str()), dozer->getDrawable());
		return true;
	}
	if (name == "gray") { TheTacticalView->setViewFilterMode(FM_VIEW_BW_BLACK_AND_WHITE); TheTacticalView->setViewFilter(FT_VIEW_BW_FILTER); TheTacticalView->setFadeParameters(atoi(value.c_str()), 1); return true; }
	if (name == "color") { TheTacticalView->setFadeParameters(atoi(value.c_str()), -1); return true; }
	if (name == "blur")
	{
		const bool bright = value.find("bright") != std::string::npos;
		Region3D e; TheTerrainLogic->getExtent(&e);
		Coord3D to = TheTacticalView->getPosition(); to.x = e.lo.x + e.hi.x - to.x; to.y = e.lo.y + e.hi.y - to.y;
		TheTacticalView->setViewFilter(FT_VIEW_MOTION_BLUR_FILTER);
		TheTacticalView->setViewFilterMode(value[0] == 'i' ? bright ? FM_VIEW_MB_IN_SATURATE : FM_VIEW_MB_IN_ALPHA : value[0] == 'o' ? bright ? FM_VIEW_MB_OUT_SATURATE : FM_VIEW_MB_OUT_ALPHA
			: bright ? FM_VIEW_MB_IN_AND_OUT_SATURATE : FM_VIEW_MB_IN_AND_OUT_ALPHA);
		TheTacticalView->setViewFilterPos(&to);
		return true;
	}
	return name == "wait" || name == "say";
}
} // namespace

void zheLooks(uint32_t step, bool newStep)
{
	static const char *wanted = getenv("ZHE_LOOK");
	if (!wanted || !newStep || TheNetwork || TheGameLogic->isInShellGame() || TheGameLogic->isLoadingMap() || step < 30) return;
	static std::istringstream commands(wanted);
	static uint32_t due = 0, sayUntil = 0;
	if (step < sayUntil)
	{
		ZheScreen s; zheScreen(s); ZheMovingWater w; const bool water = zheMovingWater(w); const Coord3D &at = TheTacticalView->getPosition();
		ZheSnow snow; const bool snows = zheSnow(snow); int fallen = 0, haze = 0;
		for (const auto &p : TheScenery.pieces()) fallen += p.state != Scenery::Piece::UPRIGHT;
		for (ParticleSystem *p : TheParticleSystemManager->getAllParticleSystems()) if (p && p->isUsingSmudge()) haze += p->getParticleCount();
		printf("LOOK step %u gray %.3f blur %d%s scene %u view %.0f,%.0f water %s snow %.2f trees gone %d bibs %d haze %d map %s\n", step, s.gray, s.blur, s.blurAdds ? " bright" : "", s.blurScene, at.x, at.y,
			!water ? "none" : w.moving ? w.shows ? "moves, seen" : "moves" : w.shows ? "rests, seen" : "rests", snows ? zheSnowTime() : -1, fallen, (int)TheBibs.size(), haze, TheGlobalData->m_mapName.str());
	}
	std::string word;
	while (step >= due && commands >> word)
	{
		const size_t eq = word.find('='); const std::string name = word.substr(0, eq), value = eq == std::string::npos ? "" : word.substr(eq + 1);
		printf("LOOK step %u: %s%s\n", step, word.c_str(), run(name, value) ? "" : " FAILED");
		if (name == "wait") due = step + atoi(value.c_str());
		if (name == "say") sayUntil = step + atoi(value.c_str());
	}
	fflush(stdout);
}
