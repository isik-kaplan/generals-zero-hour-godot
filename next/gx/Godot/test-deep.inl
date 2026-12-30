// SPDX-License-Identifier: GPL-3.0-or-later
// Part of zhe_checks.cpp, for tests only: hashes and prints everything the game would save, part by part, so that two versions of
// the engine can be compared far below EA's checksum. Without the environment variables nothing here runs. See test-deep.sh.
//   ZHE_DEEP=every | from-to[/every]   prints "deep=<step> all=<hash> <section>=<hash> ..." after those steps
//   ZHE_DEEP_TEXT=step,file            writes every value after that step: section, unit, part, number, class, value
//   ZHE_DEEP_BREAK=step;unit;part;number   adds 1 to that value after that step (unit, part and number as in the text)
//   ZHE_DEEP_SEEN=1                    names every class and every kind of unit when it is hashed for the first time
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/MissileAIUpdate.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/TransitionDamageFX.h"
#include "GameLogic/AIPathfind.h"
#include "Common/ScoreKeeper.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace
{
// ZHE_DEEP_PAINT=byte fills the free stack before every value: a value that was never set then shows up as a difference between two runs with different bytes.
const char *const s_paint = getenv("ZHE_DEEP_PAINT");
// Seen from another computer, or drawn differently: the numbers of the particle systems are its own, and so are the scripts for "the local player".
const bool s_otherEyes = getenv("ZHE_CHANCE_LOCAL") || getenv("ZHE_CHANCE_DRAWING");
#ifndef _MSC_VER
__attribute__((noinline))
#endif
void paint() { volatile unsigned char free[4096]; const unsigned char with = (unsigned char)atoi(s_paint); for (int i = 0; i < 4096; ++i) free[i] = with; }

struct Deep
{
	uint64_t hash = 0; FILE *text = nullptr; bool seen = false;
	std::string section, unit, part, last; int number = 0;
	std::vector<std::string> classes;
	std::string breakUnit, breakPart; int breakNumber = -1; bool broken = false;
	bool pictures = false, path = false, missile = false; // particle systems, which every computer numbers for itself
	int realsToSkip = 0; // the glow of hidden units is drawn with another random number each time
	bool bagged = false, named = false; std::vector<std::string> bag; // lists that are sorted by address, so in another order each time
	bool pairs = false; // who is whose friend: hash tables, which Windows and a Mac walk in another order
	std::map<std::string, int> numbers; // a unit's own values go on after its parts

	bool names() const { return text || seen || breakNumber >= 0; } // plain hashing needs no names, which makes it many times faster
	void mix(const void *data, int size)
	{
		const unsigned char *b = (const unsigned char *)data;
		uint64_t v;
		for (; size >= 8; size -= 8, b += 8) { memcpy(&v, b, 8); hash = (hash ^ v) * 0x9E3779B97F4A7C15ull; hash ^= hash >> 32; }
		v = 0x100 + size; for (int i = 0; i < size; ++i) v = v << 8 | b[i];
		hash = (hash ^ v) * 0x9E3779B97F4A7C15ull; hash ^= hash >> 32;
	}
	void place(const std::string &u, const std::string &p)
	{
		if (text || breakNumber >= 0) { numbers[unit + "\t" + part] = number; number = numbers[u + "\t" + p]; }
		unit = u; part = p;
	}
	void line(const std::string &value) { fprintf(text, "%s\t%s\t%s\t%d\t%s\t%s\n", section.c_str(), unit.c_str(), part.c_str(), number, classes.empty() ? "" : classes.back().c_str(), value.c_str()); }
	bool localOnly() const { return s_otherEyes && (pictures || section == "scripts" || section == "sides"); } // as this computer sees it
	void bytes(void *data, int size)
	{
		if (localOnly()) return;
		if (pairs && !named && size == 4) { bag.push_back(std::to_string(*(int *)data)); named = true; return; }
		if (bagged && named && size == 4) { char t[12]; snprintf(t, sizeof t, " %d", *(int *)data); bag.back() += t; named = false; return; }
		emptyBag();
		struct After { ~After() { if (s_paint) paint(); } } after;
		if (breakNumber == number && breakUnit == unit && breakPart == part)
		{
			uint32_t v = 0; const int n = std::min(size, 4); memcpy(&v, data, n); ++v; memcpy(data, &v, n); broken = true;
			printf("deep: changed %s, %s, value %d (%d bytes) of %s\n", unit.c_str(), part.c_str(), number, size, classes.empty() ? "" : classes.back().c_str());
		}
		mix(data, size);
		if (text)
		{
			std::string s; char t[64]; const unsigned char *b = (const unsigned char *)data;
			for (int i = 0; i < size && i < 256; ++i) { snprintf(t, sizeof t, "%02X", b[i]); s += t; }
			if (size > 256) { Deep rest; rest.mix(data, size); snprintf(t, sizeof t, "... %d bytes %016llX", size, (unsigned long long)rest.hash); s += t; }
			if (size == 4) { int i; float r; memcpy(&i, b, 4); memcpy(&r, b, 4); snprintf(t, sizeof t, " %d %g", i, r); s += t; }
			line(s);
		}
		++number;
	}
	void real(Real *r) { if (realsToSkip && --realsToSkip == 0) return; if (std::isnan(*r)) { uint32_t same = 0x7FC00000; bytes(&same, 4); } else bytes(r, 4); }
	void string(const std::string &s) { if (localOnly()) return; if (bagged) { bag.push_back(s); named = true; return; } last = s; mix(s.data(), (int)s.size()); if (text) line("\"" + s + "\""); ++number; }

	void emptyBag()
	{
		if (bag.empty()) return;
		std::vector<std::string> all; all.swap(bag); std::sort(all.begin(), all.end());
		const bool was = bagged; bagged = named = false; for (const std::string &s : all) string(s); bagged = was;
	}
	void enter(Snapshot *of)
	{
		if (s_paint) paint();
		emptyBag();
		if (typeid(*of) == typeid(AttackPriorityInfo) || typeid(*of) == typeid(ScoreKeeper)) bagged = true;
		if (typeid(*of) == typeid(PlayerRelationMap) || typeid(*of) == typeid(TeamRelationMap)) bagged = pairs = true;
		if (typeid(*of) == typeid(StealthUpdate)) realsToSkip = 2;
		if (typeid(*of) == typeid(TransitionDamageFX)) pictures = true;
		path = typeid(*of) == typeid(Path);
		missile = typeid(*of) == typeid(MissileAIUpdate) || dynamic_cast<ActiveBody *>(of);
		if (!names()) return;
		classes.push_back(typeid(*of).name());
		if (Object *o = dynamic_cast<Object *>(of)) place(std::to_string((unsigned)o->getID()) + " " + o->getTemplate()->getName().str(), "itself");
		if (seen)
		{
			static std::set<std::string> known;
			if (known.insert(classes.back()).second) printf("seen class %s\n", classes.back().c_str());
			if (dynamic_cast<Object *>(of)) { const std::string kind = unit.substr(unit.find(' ') + 1); if (known.insert("unit " + kind).second) printf("seen unit %s\n", kind.c_str()); }
		}
	}
	void leave(Snapshot *of) { emptyBag(); bagged = pairs = pictures = path = missile = false; realsToSkip = 0; if (!names()) return; classes.pop_back(); if (dynamic_cast<Object *>(of)) place("", ""); }
};

class DeepSave : public XferSave // what a saved game would hold
{
public:
	Deep &d; std::vector<std::string> blocks;
	DeepSave(Deep &deep) : d(deep) {}
	void xferSnapshot(Snapshot *s) override { const bool in = d.missile; d.enter(s); XferSave::xferSnapshot(s); d.leave(s); d.missile = in; }
	Int beginBlock() override { if (!d.names()) return 0; blocks.push_back(d.part); if (d.part == "itself") d.place(d.unit, d.last); return 0; }
	void endBlock() override { if (!d.names()) return; if (blocks.back() != d.part) d.place(d.unit, blocks.back()); blocks.pop_back(); }
	void skip(Int) override {}
	void xferUser(void *data, Int size) override { if (!(s_otherEyes && d.missile)) XferSave::xferUser(data, size); } // the numbers of their smoke, of this computer
	void xferUnsignedInt(UnsignedInt *v) override { UnsignedInt left = 1; XferSave::xferUnsignedInt(d.path ? &left : v); } // Path::xfer saves one, never set and never read (obsolete2); 1 is what the references hold
	void xferDrawableID(DrawableID *) override {} // the number of the picture of a unit: counts trees and other things that are only drawn
	void xferReal(Real *r) override { d.real(r); }
	void xferAsciiString(AsciiString *s) override { d.string(s->str()); }
protected:
	void xferImplementation(void *data, Int size) override { d.bytes(data, size); }
};
class DeepSum : public XferCRC // what only the checksum looks at: groups of units, the queue for routes
{
public:
	Deep &d;
	DeepSum(Deep &deep) : d(deep) {}
	void xferSnapshot(Snapshot *s) override { if (s) { d.enter(s); XferCRC::xferSnapshot(s); d.leave(s); } }
	void xferReal(Real *r) override { d.real(r); }
	void xferAsciiString(AsciiString *s) override { d.string(s->str()); }
protected:
	void xferImplementation(void *data, Int size) override { d.bytes(data, size); }
};

// Things that are neither saved nor in the checksum: which units and buildings stand on each cell of the map for routes, and what the computer players think of each area.
void deepRoutes(Deep &d)
{
	Pathfinder *p = TheAI->pathfinder(); const ICoord2D *end = p->getExtent();
	for (Int layer = LAYER_GROUND; layer <= LAYER_LAST; ++layer)
		for (Int y = 0; y <= end->y; ++y)
		{
			d.place("layer " + std::to_string(layer), "row " + std::to_string(y));
			for (Int x = 0; x <= end->x; ++x)
			{
				PathfindCell *c = p->getCell((PathfindLayerEnum)layer, x, y);
				if (!c || (layer != LAYER_GROUND && c->getLayer() != layer)) continue; // a bridge that does not reach here answers with the ground
				uint32_t v[6] = {(uint32_t)c->getType() | (uint32_t)c->getFlags() << 4 | (uint32_t)c->getPinched() << 8 | (uint32_t)c->isAircraftGoal() << 9 | (uint32_t)c->getConnectLayer() << 10 | (uint32_t)c->getLayer() << 16,
					(uint32_t)c->getZone(), (uint32_t)c->getObstacleID(), (uint32_t)c->getGoalUnit(), (uint32_t)c->getPosUnit(), (uint32_t)c->getGoalAircraft()};
				d.bytes(v, sizeof v);
			}
		}
	d.place("", "");
}
void deepValues(Deep &d)
{
	for (Int y = 0; y < ThePartitionManager->getCellCountY(); ++y)
	{
		d.place("areas", "row " + std::to_string(y));
		for (Int x = 0; x < ThePartitionManager->getCellCountX(); ++x)
		{
			PartitionCell *c = ThePartitionManager->getCellAt(x, y);
			uint32_t v[MAX_PLAYER_COUNT * 2 + 1];
			for (Int i = 0; i < MAX_PLAYER_COUNT; ++i) { v[i * 2] = c->getThreatValue(i); v[i * 2 + 1] = c->getCashValue(i); }
			v[MAX_PLAYER_COUNT * 2] = c->getCoiCount();
			d.bytes(v, sizeof v);
		}
	}
	d.place("", "");
}

std::string deepWalk(Deep &d)
{
	std::string out; uint64_t all = 0; char t[64];
	const auto section = [&](const char *name, const auto &walk)
	{
		d.section = name; d.hash = 0; d.number = 0; d.numbers.clear(); d.unit = d.part = d.last = "";
		walk();
		snprintf(t, sizeof t, " %s=%016llX", name, (unsigned long long)d.hash); out += t;
		all = (all ^ d.hash) * 0x9E3779B97F4A7C15ull; all ^= all >> 32;
	};
	const auto saved = [&](const char *name, Snapshot *s) { section(name, [&] { DeepSave x(d); x.xferSnapshot(s); }); };
	saved("units", TheGameLogic);
	saved("players", ThePlayerList);
	saved("teams", TheTeamFactory);
	saved("scripts", TheScriptEngine);
	saved("sides", TheSidesList);
	saved("terrain", TheTerrainLogic);
	saved("fog", ThePartitionManager);
	section("groups", [&] { DeepSum x(d); x.xferSnapshot(TheAI); });
	section("routes", [&] { deepRoutes(d); });
	section("areas", [&] { deepValues(d); });
	section("random", [&] { UnsignedInt seed = GetGameLogicRandomSeedCRC(); d.bytes(&seed, 4); });
	snprintf(t, sizeof t, "all=%016llX", (unsigned long long)all);
	return t + out;
}
}

