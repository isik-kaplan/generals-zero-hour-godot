// SPDX-License-Identifier: GPL-3.0-or-later
// For tests: plays small scenes on flat ground as fast as the computer can and prints what happens, in seconds of the game.
// check-play.py writes the scenes and compares 30 with 60 steps a second.
// ZHE_LAB_ZOOM=0.4: closer, with ZHE_LAB_SLOW.
// ZHE_LAB_SLOW=1: at normal speed, with the camera on the scene and without fog, to look at it in the game.
// ZHE_LAB=<file> with lines:
//   scene <name> <seconds> <repeats>
//   put <id> <template> me|foe|none <x> <y> <degrees> [endless] [ws=<weapon set condition>] [slot=0..2] [noattack] [hold] [vet=0..3] [health=0..1] [up=<upgrade>] [track]
//   at <seconds> <id> <verb> [arguments]      an id may also be the name of a template: the newest thing of that kind
#include "PreRTS.h"
#include "zhe_app.h"

#include "Common/BuildAssistant.h"
#include "Common/GameCommon.h"
#include "Common/HostApp.h"
#include "Common/MessageStream.h"
#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RandomValue.h"
#include "Common/Science.h"
#include "Common/ScoreKeeper.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/ControlBar.h"
#include "GameClient/GameClient.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/View.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/AI.h"
#include "GameLogic/Damage.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/VictoryConditions.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/DozerAIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"

#include "WW3D2/ww3d.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <map>
#include <sstream>

namespace
{
typedef std::vector<std::string> Words;
struct Order { float time; Words words; };
struct Scene { std::string name; float seconds = 10; int repeats = 1; std::vector<Words> puts; std::vector<Order> orders; };
struct Seen { std::string name; float health = -1; unsigned status = 0; unsigned shot = 0; int team = -1; int xp = 0; bool dead = false, track = false, endless = false, tilt = false; };
std::vector<Scene> s_scenes;
size_t s_scene = 0; int s_repeat = 0; unsigned s_begin = 0, s_pause = 0; size_t s_order = 0;
bool s_running = false, s_ready = false;
Coord3D s_middle;
Player *s_me = nullptr, *s_foe = nullptr;
std::map<std::string, ObjectID> s_ids;
std::map<ObjectID, Seen> s_seen;
std::vector<const UpgradeTemplate *> s_upgrades;
unsigned s_money = 0; ObjectID s_oldest = INVALID_ID;

} // namespace
#include "zhe_scenes.inl"
namespace
{
float now() { return (TheGameLogic->getFrame() - s_begin) / (float)getSimulationRate(); }
Object *find(const std::string &id)
{
	if (id[0] == '@') return ofTheMap(id.substr(1));
	if (auto i = s_ids.find(id); i != s_ids.end()) return TheGameLogic->findObjectByID(i->second);
	Object *best = nullptr;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o->getID() >= s_oldest && id == o->getTemplate()->getName().str() && !o->isEffectivelyDead() && (!best || o->getID() > best->getID())) best = o;
	return best;
}
Coord3D place(float x, float y) { Coord3D p; p.set(s_middle.x + x, s_middle.y + y, 0); p.z = TheTerrainLogic->getGroundHeight(p.x, p.y); return p; }

