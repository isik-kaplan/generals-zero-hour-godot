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

// Where the rest of the game meets the route searches: the calls of Pathfinder, answered by the new code, by EA's old code
// (ZHE_OLD=routes) or by both one after the other (ZHE_COMPARE=routes), which prints the first difference and ends the program.

#include "PreRTS.h"
#include "routes/RouteSearch.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "Common/ThingTemplate.h"

#include <cstring>
#include <map>
#include <string>

static bool isNamed(const char *variable)
{
	const char *value = getenv(variable);
	return value && strstr(value, "routes");
}

// ZHE_OLD_ROUTES is the behaviour of the original with its broken rough search, which only the old code has.
const RouteMode TheRouteMode = isNamed("ZHE_COMPARE") ? ROUTES_COMPARED : isNamed("ZHE_OLD") || getenv("ZHE_OLD_ROUTES") ? ROUTES_OLD : ROUTES_NEW;
const Bool TheRoutesCompareMore = TheRouteMode == ROUTES_COMPARED && strstr(getenv("ZHE_COMPARE"), "routes-more");

void stopRoutes(const char *what, Int old, Int now)
{
	printf("ROUTES DIFFERENT in %s at step %u: old %d, new %d\n", what, TheGameLogic->getFrame(), old, now);
	fflush(stdout);
	_Exit(9);
}

static unsigned asked = 0, found = 0; // while comparing
static std::map<std::string, unsigned> kinds;

struct RouteSearch::Result
{
	struct Node
	{
		Coord3D pos;
		Int layer, canOptimize, nextOptimized;
		bool operator==(const Node &o) const { return memcmp(this, &o, sizeof(Node)) == 0; }
	};
	Bool found = false, blockedByAlly = false, isTunneling = false;
	Int cellsAllocated = 0;
	ObjectID ignored = INVALID_ID;
	Coord3D changed = {};
	std::vector<Node> nodes;
	std::vector<uint8_t> passable;

	const char *difference(const Result &o) const
	{
		return found != o.found ? "one found a route" : nodes != o.nodes ? "route" : blockedByAlly != o.blockedByAlly ? "blocked by ally"
			: isTunneling != o.isTunneling ? "tunneling" : cellsAllocated != o.cellsAllocated ? "number of cells" : ignored != o.ignored ? "ignored obstacle"
			: memcmp(&changed, &o.changed, sizeof(changed)) != 0 ? "changed position" : passable != o.passable ? "corridor" : nullptr;
	}
	void print(const char *who) const
	{
		printf("  %s: found %d, %zu nodes, blocked %d, tunneling %d, cells %d, position %f %f\n", who, found, nodes.size(), blockedByAlly, isTunneling, cellsAllocated, changed.x, changed.y);
		for (const Node &n : nodes)
			printf(" (%g %g %g layer %d opt %d next %d)", n.pos.x, n.pos.y, n.pos.z, n.layer, n.canOptimize, n.nextOptimized);
		printf("\n");
	}
};

RouteSearch::Result RouteSearch::resultOf(Path *path, const Coord3D *changed) const
{
	Result r;
	r.found = path != nullptr;
	r.isTunneling = m_map.m_isTunneling;
	r.cellsAllocated = m_map.m_cumulativeCellsAllocated;
	r.ignored = m_map.m_ignoreObstacleID;
	if (changed)
		r.changed = *changed;
	if (path)
	{
		r.blockedByAlly = path->getBlockedByAlly();
		Int count = 0;
		for (PathNode *n = path->getFirstNode(); n; n = n->getNext())
			n->m_id = count++;
		for (PathNode *n = path->getFirstNode(); n; n = n->getNext())
			r.nodes.push_back(Result::Node{ *n->getPosition(), n->getLayer(), n->getCanOptimize(), n->getNextOptimized() ? n->getNextOptimized()->m_id : -1 });
		for (PathNode *n = path->getFirstNode(); n; n = n->getNext())
			n->m_id = -1;
	}
	ICoord2D blocks;
	m_map.m_zoneManager.getExtent(blocks);
	for (Int x = 0; x < blocks.x; ++x)
		for (Int y = 0; y < blocks.y; ++y)
			r.passable.push_back(m_map.m_zoneManager.isPassable(x * PathfindZoneManager::ZONE_BLOCK_SIZE, y * PathfindZoneManager::ZONE_BLOCK_SIZE));
	return r;
}