void zheDeepStep()
{
	static const char *when = getenv("ZHE_DEEP"), *text = getenv("ZHE_DEEP_TEXT"), *change = getenv("ZHE_DEEP_BREAK");
	if ((!when && !text && !change) || !TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame()) return;
	static uint32_t from = 0, to = 0xffffffffu, every = 1;
	static bool read = false;
	if (when && !read) { read = true; if (strchr(when, '-')) sscanf(when, "%u-%u/%u", &from, &to, &every); else every = (uint32_t)atoi(when); if (!every) every = 1; }
	const uint32_t step = TheGameLogic->getFrame();
	if (change && step == (uint32_t)atoi(change))
	{
		Deep d; std::vector<std::string> p(1);
		for (const char *c = change; *c; ++c) if (*c == ';') p.emplace_back(); else p.back() += *c;
		if (p.size() == 4) { d.breakUnit = p[1]; d.breakPart = p[2]; d.breakNumber = atoi(p[3].c_str()); DeepSave x(d); d.section = "units"; x.xferSnapshot(TheGameLogic); }
		if (!d.broken) printf("deep: nothing to change at %s\n", change);
	}
	if (text && step == (uint32_t)atoi(text) && strchr(text, ','))
	{
		Deep d; d.text = fopen(strchr(text, ',') + 1, "w");
		if (!d.text) { printf("deep: cannot write %s\n", text); return; }
		deepWalk(d); fclose(d.text);
		printf("deep: wrote step %u\n", step); fflush(stdout);
	}
	if (when && step >= from && step <= to && (step - from) % every == 0)
	{
		Deep d; d.seen = getenv("ZHE_DEEP_SEEN") != nullptr;
		const std::string line = deepWalk(d);
		printf("deep=%u %s\n", step, line.c_str()); fflush(stdout);
	}
}