bool order(const Words &w) // id verb ...
{
	Object *o = find(w[0]); const std::string &verb = w[1];
	const auto text = [&](size_t i) { return i < w.size() ? w[i].c_str() : ""; };
	const auto value = [&](size_t i) { return (float)atof(text(i)); };
	if (verb == "money") { s_me->getMoney()->deposit((int)value(2), FALSE); return true; }
	if (verb == "science") return s_me->grantScience(TheScienceStore->getScienceFromInternalName(text(2)));
	if (verb == "research") // the player's upgrade is there at once
	{
		const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade(text(2)); if (!u) return false;
		s_me->addUpgrade(u, UPGRADE_STATUS_COMPLETE); s_upgrades.push_back(u); return true;
	}
	if (const int done = more(w, o); done >= 0) return done;
	if (!o) return false;
	AIUpdateInterface *ai = o->getAIUpdateInterface();
	Object *other = w.size() > 2 ? find(w[2]) : nullptr;
	if (verb == "kill") { o->kill(); return true; }
	if (verb == "sell") { TheBuildAssistant->sellObject(o); return true; }
	if (verb == "hurt") // amount, kind of damage
	{
		DamageInfo d; d.in.m_amount = value(2); d.in.m_damageType = w.size() > 3 ? (DamageType)DamageTypeFlags::getSingleBitFromName(text(3)) : DAMAGE_UNRESISTABLE; d.in.m_deathType = DEATH_NORMAL; d.in.m_sourceID = INVALID_ID;
		o->attemptDamage(&d); return true;
	}
	if (verb == "power") // name, and nothing, a place or a thing
	{
		const SpecialPowerTemplate *t = TheSpecialPowerStore->findSpecialPowerTemplate(text(2)); if (!t || !o->getSpecialPowerModule(t)) return false;
		printf("LAB E %.4f power %s ready %d\n", now(), text(2), o->getSpecialPowerModule(t)->isReady());
		if (w.size() == 3) o->doSpecialPower(t, 0, FALSE);
		else if (w.size() == 4) { other = find(w[3]); if (!other) return false; o->doSpecialPowerAtObject(t, other, 0, FALSE); }
		else { const Coord3D p = place(value(3), value(4)); o->doSpecialPowerAtLocation(t, &p, INVALID_ANGLE, 0, FALSE); }
		return true;
	}
	if (verb == "readyin") // name, seconds: the special power charges up by then, with everything that shows it
	{
		const SpecialPowerTemplate *t = TheSpecialPowerStore->findSpecialPowerTemplate(text(2)); if (!t || !o->getSpecialPowerModule(t)) return false;
		o->getSpecialPowerModule(t)->setReadyFrame(TheGameLogic->getFrame() + (UnsignedInt)(value(3) * LOGICFRAMES_PER_SECOND)); return true;
	}
	if (verb == "charge") // how full a special power is
	{
		const SpecialPowerTemplate *t = TheSpecialPowerStore->findSpecialPowerTemplate(text(2)); if (!t || !o->getSpecialPowerModule(t)) return false;
		printf("LAB E %.4f charge %s %.4f\n", now(), text(2), o->getSpecialPowerModule(t)->getPercentReady()); return true;
	}
	if (verb == "spawn") // a finished aircraft or vehicle comes out of a building; ws=<condition>
	{
		ProductionUpdateInterface *p = o->getProductionUpdateInterface(); const ThingTemplate *t = TheThingFactory->findTemplate(text(2)); if (!p || !t) return false;
		Object *n = TheThingFactory->newObject(t, o->getControllingPlayer()->getDefaultTeam()); n->setProducer(o);
		if (o->getObjectExitInterface()) { const ExitDoorType d = o->getObjectExitInterface()->reserveDoorForExit(t, n); if (d == DOOR_NONE_AVAILABLE) return false; o->getObjectExitInterface()->exitObjectViaDoor(n, d); }
		for (size_t i = 3; i < w.size(); ++i) if (w[i].rfind("ws=", 0) == 0) n->setWeaponSetFlag((WeaponSetType)WeaponSetFlags::getSingleBitFromName(w[i].c_str() + 3));
		return true;
	}
	if (verb == "train") { ProductionUpdateInterface *p = o->getProductionUpdateInterface(); const ThingTemplate *t = TheThingFactory->findTemplate(text(2)); return p && t && p->queueCreateUnit(t, p->requestUniqueUnitID()); }
	if (verb == "upgrade") { ProductionUpdateInterface *p = o->getProductionUpdateInterface(); const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade(text(2)); if (u && u->getUpgradeType() == UPGRADE_TYPE_PLAYER) s_upgrades.push_back(u); return p && u && p->queueUpgrade(u); }
	if (verb == "button") // name, and nothing, a place or a thing
	{
		const CommandButton *b = TheControlBar->findCommandButton(text(2)); if (!b) return false;
		if (w.size() == 3) o->doCommandButton(b, CMD_FROM_PLAYER);
		else if (w.size() == 4) { other = find(w[3]); if (!other) return false; o->doCommandButtonAtObject(b, other, CMD_FROM_PLAYER); }
		else { const Coord3D p = place(value(3), value(4)); o->doCommandButtonAtPosition(b, &p, CMD_FROM_PLAYER); }
		return true;
	}
	if (!ai) return false;
	const Coord3D to = place(value(2), value(3));
	if (verb == "move") ai->aiMoveToPosition(&to, CMD_FROM_PLAYER);
	else if (verb == "amove") ai->aiAttackMoveToPosition(&to, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER);
	else if (verb == "guard") ai->aiGuardPosition(&to, w.size() > 4 && w[4] == "stay" ? GUARDMODE_GUARD_WITHOUT_PURSUIT : w.size() > 4 && w[4] == "air" ? GUARDMODE_GUARD_FLYING_UNITS_ONLY : GUARDMODE_NORMAL, CMD_FROM_PLAYER);
	else if (verb == "ground") ai->aiAttackPosition(&to, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER);
	else if (verb == "stop") ai->aiIdle(CMD_FROM_PLAYER);
	else if (verb == "hack") ai->aiHackInternet(CMD_FROM_PLAYER);
	else if (verb == "build") { const ThingTemplate *t = TheThingFactory->findTemplate(text(2)); const Coord3D p = place(value(3), value(4)); return t && ai->getDozerAIInterface() && ai->getDozerAIInterface()->construct(t, &p, 0, s_me, FALSE); }
	else if (!other) return false;
	else if (verb == "guardobj") ai->aiGuardObject(other, GUARDMODE_NORMAL, CMD_FROM_PLAYER);
	else if (verb == "attack") ai->aiAttackObject(other, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER);
	else if (verb == "force") ai->aiForceAttackObject(other, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER);
	else if (verb == "dock") ai->aiDock(other, CMD_FROM_PLAYER);
	else if (verb == "enter") ai->aiEnter(other, CMD_FROM_PLAYER);
	else if (verb == "repair") ai->aiRepair(other, CMD_FROM_PLAYER);
	else if (verb == "getrepaired") ai->aiGetRepaired(other, CMD_FROM_PLAYER);
	else if (verb == "gethealed") ai->aiGetHealed(other, CMD_FROM_PLAYER);
	else return false;
	return true;
}