// Whether the old search left the same values in the records that outlive it.
Bool RouteSearch::checkKeptValues() const
{
	for (size_t i = 0; i < m_keptValues.size(); ++i)
	{
		const KeptValue &kept = m_keptValues[i];
		Bool later = false, laterBlocked = !kept.hasBlocked;
		for (size_t k = i + 1; k < m_keptValues.size(); ++k)
			if (m_keptValues[k].cell == kept.cell)
			{
				later = true;
				laterBlocked = laterBlocked || m_keptValues[k].hasBlocked;
			}
		const PathfindCellInfo *info = kept.cell->m_info;
		if (info && ((!later && info->m_costSoFar != kept.cost) || (!laterBlocked && info->m_blockedByAlly != (kept.blocked ? 1u : 0u))))
		{
			printf("  cell %d %d: cost %u and %u, blocked %d and %u\n", info->m_pos.x, info->m_pos.y, kept.cost, info->m_costSoFar, kept.blocked, info->m_blockedByAlly);
			return false;
		}
	}
	for (const KeptValue &kept : m_keptValues)
		if (kept.cell->isKept())
		{
			PathfindCell *cell = const_cast<PathfindCell *>(kept.cell);
			cell->m_keptCost = kept.cost;
			if (kept.hasBlocked)
				cell->m_blockedByAlly = kept.blocked;
		}
	return true;
}

template <typename New, typename Old>
Path *RouteSearch::ask(const char *what, Coord3D *changed, New &&byNew, Old &&byOld)
{
	if (TheRouteMode == ROUTES_OLD || s_useFixedPathfinding)
		return byOld();
	if (TheRouteMode == ROUTES_NEW)
		return byNew();

	++kinds[what];
	const Result before = resultOf(nullptr, changed);
	m_comparing = true;
	m_keptValues.clear();
	Path *path = byNew();
	const Result now = resultOf(path, changed);
	deleteInstance(path);
	m_comparing = false;

	m_map.m_isTunneling = before.isTunneling;
	m_map.m_cumulativeCellsAllocated = before.cellsAllocated;
	m_map.m_ignoreObstacleID = before.ignored;
	if (changed)
		*changed = before.changed;
	ICoord2D blocks;
	m_map.m_zoneManager.getExtent(blocks);
	for (Int x = 0, i = 0; x < blocks.x; ++x)
		for (Int y = 0; y < blocks.y; ++y)
			m_map.m_zoneManager.setPassable(x * PathfindZoneManager::ZONE_BLOCK_SIZE, y * PathfindZoneManager::ZONE_BLOCK_SIZE, before.passable[i++]);

	path = byOld();
	const Result old = resultOf(path, changed);
	++asked;
	found += old.found;
	const char *difference = now.difference(old);
	if (!difference && !checkKeptValues())
		difference = "kept values";
	if (difference)
	{
		printf("ROUTES DIFFERENT in %s at step %u, search %u: %s\n", what, TheGameLogic->getFrame(), asked, difference);
		now.print("new");
		old.print("old");
		for (size_t i = 0; i < now.passable.size(); ++i)
			if (now.passable[i] != old.passable[i])
				printf("  block %d %d: %d and %d\n", static_cast<Int>(i) / blocks.y, static_cast<Int>(i) % blocks.y, now.passable[i], old.passable[i]);
		fflush(stdout);
		_Exit(9);
	}
	if (asked % 250 == 0)
	{
		printf("ROUTES compared: %u searches, %u found a route, all the same:", asked, found);
		for (const auto &kind : kinds)
			printf(" %s %u", kind.first.c_str(), kind.second);
		printf("\n");
	}
	return path;
}

Path *Pathfinder::findPath(Object *obj, const LocomotorSet &locomotorSet, const Coord3D *from, const Coord3D *rawTo)
{
	Path *path = m_routes->ask("findPath", nullptr, [&] { return m_routes->findPath(obj, locomotorSet, from, rawTo); },
		[&] { return oldFindPath(obj, locomotorSet, from, rawTo); });

	static bool inside = false;
	if (TheRoutesCompareMore && obj && !inside)
	{
		inside = true;
		const Bool isTunneling = m_isTunneling;
		const Int cellsAllocated = m_cumulativeCellsAllocated;
		static unsigned turn = 0;
		++turn;
		if (path)
			deleteInstance(patchPath(obj, locomotorSet, path, turn & 1));
		deleteInstance(findSafePath(obj, locomotorSet, from, from, rawTo, 60.0f + turn % 8 * 40.0f));
		deleteInstance(findGroundPath(from, rawTo, turn % 7, turn & 1));
		m_routes->compareBridges(locomotorSet, *from, *rawTo);
		m_isTunneling = isTunneling;
		m_cumulativeCellsAllocated = cellsAllocated;
		inside = false;
	}
	return path;
}

