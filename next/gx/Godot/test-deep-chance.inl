// SPDX-License-Identifier: GPL-3.0-or-later
// Part of zhe_checks.cpp, for tests only: changes what must NOT matter (where memory lies, the order names were first used in, what the drawing
// side is set to), and makes rare things happen in the middle of attacks. The same battle must come out the same. See test-deep-chance.sh.
//   ZHE_CHANCE_MEMORY=seed     allocates and frees random blocks after every step, with random contents
//   ZHE_CHANCE_NAMES=file      writes the names of all teams to the file; when it exists: uses them in another order before the battle
//   ZHE_CHANCE_DRAWING=seed    0: none, for comparing; other detail levels, shadows, trees, particles; changes again every 100 steps
//   ZHE_EVENTS=seed[/every[/kind]] upgrades, sales, captures, new teams, deaths of the attacker's team, defeats, people going into houses: of units that are attacking, and their targets
#include "Common/BuildAssistant.h"
#include "Common/Upgrade.h"
#include "Common/GameLOD.h"
#include "Common/ThingTemplate.h"
#include "Common/WellKnownKeys.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"

namespace
{
struct Chance { uint64_t s; explicit Chance(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 88172645463325252ull) {} uint32_t operator()(uint32_t n) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (uint32_t)((s >> 20) % n); } };

void chanceMemory(uint32_t seed)
{
	static Chance r(seed);
	static std::vector<std::pair<unsigned char *, size_t>> held;
	for (int i = 0; i < 600; ++i)
	{
		if (held.size() > 20000 || (held.size() > 200 && r(2)))
		{
			const size_t k = r((uint32_t)held.size());
			memset(held[k].first, (int)r(256), held[k].second); free(held[k].first);
			held[k] = held.back(); held.pop_back();
		}
		else
		{
			const size_t size = r(4) ? 16 + r(500) : 500 + r(6000);
			unsigned char *p = (unsigned char *)malloc(size); memset(p, (int)r(256), size); held.push_back({p, size});
		}
	}
}

void chanceNames(const char *file, bool playing)
{
	static bool before = false, after = false;
	if (!playing && !before)
	{
		before = true;
		std::vector<std::string> names;
		if (FILE *f = fopen(file, "r")) { char line[300]; while (fgets(line, sizeof line, f)) { line[strcspn(line, "\r\n")] = 0; names.push_back(line); } fclose(f); after = true; }
		Chance r(7);
		for (size_t i = names.size(); i > 1; --i) std::swap(names[i - 1], names[r((uint32_t)i)]);
		for (const std::string &n : names) TheNameKeyGenerator->nameToKey(n.c_str());
		if (after) printf("chance: %zu names used in another order\n", names.size());
	}
	if (playing && !after)
	{
		after = true;
		if (FILE *f = fopen(file, "w")) { for (Int i = 0; i < TheSidesList->getNumTeams(); ++i) fprintf(f, "%s\n", TheSidesList->getTeamInfo(i)->getDict()->getAsciiString(TheKey_teamName).str()); fclose(f); }
	}
}

void chanceDrawing(uint32_t seed, bool playing)
{
	static Chance r(seed);
	if (playing && TheGameLogic->getFrame() % 100) return;
	GlobalData *g = TheWritableGlobalData;
	const StaticGameLODLevel level = (StaticGameLODLevel)r(3); // before the battle too: the map creates some things only for some levels
	TheGameLODManager->setStaticLODLevel(level);
	TheGameLODManager->setDynamicLODLevel((DynamicGameLODLevel)r(4));
	g->m_useShadowVolumes = r(2); g->m_useShadowDecals = r(2); g->m_useTrees = r(2); g->m_useDrawModuleLOD = r(2); g->m_useTreeSway = r(2); g->m_useHeatEffects = r(2);
	g->m_maxParticleCount = r(2) ? 0 : 5000; g->m_useFX = r(2);
	if (!playing) printf("chance: drawing level %d, shadows %d, trees %d, particles %d\n", (int)level, (int)g->m_useShadowVolumes, (int)g->m_useTrees, (int)g->m_maxParticleCount);
}