void readScenes(const char *file)
{
	std::ifstream f(file);
	for (std::string line; std::getline(f, line);)
	{
		std::istringstream in(line); Words w; for (std::string s; in >> s;) w.push_back(s);
		if (w.empty() || w[0][0] == '#') continue;
		if (w[0] == "scene" && w.size() >= 4) { Scene s; s.name = w[1]; s.seconds = (float)atof(w[2].c_str()); s.repeats = atoi(w[3].c_str()); s_scenes.push_back(s); }
		else if (w[0] == "put" && w.size() >= 7 && !s_scenes.empty()) s_scenes.back().puts.push_back(w);
		else if (w[0] == "at" && w.size() >= 4 && !s_scenes.empty()) s_scenes.back().orders.push_back({(float)atof(w[1].c_str()), Words(w.begin() + 2, w.end())});
		else printf("LAB cannot read: %s\n", line.c_str());
	}
}

// Empties the map except for bridges and what belongs to nobody's fight, and looks for the largest flat place.
bool prepare()
{
	s_me = ThePlayerList->getLocalPlayer();
	for (int i = 0; i < ThePlayerList->getPlayerCount(); ++i) { Player *p = ThePlayerList->getNthPlayer(i); if (p != s_me && s_me->getRelationship(p->getDefaultTeam()) == ENEMIES) s_foe = p; }
	if (!s_foe) { printf("LAB there is no enemy\n"); return false; }
	std::vector<Coord3D> bases;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o->isKindOf(KINDOF_COMMANDCENTER)) bases.push_back(*o->getPosition());
		else if (!o->isKindOf(KINDOF_BRIDGE) && !o->isKindOf(KINDOF_BRIDGE_TOWER)) TheGameLogic->destroyObject(o);
	Region3D all; TheTerrainLogic->getExtent(&all);
	for (float half = 700; half >= 300; half -= 50)
	{
		const float high = half * 0.5f;
		for (float y = all.lo.y + high + 60; y < all.hi.y - high - 60; y += 40) for (float x = all.lo.x + half + 60; x < all.hi.x - half - 60; x += 40)
		{
			const float h = TheTerrainLogic->getGroundHeight(x, y); bool good = true;
			for (const Coord3D &b : bases) if (fabsf(b.x - x) < half + 250 && fabsf(b.y - y) < high + 250) good = false;
			for (float dy = -high; good && dy <= high; dy += 20) for (float dx = -half; good && dx <= half; dx += 20) good = fabsf(TheTerrainLogic->getGroundHeight(x + dx, y + dy) - h) < 1.5f && !TheTerrainLogic->isUnderwater(x + dx, y + dy);
			if (!good) continue;
			s_middle.set(x, y, h);
			printf("LAB place %.0f,%.0f half %.0f x %.0f, me %s foe %s, %d steps a second\n", x, y, half, high, s_me->getPlayerTemplate()->getName().str(), s_foe->getPlayerTemplate()->getName().str(), getSimulationRate());
			return true;
		}
	}
	printf("LAB no flat place on this map\n");
	return false;
}

