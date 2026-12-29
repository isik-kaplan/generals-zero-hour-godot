/*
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

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AiMatch.h"
#include "Common/HostApp.h"

#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/NameKeyGenerator.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "GameClient/MapUtil.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/SidesList.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/VictoryConditions.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "GameNetwork/GameInfo.h"

#include "GeneralsX/Diagnostics/PerfStats.h"

#include <algorithm>
#include <chrono>
#include <thread>
#include <vector>

#include <string>

namespace PerfStats = GeneralsX::Diagnostics::PerfStats;

AiMatchSettings TheAiMatchSettings;
HostApp TheHostApp;
void (*TheAiMatchStepDone)() = nullptr;

// ZHE_ARMIES=America,ChinaTankGeneral,...: which army each slot plays, people first, without "Faction". An empty place stays random.
static void chooseArmy(GameSlot &slot, Int index)
{
	const char *at = getenv("ZHE_ARMIES");
	for (; at && index > 0; --index)
	{
		at = strchr(at, ',');
		if (at) ++at;
	}
	if (!at || !*at || *at == ',')
		return;
	const std::string name = "Faction" + std::string(at, strcspn(at, ","));
	for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
	{
		if (name == KEYNAME(ThePlayerTemplateStore->getNthPlayerTemplate(i)->getNameKey()).str())
		{
			slot.setPlayerTemplate(i);
			printf("AI match: army %s\n", name.c_str());
			return;
		}
	}
	printf("AI match: there is no army %s\n", name.c_str());
}

// Prints the whole state for comparing two machines; positions as raw bits so that nothing is rounded.
static void dumpState()
{
	printf("STATE frame=%u crc=%08X\n", TheGameLogic->getFrame(), TheGameLogic->getCRC(CRC_RECALC));
	for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
	{
		Int loose = 0, groups = 0, grouped = 0;
		ScriptList *list = TheSidesList->getSideInfo(i)->getScriptList();
		if (list)
		{
			for (Script *s = list->getScript(); s; s = s->getNext()) ++loose;
			for (ScriptGroup *g = list->getScriptGroup(); g; g = g->getNext())
			{
				++groups;
				for (Script *s = g->getScript(); s; s = s->getNext()) ++grouped;
			}
		}
		printf("side %d scripts=%d groups=%d grouped=%d\n", i, loose, groups, grouped);
	}
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		printf("player %d side=%s type=%d money=%u\n", i, p->getSide().str(), (Int)p->getPlayerType(), p->getMoney()->countMoney());
	}
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		UnsignedInt bits[4];
		const Real values[4] = { o->getPosition()->x, o->getPosition()->y, o->getPosition()->z, o->getOrientation() };
		memcpy(bits, values, sizeof bits);
		printf("object %u %s %08X %08X %08X %08X\n", (UnsignedInt)o->getID(), o->getTemplate()->getName().str(), bits[0], bits[1], bits[2], bits[3]);
	}
	fflush(stdout);
}

Int orderAiMatch()
{
	const AiMatchSettings &settings = TheAiMatchSettings;

	const MapMetaData *md = TheMapCache->findMap(settings.map);
	if (!md)
	{
		printf("AI match: map not found: %s\n", settings.map.str());
		return 2;
	}
	const Bool observed = settings.humans == 0; // the observer takes slot 0
	const Int total = settings.humans + settings.players;
	if (settings.humans < 0 || settings.players < 0 || total < 2 || total > md->m_numPlayers || total + (observed ? 1 : 0) > MAX_SLOTS
		|| settings.crcInterval < 1 || (!observed && (settings.localSlot < 0 || settings.localSlot >= settings.humans)))
	{
		printf("AI match: this map does not support %d people and %d AI players\n", settings.humans, settings.players);
		return 2;
	}

	if (!TheSkirmishGameInfo)
		TheSkirmishGameInfo = NEW SkirmishGameInfo;

	TheSkirmishGameInfo->init();
	TheSkirmishGameInfo->clearSlotList();
	TheSkirmishGameInfo->reset();
	// The address only tells the players apart: slot number plus one.
	TheSkirmishGameInfo->setLocalIP(observed ? TheSkirmishGameInfo->getSlot(0)->getIP() : settings.localSlot + 1);
	TheSkirmishGameInfo->enterGame();

	// The engine expects a local human player, so an observer takes that place.
	if (observed)
	{
		GameSlot observer;
		observer.setState(SLOT_PLAYER, UnicodeString(L"Observer"));
		observer.setPlayerTemplate(PLAYERTEMPLATE_OBSERVER);
		TheSkirmishGameInfo->setSlot(0, observer);
	}
	for (Int i = 0; i < settings.humans; ++i)
	{
		GameSlot human;
		UnicodeString name;
		name.format(L"Player %d", i + 1);
		human.setState(SLOT_PLAYER, name, i + 1);
		chooseArmy(human, i);
		TheSkirmishGameInfo->setSlot(i, human);
	}

	const Int firstAi = observed ? 1 : settings.humans;
	for (Int i = firstAi; i < firstAi + settings.players; ++i)
	{
		GameSlot ai;
		ai.setState(SLOT_BRUTAL_AI);
		chooseArmy(ai, i - firstAi + settings.humans);
		TheSkirmishGameInfo->setSlot(i, ai);
	}

	TheSkirmishGameInfo->setSeed(settings.seed);
	TheSkirmishGameInfo->setMap(settings.map);
	TheSkirmishGameInfo->setMapCRC(md->m_CRC);
	TheSkirmishGameInfo->setMapSize(md->m_filesize);
	TheWritableGlobalData->m_mapName = settings.map;
	TheSkirmishGameInfo->startGame(0);
	InitRandom(settings.seed);

	GameMessage *msg = newInstance(GameMessage)(GameMessage::MSG_NEW_GAME);
	msg->appendIntegerArgument(GAME_SKIRMISH);
	msg->appendIntegerArgument(DIFFICULTY_NORMAL);
	msg->appendIntegerArgument(0);
	msg->appendIntegerArgument(LOGICFRAMES_PER_SECOND);
	if (TheAiMatchStepDone)
		TheAiMatchStepDone(); // once before the map is loaded
	TheCommandList->appendMessage(msg);

	printf("AI match: map=%s seed=%d players=%d\n", settings.map.str(), settings.seed, settings.players);
	fflush(stdout);
	return 0;
}

Int startAiMatch()
{
	const AiMatchSettings &settings = TheAiMatchSettings;
	const Int problem = orderAiMatch();
	if (problem != 0)
		return problem;

	// The first updates only load the map.
	for (Int i = 0; i < 10 && !(TheGameLogic->isInGame() && TheGameLogic->getFrame() > 0); ++i)
		TheGameLogic->UPDATE();

	if (!TheGameLogic->isInGame())
	{
		printf("AI match: the game did not start\n");
		return 3;
	}
	Int scripted = 0;
	for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
	{
		ScriptList *list = TheSidesList->getSideInfo(i)->getScriptList();
		if (list && list->getScriptGroup())
			++scripted;
	}
	if (scripted < settings.players)
	{
		printf("AI match: the computer players have no scripts, is the game folder right?\n");
		return 6;
	}
	return 0;
}

// ZHE_CROWD=units[,steps]: a big battle for measuring speed. From step 1200 on, every so many steps (1800), each army is filled up
// to that many tanks and soldiers next to one of its buildings, and all of them are sent against the next army.
static void crowd(Int wanted)
{
	struct Army { Player *player; Object *home; std::vector<Object *> units; };
	std::vector<Army> armies;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!p->isPlayerActive() || (p->getSide().startsWith("America") + p->getSide().startsWith("China") + p->getSide().startsWith("GLA")) == 0)
			continue;
		Army army = { p, nullptr, {} };
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getControllingPlayer() != p || o->isEffectivelyDead())
				continue;
			if (o->isKindOf(KINDOF_STRUCTURE)) army.home = o;
			else if (o->getTeam() == p->getDefaultTeam() && o->getAIUpdateInterface() && o->isKindOf(KINDOF_CAN_ATTACK)) army.units.push_back(o);
		}
		if (army.home)
			armies.push_back(army);
	}
	Int made = 0;
	for (size_t a = 0; a < armies.size(); ++a)
	{
		Army &army = armies[a];
		const AsciiString side = army.player->getSide();
		const char *kinds[2] = { "GLATankScorpion", "GLAInfantryRebel" };
		if (side.startsWith("America")) { kinds[0] = "AmericaTankCrusader"; kinds[1] = "AmericaInfantryRanger"; }
		else if (side.startsWith("China")) { kinds[0] = "ChinaTankBattleMaster"; kinds[1] = "ChinaInfantryRedguard"; }
		const Coord3D home = *army.home->getPosition();
		for (Int n = 0; (Int)army.units.size() < wanted; ++n)
		{
			const ThingTemplate *what = TheThingFactory->findTemplate(kinds[n % 2]);
			if (!what)
				break;
			Coord3D at;
			at.x = home.x + (n % 14 - 7) * 22.0f;
			at.y = home.y + 90.0f + (n / 14) * 22.0f;
			Region3D all;
			TheTerrainLogic->getExtent(&all);
			at.x = std::min(std::max(at.x, all.lo.x + 30.0f), all.hi.x - 30.0f);
			at.y = std::min(std::max(at.y, all.lo.y + 30.0f), all.hi.y - 30.0f);
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
			Object *unit = TheThingFactory->newObject(what, army.player->getDefaultTeam());
			unit->setPosition(&at);
			army.units.push_back(unit);
			++made;
		}
		if (armies.size() < 2 || army.units.empty())
			continue;
		AIGroupPtr group = TheAI->createGroup();
		for (Object *o : army.units) group->add(o);
		group->groupAttackMoveToPosition(armies[(a + 1) % armies.size()].home->getPosition(), NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER);
	}
	size_t units = 0; for (const Army &army : armies) units += army.units.size();
	printf("crowd at step %u: %zu armies, %zu units sent, %d of them new\n", TheGameLogic->getFrame(), armies.size(), units, made);
}

// ZHE_BREAK=step,every: for tests of the route map. From that step on, every so many steps, all bridges break or are repaired in turn,
// and a third of the pieces of the walls that units can walk on goes away.
static void breakBridges()
{
	static const char *text = getenv("ZHE_BREAK");
	Int first = 0, every = 0;
	if (!text || sscanf(text, "%d,%d", &first, &every) != 2 || every < 1)
		return;
	const Int step = TheGameLogic->getFrame() - first;
	if (step < 0 || step % every)
		return;
	const Int turn = step / every;
	std::vector<Object *> bridges, walls;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isKindOf(KINDOF_BRIDGE)) bridges.push_back(o);
		else if (o->isKindOf(KINDOF_WALK_ON_TOP_OF_WALL) && !o->isEffectivelyDead()) walls.push_back(o);
	}
	for (Object *bridge : bridges)
		if (turn % 2) bridge->attemptHealing(bridge->getBodyModule()->getMaxHealth(), nullptr);
		else bridge->kill();
	Int broken = 0, onWalls = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		onWalls += o->getLayer() == LAYER_WALL && !o->isEffectivelyDead();
	for (size_t i = 0; i < walls.size(); i += 3, ++broken)
		TheGameLogic->destroyObject(walls[i]); // as a script does: nothing else can harm them
	printf("break at step %u: %zu bridges %s, %d of %zu pieces of walls gone, %d units on walls before\n", TheGameLogic->getFrame(), bridges.size(), turn % 2 ? "repaired" : "broken", broken, walls.size(), onWalls);
}

void aiMatchCrowd()
{
	breakBridges();
	static const char *text = getenv("ZHE_CROWD");
	if (!text)
		return;
	const char *comma = strchr(text, ',');
	const UnsignedInt every = comma ? std::max(1, atoi(comma + 1)) : 1800, step = TheGameLogic->getFrame();
	if (step >= 1200 && step % every == 1200 % every)
		crowd(atoi(text));
}

#ifdef __APPLE__
#include <libproc.h>
#include <unistd.h>
static uint64_t instructionsSoFar()
{
	rusage_info_v4 info = {};
	proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t *>(&info));
	return info.ri_instructions;
}
#else
static uint64_t instructionsSoFar() { return 0; }
#endif

Int runAiMatch()
{
	if (const char *local = getenv("ZHE_CHANCE_LOCAL")) // for tests: the first two are people who do nothing, seen from the computer of the first (0) or the second (1)
	{
		TheAiMatchSettings.players += TheAiMatchSettings.humans - 2;
		TheAiMatchSettings.humans = 2;
		TheAiMatchSettings.localSlot = atoi(local);
	}
	if (getenv("ZHE_LAB")) // scenes, see Godot/zhe_lab.cpp: two people who do nothing
	{
		TheAiMatchSettings.humans = 2;
		TheAiMatchSettings.players = 0;
	}
	if (const char *before = getenv("ZHE_CHANCE_BEFORE")) // for tests: another match first, "map|seed|steps|players", as when people play twice without closing the game
	{
		void (*const done)() = TheAiMatchStepDone;
		const AiMatchSettings wanted = TheAiMatchSettings;
		TheAiMatchStepDone = nullptr;
		char map[200] = "";
		if (sscanf(before, "%199[^|]|%d|%d|%d", map, &TheAiMatchSettings.seed, &TheAiMatchSettings.maxFrames, &TheAiMatchSettings.players) != 4)
			return 2;
		TheAiMatchSettings.map.format("Maps\\%s\\%s.map", map, map);
		if (const Int error = startAiMatch())
			return error;
		while (TheGameLogic->isInGame() && TheGameLogic->getFrame() < (UnsignedInt)TheAiMatchSettings.maxFrames)
		{
			TheMessageStream->propagateMessages();
			TheGameLogic->UPDATE();
		}
		printf("first match: ended at frame %u\n", TheGameLogic->getFrame());
		TheGameLogic->clearGameData(FALSE);
		TheAiMatchSettings = wanted;
		TheAiMatchStepDone = done;
	}
	const AiMatchSettings &settings = TheAiMatchSettings;
	const Int error = startAiMatch();
	if (error != 0)
		return error;

	const char *dump = getenv("ZHE_DUMP"); // comma separated frames
	const std::string dumpFrames = dump ? std::string(",") + dump + "," : std::string();
	if (dump) dumpState();

	const char *slow = getenv("ZHE_SLOW"); // explain the steps that take longer than this many milliseconds
	const float slowLimit = slow ? (float)atof(slow) : 0.0f;
	if (slowLimit > 0.0f)
		PerfStats::enable();
	const char *pause = getenv("ZHE_PAUSE"); // waits 4 seconds before this step, so that a profiler can be attached
	const UnsignedInt pauseAt = pause ? (UnsignedInt)atoi(pause) : 0xffffffffu;
	std::vector<float> times; // milliseconds spent in every simulation step
	times.reserve(settings.maxFrames);
	const DWORD startMillis = GetTickCount();
	Int lastPrinted = -1;
	while (TheGameLogic->isInGame() && TheGameLogic->getFrame() < (UnsignedInt)settings.maxFrames)
	{
		TheMessageStream->propagateMessages();

		const UnsignedInt before = TheGameLogic->getFrame();
		if (before == pauseAt)
			std::this_thread::sleep_for(std::chrono::seconds(4));
		aiMatchCrowd();
		const PerfStats::Snapshot perfBefore = slowLimit > 0.0f ? PerfStats::getCurrentWindowSnapshot() : PerfStats::Snapshot();
		static FILE *const work = getenv("ZHE_WORK") ? fopen(getenv("ZHE_WORK"), "w") : nullptr; // Mac: the processor instructions of every step, one a line
		const uint64_t workBefore = work ? instructionsSoFar() : 0;
		const std::chrono::steady_clock::time_point updateStart = std::chrono::steady_clock::now();
		TheGameLogic->UPDATE();
		times.push_back(std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - updateStart).count());
		if (work)
			fprintf(work, "%llu\n", static_cast<unsigned long long>(instructionsSoFar() - workBefore));
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (slowLimit > 0.0f && times.back() > slowLimit)
		{
			const PerfStats::Snapshot now = PerfStats::getCurrentWindowSnapshot();
			printf("slow step %u: %.1fms, objects %.1f, AI and path queue %.1f (route searches %.1f in %u), unit map %.1f, unit searches %.1f, checksum %.1f\n", before, times.back(),
				(now.sleepyUpdatesNs - perfBefore.sleepyUpdatesNs) / 1e6, (now.aiUpdateNs - perfBefore.aiUpdateNs) / 1e6,
				(now.pathfindNs - perfBefore.pathfindNs) / 1e6, (UnsignedInt)(now.pathfindCalls - perfBefore.pathfindCalls),
				(now.partitionUpdateNs - perfBefore.partitionUpdateNs) / 1e6, (now.partitionQueryNs - perfBefore.partitionQueryNs) / 1e6,
				(now.deepCrcUs - perfBefore.deepCrcUs) / 1e3);
		}
		if (frame == before)
		{
			printf("AI match: the simulation stopped at frame %u\n", frame);
			return 4;
		}

		if (dump && dumpFrames.find("," + std::to_string(frame) + ",") != std::string::npos)
			dumpState();

		if (frame % settings.crcInterval == 0)
		{
			Int objects = 0;
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				++objects;
			printf("frame=%u crc=%08X objects=%d\n", frame, TheGameLogic->getCRC(CRC_RECALC), objects);
			fflush(stdout);
			lastPrinted = frame;
		}
		if (TheAiMatchStepDone)
			TheAiMatchStepDone();

		if (TheVictoryConditions->getEndFrame() != 0)
			break;
	}

	const DWORD millis = GetTickCount() - startMillis;
	if (const char *name = getenv("ZHE_TIMES")) // the time of every step, one a line; the smallest of several runs is free of the machine's noise
		if (FILE *f = fopen(name, "w"))
		{
			for (float t : times) fprintf(f, "%.3f\n", t);
			fclose(f);
		}
	for (size_t from = 0; from < times.size(); from += 1000)
	{
		const size_t to = std::min(from + 1000, times.size());
		float sum = 0.0f, most = 0.0f;
		for (size_t i = from; i < to; ++i) { sum += times[i]; most = std::max(most, times[i]); }
		printf("steps %u-%u average=%.2fms longest=%.2fms\n", (UnsignedInt)from, (UnsignedInt)to, sum / (to - from), most);
	}
	if (!times.empty())
	{
		std::vector<float> sorted(times);
		std::sort(sorted.begin(), sorted.end());
		const size_t n = sorted.size();
		printf("timing median=%.2fms p99=%.2fms p99.9=%.2fms longest=%.2fms over33ms=%u over16ms=%u\n", sorted[n / 2], sorted[n * 99 / 100], sorted[n * 999 / 1000], sorted[n - 1],
			(UnsignedInt)(sorted.end() - std::upper_bound(sorted.begin(), sorted.end(), 1000.0f / 30.0f)),
			(UnsignedInt)(sorted.end() - std::upper_bound(sorted.begin(), sorted.end(), 1000.0f / 60.0f)));
	}
	const UnsignedInt frames = TheGameLogic->getFrame();
	printf("done frames=%u endframe=%u millis=%u\n", frames, TheVictoryConditions->getEndFrame(), (UnsignedInt)millis);
	fflush(stdout);
	return lastPrinted > 0 ? 0 : 5;
}