Path *Pathfinder::getAircraftPath(const Object *obj, const Coord3D *to)
{
	return m_routes->ask("getAircraftPath", nullptr, [&] { return m_routes->aircraftPath(obj, to); }, [&] { return oldGetAircraftPath(obj, to); });
}

Path *Pathfinder::findClosestPath(Object *obj, const LocomotorSet &locomotorSet, const Coord3D *from, Coord3D *rawTo, Bool blocked, Real pathCostMultiplier, Bool moveAllies)
{
	return m_routes->ask("findClosestPath", rawTo, [&] { return m_routes->findClosestPath(obj, locomotorSet, from, rawTo, blocked, pathCostMultiplier); },
		[&] { return oldFindClosestPath(obj, locomotorSet, from, rawTo, blocked, pathCostMultiplier, moveAllies); });
}

Path *Pathfinder::findAttackPath(const Object *obj, const LocomotorSet &locomotorSet, const Coord3D *from, const Object *victim, const Coord3D *victimPos, const Weapon *weapon)
{
	return m_routes->ask("findAttackPath", nullptr, [&] { return m_routes->findAttackPath(obj, locomotorSet, from, victim, victimPos, weapon); },
		[&] { return oldFindAttackPath(obj, locomotorSet, from, victim, victimPos, weapon); });
}

Path *Pathfinder::findSafePath(const Object *obj, const LocomotorSet &locomotorSet, const Coord3D *from, const Coord3D *repulsorPos1, const Coord3D *repulsorPos2, Real repulsorRadius)
{
	return m_routes->ask("findSafePath", nullptr, [&] { return m_routes->findSafePath(obj, locomotorSet, repulsorPos1, repulsorPos2, repulsorRadius); },
		[&] { return oldFindSafePath(obj, locomotorSet, from, repulsorPos1, repulsorPos2, repulsorRadius); });
}

Path *Pathfinder::patchPath(const Object *obj, const LocomotorSet &locomotorSet, Path *originalPath, Bool blocked)
{
	return m_routes->ask("patchPath", nullptr, [&] { return m_routes->patchPath(obj, locomotorSet, originalPath, blocked); },
		[&] { return oldPatchPath(obj, locomotorSet, originalPath, blocked); });
}

Path *Pathfinder::getMoveAwayFromPath(Object *obj, Object *otherObj, Path *pathToAvoid, Object *otherObj2, Path *pathToAvoid2)
{
	return m_routes->ask("getMoveAwayFromPath", nullptr, [&] { return m_routes->getMoveAwayFromPath(obj, otherObj, pathToAvoid, pathToAvoid2); },
		[&] { return oldGetMoveAwayFromPath(obj, otherObj, pathToAvoid, otherObj2, pathToAvoid2); });
}

Path *Pathfinder::findGroundPath(const Coord3D *from, const Coord3D *to, Int pathRadius, Bool crusher)
{
	return m_routes->ask("findGroundPath", nullptr, [&] { return m_routes->findGroundPath(from, to, pathRadius, crusher); },
		[&] { return oldFindGroundPath(from, to, pathRadius, crusher); });
}

Bool Pathfinder::isLinePassable(const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, PathfindLayerEnum layer, const Coord3D &startWorld,
	const Coord3D &endWorld, Bool blocked, Bool allowPinched)
{
	if (TheRouteMode == ROUTES_NEW && !s_useFixedPathfinding)
		return m_routes->isLinePassable(obj, acceptableSurfaces, layer, startWorld, endWorld, blocked, allowPinched);
	const Bool old = oldIsLinePassable(obj, acceptableSurfaces, layer, startWorld, endWorld, blocked, allowPinched);
	if (TheRouteMode != ROUTES_COMPARED || s_useFixedPathfinding)
		return old;
	if (m_routes->isLinePassable(obj, acceptableSurfaces, layer, startWorld, endWorld, blocked, allowPinched) != old)
	{
		printf("ROUTES DIFFERENT in isLinePassable at step %u: (%g %g) to (%g %g) layer %d blocked %d pinched %d, old answer %d\n", TheGameLogic->getFrame(),
			startWorld.x, startWorld.y, endWorld.x, endWorld.y, layer, blocked, allowPinched, old);
		fflush(stdout);
		_Exit(9);
	}
	static unsigned lines = 0, passable = 0;
	passable += old;
	if (++lines % 100000 == 0)
		printf("ROUTES compared: %u lines, %u passable, all the same\n", lines, passable);
	return old;
}