void begin(const Scene &s)
{
	InitRandom(1000 + s_repeat);
	for (int i = 0; i < s_repeat * 7; ++i) GameLogicRandomValue(0, 1); // the low bits of its numbers follow the count of draws, not the seed
	s_begin = TheGameLogic->getFrame(); s_order = 0; s_ids.clear(); s_seen.clear(); s_running = true;
	s_me->getMoney()->setStartingCash(100000); s_money = 100000;
	s_oldest = INVALID_ID;
	printf("LAB scene %s repeat %d rate %d\n", s.name.c_str(), s_repeat, getSimulationRate());
	if (getenv("ZHE_LAB_SLOW")) { fflush(stdout); ThePartitionManager->revealMapForPlayerPermanently(s_me->getPlayerIndex()); TheTacticalView->lookAt(&s_middle); if (getenv("ZHE_LAB_ZOOM")) TheTacticalView->setZoom((Real)atof(getenv("ZHE_LAB_ZOOM"))); } // to be looked at
	for (const Words &w : s.puts)
	{
		const ThingTemplate *t = TheThingFactory->findTemplate(w[2].c_str(), FALSE);
		if (!t) { printf("LAB nothing is called %s\n", w[2].c_str()); continue; }
		Player *owner = w[3] == "me" ? s_me : w[3] == "foe" ? s_foe : ThePlayerList->getNeutralPlayer();
		Object *o = TheThingFactory->newObject(t, owner->getDefaultTeam());
		if (s_oldest == INVALID_ID) s_oldest = o->getID();
		const Coord3D p = place((float)atof(w[4].c_str()), (float)atof(w[5].c_str()));
		o->setOrientation((float)atof(w[6].c_str()) * PI / 180); o->setPosition(&p);
		s_ids[w[1]] = o->getID(); Seen &seen = s_seen[o->getID()]; seen.name = w[1];
		Words flags(w.begin() + 7, w.end()); std::stable_partition(flags.begin(), flags.end(), [](const std::string &f) { return f.rfind("slot=", 0) != 0; }); // changing the weapons ends a lock
		for (size_t i = 0; i < flags.size(); ++i)
		{
			const std::string v = flags[i].substr(std::min(flags[i].size(), flags[i].find('=') + 1));
			if (flags[i] == "noattack") o->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_ATTACK));
			else if (flags[i] == "track") seen.track = true;
			else if (flags[i] == "tilt") seen.tilt = true; // how the drawn body leans, step by step
			else if (flags[i] == "endless") { seen.endless = true; o->getBodyModule()->setMaxHealth(1000000, FULLY_HEAL); } // gets its health back after each step
			else if (flags[i].rfind("ws=", 0) == 0) { const int f = WeaponSetFlags::getSingleBitFromName(v.c_str()); if (f >= 0) o->setWeaponSetFlag((WeaponSetType)f); else printf("LAB no weapon set %s\n", v.c_str()); }
			else if (flags[i].rfind("slot=", 0) == 0) o->setWeaponLock((WeaponSlotType)atoi(v.c_str()), LOCKED_PERMANENTLY);
			else if (flags[i] == "hold") { if (o->getAIUpdateInterface()) o->getAIUpdateInterface()->setAttitude(ATTITUDE_SLEEP); }
			else if (flags[i].rfind("vet=", 0) == 0) o->getExperienceTracker()->setVeterancyLevel((VeterancyLevel)atoi(v.c_str()), FALSE);
			else if (flags[i].rfind("health=", 0) == 0) o->getBodyModule()->setInitialHealth((int)(atof(v.c_str()) * 100));
			else if (flags[i].rfind("up=", 0) == 0) { if (const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade(v.c_str())) o->giveUpgrade(u); else printf("LAB no upgrade %s\n", v.c_str()); }
			else printf("LAB cannot read %s\n", flags[i].c_str());
		}
		if (o->isKindOf(KINDOF_STRUCTURE)) 
		{
			for (BehaviorModule **m = o->getBehaviorModules(); *m; ++m) if (CreateModuleInterface *c = (*m)->getCreate()) c->onBuildComplete();
			owner->onStructureConstructionComplete(nullptr, o, FALSE);
		}
		seen.health = o->getBodyModule()->getHealth();
	}
}