void events(const char *text)
{
	static Chance r((uint64_t)atoi(text));
	static const uint32_t every = strchr(text, '/') ? std::max(1, atoi(strchr(text, '/') + 1)) : 40;
	const uint32_t step = TheGameLogic->getFrame();
	if (step < 1500 || step % every) return;
	std::vector<std::pair<Object *, Object *>> fights;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (AIUpdateInterface *ai = o->getAI())
			if (ai->isAttacking() && !o->isEffectivelyDead())
				if (Object *victim = ai->getCurrentVictim())
					if (!victim->isEffectivelyDead()) fights.push_back({o, victim});
	if (fights.empty()) return;
	Object *a = fights[r((uint32_t)fights.size())].first, *v = nullptr;
	for (auto &f : fights) if (f.first == a) v = f.second;
	Player *pa = a->getControllingPlayer(), *pv = v->getControllingPlayer();
	if (!pa || !pv || pa == ThePlayerList->getNeutralPlayer() || pv == ThePlayerList->getNeutralPlayer()) return;
	static const char *kind = strchr(text, '/') ? strchr(strchr(text, '/') + 1, '/') : nullptr;
	int what = r(10); if (kind) what = atoi(kind + 1);
	const bool building = v->isKindOf(KINDOF_STRUCTURE);
	const uint32_t ia = a->getID(); uint32_t iv = v->getID();
	if (what == 0 && building) TheBuildAssistant->sellObject(v);
	else if (what == 1 || what == 2)
	{
		std::vector<const UpgradeTemplate *> all;
		for (const UpgradeTemplate *u = TheUpgradeCenter->firstUpgradeTemplate(); u; u = u->friend_getNext()) if (a->affectedByUpgrade(u) || v->affectedByUpgrade(u)) all.push_back(u);
		if (all.empty()) return;
		const UpgradeTemplate *u = all[r((uint32_t)all.size())];
		if (u->getUpgradeType() == UPGRADE_TYPE_PLAYER) { pa->addUpgrade(u, UPGRADE_STATUS_COMPLETE); pv->addUpgrade(u, UPGRADE_STATUS_COMPLETE); }
		else { if (a->affectedByUpgrade(u)) a->giveUpgrade(u); if (v->affectedByUpgrade(u)) v->giveUpgrade(u); }
	}
	else if (what == 3) v->defect(pa->getDefaultTeam(), 0); // captured by the attacker
	else if (what == 4 && a->getTeam()) // the attacker's team dies
	{
		std::vector<Object *> team; for (DLINK_ITERATOR<Object> it = a->getTeam()->iterate_TeamMemberList(); !it.done(); it.advance()) team.push_back(it.cur());
		if (team.size() > 25) { what = 10; a->kill(); }
		else for (Object *o : team) if (!o->isKindOf(KINDOF_STRUCTURE)) o->kill();
	}
	else if (what == 5 || what == 6) // the target (or the attacker) goes to a new team of its own player; its old team often disappears
	{
		Object *o = what == 5 ? v : a;
		std::vector<TeamPrototype *> kinds;
		for (Int i = 0; i < TheSidesList->getNumTeams(); ++i)
			if (TeamPrototype *t = TheTeamFactory->findTeamPrototype(TheSidesList->getTeamInfo(i)->getDict()->getAsciiString(TheKey_teamName)))
				if (!t->getIsSingleton() && t->getControllingPlayer() == o->getControllingPlayer()) kinds.push_back(t);
		if (kinds.empty()) return;
		Team *t = TheTeamFactory->createTeamOnPrototype(kinds[r((uint32_t)kinds.size())]);
		if (!t) return;
		o->setTeam(t); t->setActive();
	}
	else if (what == 7) a->getExperienceTracker() ? a->getExperienceTracker()->setVeterancyLevel((VeterancyLevel)r(4)) : (void)0;
	else if (what == 8)
	{
		int left = 0; for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i) left += ThePlayerList->getNthPlayer(i)->isPlayerActive() && ThePlayerList->getNthPlayer(i)->hasAnyBuildings();
		if (left < 3 || step % (every * 5)) { v->kill(); what = 11; }
		else pv->killPlayer();
	}
	else if (what == 9) // into the nearest house: people there may be hidden from the other side, so every computer draws it differently
	{
		if (!a->isKindOf(KINDOF_INFANTRY)) return;
		Object *house = nullptr; Real best = 0.0f;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getContain() && o->getContain()->isGarrisonable() && !o->isEffectivelyDead() && !o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !o->testStatus(OBJECT_STATUS_SOLD)
				&& (o->getControllingPlayer() == pa || (o->getControllingPlayer() == ThePlayerList->getNeutralPlayer() || o->getControllingPlayer()->getPlayerTemplate()->getSide() == "Civilian")) && o->getContain()->isValidContainerFor(a, TRUE))
			{
				const Coord3D *p = o->getPosition(), *q = a->getPosition();
				const Real d = (p->x - q->x) * (p->x - q->x) + (p->y - q->y) * (p->y - q->y);
				if (!house || d < best) { house = o; best = d; }
			}
		if (!house) return;
		iv = house->getID();
		for (Object *o = a->getTeam() ? a->getTeam()->getFirstItemIn_TeamMemberList() : a, *next; o; o = next)
		{
			next = a->getTeam() ? o->dlink_next_TeamMemberList() : nullptr;
			if (o->isKindOf(KINDOF_INFANTRY) && !o->isContained() && !o->isEffectivelyDead() && house->getContain()->isValidContainerFor(o, TRUE)) { house->getContain()->addToContain(o); if (!o->isContained()) break; }
		}
	}
	else { v->kill(); what = 11; }
	printf("event=%u what=%d attacker=%u target=%u\n", step, what, ia, iv);
}
}

// After every step, and once before the battle is loaded.
void zheChanceStep()
{
	static const char *memory = getenv("ZHE_CHANCE_MEMORY"), *names = getenv("ZHE_CHANCE_NAMES"), *drawing = getenv("ZHE_CHANCE_DRAWING"), *orders = getenv("ZHE_EVENTS");
	const bool playing = TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
	if (memory) chanceMemory((uint32_t)atoi(memory));
	if (names) chanceNames(names, playing);
	if (drawing && atoi(drawing)) chanceDrawing((uint32_t)atoi(drawing), playing);
	if (orders && playing) events(orders);
}