void look()
{
	const float t = now(); const int rate = getSimulationRate();
	const unsigned step = TheGameLogic->getFrame() - s_begin;
	if (const unsigned m = s_me->getMoney()->countMoney(); m != s_money) { printf("LAB E %.4f money %d\n", t, (int)(m - s_money)); s_money = m; }
	if (!getenv("ZHE_LAB_SLOW")) { WW3D::Update_Logic_Frame_Time(1000.0f / rate); WW3D::Sync(true); } // nothing is drawn, so the clock of the drawing is moved by hand
	std::map<ObjectID, bool> there;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (s_oldest == INVALID_ID || o->getID() < s_oldest) continue;
		there[o->getID()] = true;
		auto known = s_seen.find(o->getID());
		if (known == s_seen.end())
		{
			Seen n; n.name = std::string("+") + o->getTemplate()->getName().str(); n.health = o->getBodyModule() ? o->getBodyModule()->getHealth() : 0;
			known = s_seen.emplace(o->getID(), n).first;
			printf("LAB E %.4f new %s %.1f %.1f\n", t, n.name.c_str(), o->getPosition()->x - s_middle.x, o->getPosition()->y - s_middle.y);
		}
		Seen &s = known->second;
		const auto where = [&]() { if (s.track && step % (rate / 5) == 0)
			printf("LAB P %.2f %s %.2f %.2f %.2f %.1f\n", t, s.name.c_str(), o->getPosition()->x - s_middle.x, o->getPosition()->y - s_middle.y, o->getPosition()->z - s_middle.z, o->getOrientation() * 180 / PI); };
		if (s.tilt && o->getDrawable())
		{
			Matrix3D m(true); o->getDrawable()->applyPhysicsXform(&m);
			if (TheGameLogic->getFrame() % (rate / 30) == rate / 30 - 1u) printf("LAB T %.3f %s %.5f %.5f %.4f\n", t, s.name.c_str(), asinf(-m[2][0]), asinf(m[2][1]), m[2][3]);
		}
		if (s.dead) { where(); continue; }
		const float health = o->isEffectivelyDead() || !o->getBodyModule() ? 0 : o->getBodyModule()->getHealth();
		if (health != s.health && !o->isKindOf(KINDOF_PROJECTILE))
		{
			const DamageInfo *d = o->getBodyModule() ? o->getBodyModule()->getLastDamageInfo() : nullptr;
			Object *from = d ? TheGameLogic->findObjectByID(d->in.m_sourceID) : nullptr;
			const float away = from ? sqrtf(sqr(from->getPosition()->x - o->getPosition()->x) + sqr(from->getPosition()->y - o->getPosition()->y)) : 0;
			printf("LAB E %.4f health %s %.3f %.3f %s %.0f\n", t, s.name.c_str(), health - s.health, health, health < s.health && d ? DamageTypeFlags::getBitNames()[d->in.m_damageType] : "-", away);
			s.health = health;
			if (s.endless && health > 0) { o->getBodyModule()->setInitialHealth(100); s.health = o->getBodyModule()->getHealth(); }
		}
		if (o->isEffectivelyDead()) { s.dead = true; printf("LAB E %.4f dead %s\n", t, s.name.c_str()); continue; }
		const ObjectStatusMaskType st = o->getStatusBits(); unsigned status = 0;
		if (st.test(OBJECT_STATUS_STEALTHED)) status |= 1; if (st.test(OBJECT_STATUS_DETECTED)) status |= 2; if (st.test(OBJECT_STATUS_UNDER_CONSTRUCTION)) status |= 4;
		if (o->isDisabled()) status |= 8; if (o->getContainedBy()) status |= 16;
		if (const ExperienceTracker *e = o->getExperienceTracker()) if (const int xp = e->getCurrentExperience(); xp != s.xp) { printf("LAB E %.4f xp %s %d\n", t, s.name.c_str(), xp); s.xp = xp; }
		if (status != s.status) { printf("LAB E %.4f status %s %s%s%s%s%s.\n", t, s.name.c_str(), status & 1 ? "hidden," : "", status & 2 ? "detected," : "", status & 4 ? "unfinished," : "", status & 8 ? "disabled," : "", status & 16 ? "inside," : ""); s.status = status; }
		const int team = o->getControllingPlayer() ? o->getControllingPlayer()->getPlayerIndex() : -1;
		if (team != s.team) { if (s.team >= 0) printf("LAB E %.4f owner %s %s\n", t, s.name.c_str(), o->getControllingPlayer() == s_me ? "me" : "other"); s.team = team; }
		unsigned shot = 0; const char *with = "";
		for (int i = 0; i < WEAPONSLOT_COUNT; ++i) if (const Weapon *w = o->getWeaponInWeaponSlot((WeaponSlotType)i)) if (w->getLastShotFrame() > shot) { shot = w->getLastShotFrame(); with = w->getName().str(); }
		if (shot != s.shot) { if (shot >= s_begin) printf("LAB E %.4f shot %s %s\n", t, s.name.c_str(), with); s.shot = shot; }
		where();
	}
	for (auto &s : s_seen) if (!s.second.dead && !there.count(s.first)) { s.second.dead = true; printf("LAB E %.4f gone %s\n", t, s.second.name.c_str()); }
}

void end()
{
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject()) if (s_oldest != INVALID_ID && o->getID() >= s_oldest) TheGameLogic->destroyObject(o);
	for (const UpgradeTemplate *u : s_upgrades) s_me->removeUpgrade(u);
	s_upgrades.clear(); s_running = false; s_pause = TheGameLogic->getFrame() + getSimulationRate();
	if (++s_repeat >= s_scenes[s_scene].repeats) { s_repeat = 0; ++s_scene; }
}

void step()
{
	const unsigned frame = TheGameLogic->getFrame();
	if (!s_ready) { if (frame < 10) return; if (!prepare()) { fflush(stdout); _Exit(1); } s_ready = true; s_pause = frame + 10; return; }
	if (s_running)
	{
		look();
		const Scene &s = s_scenes[s_scene];
		if (now() >= s.seconds) { end(); return; }
	}
	else if (frame >= s_pause)
	{
		if (s_scene >= s_scenes.size()) { printf("LAB finished\n"); fflush(stdout); _Exit(0); }
		begin(s_scenes[s_scene]);
	}
	if (!s_running) return;
	const Scene &s = s_scenes[s_scene];
	for (; s_order < s.orders.size() && s.orders[s_order].time <= now() + 0.001f; ++s_order)
		if (!order(s.orders[s_order].words)) { printf("LAB E %.4f REFUSED", now()); for (const auto &w : s.orders[s_order].words) printf(" %s", w.c_str()); printf("\n"); }
}
} // namespace

// Many steps between two pictures, as the engine does it when it has to catch up.
static void hurry()
{
	const auto start = std::chrono::steady_clock::now();
	while (std::chrono::steady_clock::now() - start < std::chrono::milliseconds(300))
	{
		TheParticleSystemManager->UPDATE(); TheMessageStream->propagateMessages(); TheGameLogic->preUpdate();
		TheGameLogic->UPDATE(); TheGameClient->step();
	}
}

// For match_test -battle: one step of the scenes after each step of the game, so that two runs are the same to the last bit.
void zheSceneStep()
{
	if (!TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() || TheGameLogic->isLoadingMap()) return;
	TheVictoryConditions->setVictoryConditions(0); // a scene may take everything from a player
	if (s_scenes.empty()) { readScenes(getenv("ZHE_LAB")); if (s_scenes.empty()) { printf("LAB no scenes\n"); fflush(stdout); _Exit(1); } }
	step();
}

void zheLabStep()
{
	static bool inside = false;
	if (!TheGameLogic->isInGame() || TheGameLogic->isInShellGame() || TheNetwork || TheGameLogic->isLoadingMap()) return;
	if (s_scenes.empty()) { readScenes(getenv("ZHE_LAB")); if (s_scenes.empty()) { printf("LAB no scenes\n"); fflush(stdout); _Exit(1); } }
	step();
	if (inside || getenv("ZHE_LAB_SLOW")) return;
	inside = true;
	if (s_ready) hurry();
	inside = false;
}

// ZHE_WATCH=<minutes>, ZHE_SEED=<n>: watches a match between computer players and prints every half minute of the game what each of them has,
// and when it first hurt somebody's things, first a building of somebody, and lost.
void zheWatchStep()
{
	static bool inside = false; static std::map<int, bool> hurt, stormed;
	if (!TheGameLogic->isInGame() || TheGameLogic->isInShellGame() || TheNetwork || TheGameLogic->isLoadingMap()) return;
	const unsigned frame = TheGameLogic->getFrame(), rate = getSimulationRate(); const float t = frame / (float)rate;
	if (frame % (rate / 5) == 0)
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (!o->getBodyModule() || !o->getBodyModule()->getLastDamageInfo() || !o->getControllingPlayer() || !o->getControllingPlayer()->isPlayableSide()) continue;
			const Object *from = TheGameLogic->findObjectByID(o->getBodyModule()->getLastDamageInfo()->in.m_sourceID); if (!from || !from->getControllingPlayer()) continue;
			const Player *who = from->getControllingPlayer(); if (!who->isPlayableSide() || who->getRelationship(o->getTeam()) != ENEMIES) continue;
			const int n = who->getPlayerIndex();
			if (!hurt[n]) { hurt[n] = true; printf("WATCH %.1f %d hurts %s with %s\n", t, n, o->getTemplate()->getName().str(), from->getTemplate()->getName().str()); }
			if (!stormed[n] && o->isKindOf(KINDOF_STRUCTURE)) { stormed[n] = true; printf("WATCH %.1f %d storms %s with %s\n", t, n, o->getTemplate()->getName().str(), from->getTemplate()->getName().str()); }
		}
	if (frame % (rate * 30) == 0)
		for (int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i); if (!p->isPlayableSide() || p->isPlayerObserver()) continue;
			ScoreKeeper *k = p->getScoreKeeper(); int army = 0, worth = 0, buildings = 0;
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
				if (o->getControllingPlayer() == p && !o->isEffectivelyDead())
				{
					if (o->isKindOf(KINDOF_STRUCTURE)) ++buildings;
					else if (o->isKindOf(KINDOF_CAN_ATTACK) && !o->isKindOf(KINDOF_PROJECTILE) && o->getTemplate()->friend_getBuildCost() > 0) { ++army; worth += o->getTemplate()->friend_getBuildCost(); }
				}
			printf("WATCH %.0f %d has side %s earned %d spent %d cash %d army %d worth %d buildings %d built %d lost %d destroyed %d\n", t, i, p->getPlayerTemplate()->getName().str(), k->getTotalMoneyEarned(), k->getTotalMoneySpent(),
				(int)p->getMoney()->countMoney(), army, worth, buildings, k->getTotalUnitsBuilt(), k->getTotalUnitsLost(), k->getTotalUnitsDestroyed());
		}
	if (t >= atof(getenv("ZHE_WATCH")) * 60) { printf("WATCH finished\n"); fflush(stdout); _Exit(0); }
	if (inside) return;
	inside = true; hurry(); inside = false;
}
