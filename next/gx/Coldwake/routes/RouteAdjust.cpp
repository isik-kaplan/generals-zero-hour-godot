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

// Finding a place for a unit near the one it was sent to: free, reachable, and for attacks within range.

#include "PreRTS.h"
#include "routes/RouteSearch.h"
#include "routes/RouteSteps.h"
#include "Common/Player.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

// Goes around a cell, counter-clockwise from its right side, in a growing spiral of about MAX_ADJUSTMENT_CELL_COUNT cells.
template <typename Accept>
static Bool findAround(const ICoord2D &center, Accept &&accept)
{
	Int left = MAX_ADJUSTMENT_CELL_COUNT, length = 1;
	ICoord2D at = center;
	while (left > 0)
		for (Int side = 0; side < 4; ++side)
		{
			for (Int i = 0; i < length; ++i, --left)
			{
				at.x += s_delta[side].x;
				at.y += s_delta[side].y;
				if (accept(at))
					return true;
			}
			length += side & 1;
		}
	return false;
}

// The cell for the middle of a unit that is told to go to pos. Returns whether pos is on the map; if not, it is the nearest cell.
Bool RouteSearch::cellAt(const Coord3D &pos, Bool centerInCell, ICoord2D &cell) const
{
	Coord3D middle = pos;
	if (!centerInCell)
	{
		middle.x += PATHFIND_CELL_SIZE_F / 2;
		middle.y += PATHFIND_CELL_SIZE_F / 2;
	}
	return !m_map.worldToCell(&middle, &cell);
}

// Pathfinder::clientSafeQuickDoesPathExist: whether the terrain and the buildings leave a way, without looking for it.
// terrainOnly: for the mouse pointer, which must not betray hidden buildings.
Bool RouteSearch::isConnected(const LocomotorSet &locomotorSet, const Coord3D *from, const Coord3D *to, Bool terrainOnly)
{
	const PathfindLayerEnum goalLayer = TheTerrainLogic->getLayerForDestination(to);
	if (!terrainOnly && !m_map.validMovementPosition(false, goalLayer, locomotorSet, to))
		return false;
	const PathfindCell *start = m_map.getClippedCell(TheTerrainLogic->getLayerForDestination(from), from);
	const PathfindCell *goal = m_map.getClippedCell(goalLayer, to);
	if (goal->getType() == PathfindCell::CELL_CLIFF)
		return false;

	const PathfindZoneManager &zones = m_map.m_zoneManager;
	const LocomotorSurfaceTypeMask surfaces = locomotorSet.getValidSurfaces();
	const zoneStorageType startZone = zones.getEffectiveZone(surfaces, false, start->getZone());
	const zoneStorageType goalZone = zones.getEffectiveZone(surfaces, false, goal->getZone());
	const Bool fromBuilding = start->getType() == PathfindCell::CELL_OBSTACLE;
	// Cells below a new building have no zone until all zones are calculated again. Rather allow too much than too little then.
	if (startZone == 0 && (terrainOnly || fromBuilding))
		return true;
	if (goalZone == 0 && terrainOnly)
		return true;
	if (!terrainOnly && !fromBuilding && goal->getType() != PathfindCell::CELL_OBSTACLE)
		return startZone == goalZone;

	const auto withoutBuildings = [&](zoneStorageType zone)
	{
		return zones.getEffectiveTerrainZone(zones.getEffectiveZone(surfaces, false, zones.getEffectiveTerrainZone(zone)));
	};
	const zoneStorageType startTerrain = withoutBuildings(start->getZone());
	return (terrainOnly && startTerrain == 0) || startTerrain == withoutBuildings(goal->getZone());
}

// Pathfinder::checkPathCost: what the way between two places costs, or an endless amount if there is none within reach.
Int RouteSearch::costBetween(const Object *obj, const LocomotorSet &locomotorSet, const Coord3D *from, const Coord3D *to)
{
	const Int ENDLESS = 0x7fff0000;
	if (!m_map.m_isMapReady)
		return 0;
	Bool centerInCell;
	Int radius;
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	setUnit(obj, locomotorSet, radius, centerInCell);

	ICoord2D place;
	const PathfindLayerEnum goalLayer = TheTerrainLogic->getLayerForDestination(to);
	m_map.worldToCell(to, &place);
	const RouteId goal = idOf(goalLayer, place.x, place.y);
	const PathfindLayerEnum startLayer = TheTerrainLogic->getLayerForDestination(from);
	const Bool outside = m_map.worldToCell(from, &place);
	RouteId id = idOf(startLayer, place.x, place.y);
	if (outside || !id || !goal || !mayMoveTo(id, lookOf(id)))
		return ENDLESS;

	begin();
	setGoal(goal);
	start(id, place);
	Int count = 0;
	while (!m_queue.empty())
	{
		id = takeFirst(place);
		close(id);
		if (id == goal)
		{
			m_map.m_isTunneling = false;
			finish();
			return m_cells[id].total;
		}
		if (count > (Int)MAX_CELL_COUNT)
			continue;
		if (lookOf(id) & RouteTerrain::CONNECTS)
			changeLayer(id, place);

		const PathfindLayerEnum layer = layerOf(id);
		const uint8_t *turnCosts = s_turns.cost[m_links[id].turn];
		const UnsignedInt parentCost = m_cells[id].cost;
		Bool open[8] = { false };
		for (Int i = 0; i < 8; ++i)
		{
			const Int x = place.x + s_delta[i].x, y = place.y + s_delta[i].y;
			const RouteId next = idOf(layer, x, y);
			if (!next || (i >= 4 && !open[i - 4] && !open[(i - 3) & 3]))
				continue;
			const uint8_t look = lookOf(next);
			if (!mayMoveTo(next, look))
				continue;
			open[i] = true;
			++count;
			const uint32_t turn = turnOf(-s_delta[i].x, -s_delta[i].y);
			const UnsignedInt cost = parentCost + (i < 4 ? COST_ORTHOGONAL : COST_DIAGONAL) + turnCosts[turn] + (look & RouteTerrain::PINCHED ? COST_DIAGONAL : 0);
			RouteCell &cell = touch(next);
			cell.state &= ~RouteCell::BLOCKED_BY_ALLY;
			if ((cell.state & RouteCell::LISTED) && cell.cost <= cost)
			{
				keep(next, true);
				continue;
			}
			const uint16_t shortCost = static_cast<uint16_t>(cost);
			list(next, id, turn, shortCost, static_cast<uint16_t>(shortCost + estimate(x, y)));
			keep(next, true);
		}
	}
	m_map.m_isTunneling = false;
	finish();
	return ENDLESS;
}

// Pathfinder::checkForAdjust: whether the unit can be sent to this cell instead of dest. dest changes only if it can.
// groupDest: where the group of the unit goes; the unit may not have a long way from there.
Bool RouteSearch::adjustTo(Object *obj, const LocomotorSet &locomotorSet, Bool human, const ICoord2D &at, PathfindLayerEnum layer,
	Int radius, Bool centerInCell, Coord3D *dest, const Coord3D *groupDest)
{
	const PathfindCell *cell = m_map.getCell(layer, at.x, at.y);
	const IRegion2D &e = m_map.m_logicalExtent;
	if (!cell || cell->getType() == PathfindCell::CELL_CLIFF || (human && (at.x < e.lo.x || at.y < e.lo.y || at.x > e.hi.x || at.y > e.hi.y)))
		return false;
	if (!mayStay(obj, layer, at.x, at.y, radius, centerInCell))
		return false;
	Coord3D place;
	m_map.adjustCoordToCell(at.x, at.y, centerInCell, place, cell->getLayer());
	if (!obj->isKindOf(KINDOF_AIRCRAFT))
	{
		// The original reads variables it never set for a group near a bridge. This mode reproduces the values they usually had.
		m_map.m_tightenPathInitMode = groupDest ? Pathfinder::TightenPathInitMode_BridgeHeight : Pathfinder::TightenPathInitMode_None;
		const Bool reachable = (!isConnected(locomotorSet, obj->getPosition(), dest, false) && isConnected(locomotorSet, dest, &place, false))
			|| isConnected(locomotorSet, obj->getPosition(), &place, false);
		m_map.m_tightenPathInitMode = Pathfinder::TightenPathInitMode_None;
		if (!reachable)
			return false;
	}
	if (groupDest)
	{
		pullTowards(obj, locomotorSet, &place, groupDest);
		const Int cost = costBetween(obj, locomotorSet, groupDest, &place);
		const Int dx = IABS(groupDest->x - place.x), dy = IABS(groupDest->y - place.y);
		if (1.4f * (dx + dy) < cost)
			return false;
	}
	*dest = place;
	return true;
}

// Pathfinder::tightenPath: moves a place as close as possible to another one, on the line between them.
void RouteSearch::pullTowards(Object *obj, const LocomotorSet &locomotorSet, Coord3D *place, const Coord3D *to)
{
	Bool centerInCell;
	Int radius;
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	m_map.m_tightenPathInitMode = Pathfinder::TightenPathInitMode_CalcCoordinates;
	const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(place);
	m_map.m_tightenPathInitMode = Pathfinder::TightenPathInitMode_None;
	Coord3D closest = m_map.m_tightenPathCoords;
	Bool found = false;
	walkLine(*place, *to, layer, [&](const ICoord2D &at, const PathfindCell *cell, const PathfindCell *previous)
	{
		if (previous && cell->getLayer() == layer && adjustTo(obj, locomotorSet, true, at, layer, radius, centerInCell, &closest, nullptr))
			found = true;
		return true;
	});
	if (found)
		*place = closest;
}

Bool RouteSearch::adjustDestination(Object *obj, const LocomotorSet &locomotorSet, Coord3D *dest, const Coord3D *groupDest)
{
	if (obj->isKindOf(KINDOF_PROJECTILE))
		return true;
	const Player *player = obj->getControllingPlayer();
	const Bool human = !(player && player->getPlayerType() == PLAYER_COMPUTER);
	Int radius;
	Bool centerInCell;
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	ICoord2D cell;
	cellAt(*dest, centerInCell, cell);
	const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(groupDest ? groupDest : dest);
	m_map.m_tightenPathCoords.zero();
	const auto accept = [&](const ICoord2D &at) { return adjustTo(obj, locomotorSet, human, at, layer, radius, centerInCell, dest, groupDest); };
	return accept(cell) || findAround(cell, accept) || (groupDest && adjustDestination(obj, locomotorSet, dest, nullptr));
}

Bool RouteSearch::adjustToLandingDestination(Object *obj, Coord3D *dest)
{
	Region3D extent;
	TheTerrainLogic->getMaximumPathfindExtent(&extent);
	if (!extent.containsWithin(dest->asCoord2D()) && !extent.containsWithin(obj->getPosition()->asCoord2D()))
		return true; // a script lets it fly outside of the map
	Int radius;
	Bool centerInCell;
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	ICoord2D cell;
	cellAt(*dest, centerInCell, cell);
	const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(dest);
	const auto accept = [&](const ICoord2D &at)
	{
		const PathfindCell *c = m_map.getCell(layer, at.x, at.y);
		if (!c || c->getType() == PathfindCell::CELL_CLIFF || c->getType() == PathfindCell::CELL_WATER || !mayStay(nullptr, layer, at.x, at.y, radius, centerInCell))
			return false;
		m_map.adjustCoordToCell(at.x, at.y, centerInCell, *dest, c->getLayer());
		return true;
	};
	return accept(cell) || findAround(cell, accept);
}

Bool RouteSearch::adjustTargetDestination(const Object *obj, const Object *target, const Coord3D *targetPos, const Weapon *weapon, Coord3D *dest)
{
	Int radius;
	Bool centerInCell;
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	ICoord2D cell;
	if (!cellAt(*dest, centerInCell, cell))
		return false;
	const auto accept = [&](const ICoord2D &at)
	{
		if (!mayStay(obj, LAYER_GROUND, at.x, at.y, radius, centerInCell))
			return false;
		Coord3D place;
		m_map.adjustCoordToCell(at.x, at.y, centerInCell, place, LAYER_GROUND);
		if (!weapon->isGoalPosWithinAttackRange(obj, &place, target, targetPos))
			return false;
		*dest = place;
		return true;
	};
	return accept(cell) || findAround(cell, accept);
}

// To a place in the zone of the unit. dest can change without success.
Bool RouteSearch::adjustToPossibleDestination(Object *obj, const LocomotorSet &locomotorSet, Coord3D *dest)
{
	Int radius;
	Bool centerInCell;
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	ICoord2D cell;
	if (!cellAt(*dest, centerInCell, cell))
		return false;
	const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(dest);
	const PathfindCell *start = m_map.getClippedCell(obj->getLayer(), obj->getPosition());
	const PathfindZoneManager &zones = m_map.m_zoneManager;
	const Bool crusher = obj->getCrusherLevel() > 0, fromBuilding = start->getType() == PathfindCell::CELL_OBSTACLE;
	const auto effective = [&](zoneStorageType zone) { return zones.getEffectiveZone(locomotorSet.getValidSurfaces(), crusher, zone); };
	zoneStorageType zone = effective(start->getZone());
	if (fromBuilding)
		zone = effective(zones.getEffectiveTerrainZone(zone));

	if (effective(m_map.getCell(layer, cell.x, cell.y)->getZone()) == zone && mayStay(obj, layer, cell.x, cell.y, radius, centerInCell))
		return true;
	return findAround(cell, [&](const ICoord2D &at)
	{
		const PathfindCell *c = m_map.getCell(layer, at.x, at.y);
		if (!c || c->getType() == PathfindCell::CELL_OBSTACLE || c->getType() == PathfindCell::CELL_IMPASSABLE || c->getType() == PathfindCell::CELL_BRIDGE_IMPASSABLE)
			return false;
		const zoneStorageType here = effective(c->getZone());
		if ((fromBuilding ? zones.getEffectiveTerrainZone(here) : here) != zone)
			return false;
		m_map.adjustCoordToCell(at.x, at.y, centerInCell, *dest, layer);
		return mayStay(obj, layer, at.x, at.y, radius, centerInCell) != 0;
	});
}

// Where a unit that comes to rest at pos should stand: there or in one of the cells around, whichever is the least taken.
void RouteSearch::snapClosestGoalPosition(Object *obj, Coord3D *pos)
{
	Int radius;
	Bool centerInCell;
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(pos);
	ICoord2D cell;
	cellAt(*pos, centerInCell, cell);
	m_map.adjustCoordToCell(cell.x, cell.y, centerInCell, *pos, LAYER_GROUND);
	if (mayStay(obj, layer, cell.x, cell.y, radius, centerInCell))
		return;
	const auto tryAll = [&](auto &&accept)
	{
		for (Int x = cell.x - 1; x <= cell.x + 1; ++x)
			for (Int y = cell.y - 1; y <= cell.y + 1; ++y)
				if (accept(x, y))
				{
					m_map.adjustCoordToCell(x, y, centerInCell, *pos, layer);
					return true;
				}
		return false;
	};
	if (tryAll([&](Int x, Int y) { return mayStay(obj, layer, x, y, radius, centerInCell); }) || radius > 0)
		return;
	const auto isNoGoal = [&](Int x, Int y)
	{
		const PathfindCell *c = m_map.getCell(layer, x, y);
		return c && (c->getGoalUnit() == INVALID_ID || c->getGoalUnit() == obj->getID());
	};
	const auto isNotTaken = [&](Int x, Int y)
	{
		const PathfindCell *c = m_map.getCell(layer, x, y);
		return c && c->getFlags() != PathfindCell::UNIT_PRESENT_FIXED;
	};
	if (!tryAll(isNoGoal))
		tryAll(isNotTaken);
}

// -------- the calls of Pathfinder --------

template <typename New, typename Old>
Bool RouteSearch::adjust(const char *what, Coord3D *pos, New &&byNew, Old &&byOld)
{
	if (TheRouteMode == ROUTES_NEW && !s_useFixedPathfinding)
		return byNew();
	if (TheRouteMode != ROUTES_COMPARED || s_useFixedPathfinding || m_comparing)
		return byOld();
	struct State
	{
		Coord3D pos, coords;
		Int cells, tunneling;
	};
	const auto state = [&] { return State{ *pos, m_map.m_tightenPathCoords, m_map.m_cumulativeCellsAllocated, m_map.m_isTunneling }; };
	const State before = state();
	m_comparing = true;
	m_keptValues.clear();
	const Bool now = byNew();
	m_comparing = false;
	const State after = state();
	*pos = before.pos;
	m_map.m_tightenPathCoords = before.coords;
	m_map.m_cumulativeCellsAllocated = before.cells;
	m_map.m_isTunneling = before.tunneling;
	const Bool old = byOld();
	const State oldAfter = state();
	stopIfRoutesDiffer(what, old, now);
	if (memcmp(&after, &oldAfter, sizeof(State)) != 0)
	{
		printf("  %g %g %g cells %d tunneling %d, and %g %g %g cells %d tunneling %d, from %g %g\n", oldAfter.pos.x, oldAfter.pos.y, oldAfter.pos.z, oldAfter.cells, oldAfter.tunneling,
			after.pos.x, after.pos.y, after.pos.z, after.cells, after.tunneling, before.pos.x, before.pos.y);
		stopRoutes(what, 0, 1);
	}
	if (!checkKeptValues())
		stopRoutes(what, 0, 2);
	static unsigned count = 0, changed = 0;
	changed += memcmp(&before.pos, &after.pos, sizeof(Coord3D)) != 0;
	if (++count % 2000 == 0)
		printf("ROUTES compared: %u adjusted places, %u of them moved, all the same\n", count, changed);
	return old;
}

Bool Pathfinder::adjustDestination(Object *obj, const LocomotorSet &locomotorSet, Coord3D *dest, const Coord3D *groupDest)
{
	return m_routes->adjust("adjustDestination", dest, [&] { return m_routes->adjustDestination(obj, locomotorSet, dest, groupDest); },
		[&] { return oldAdjustDestination(obj, locomotorSet, dest, groupDest); });
}

Bool Pathfinder::adjustToLandingDestination(Object *obj, Coord3D *dest)
{
	return m_routes->adjust("adjustToLandingDestination", dest, [&] { return m_routes->adjustToLandingDestination(obj, dest); },
		[&] { return oldAdjustToLandingDestination(obj, dest); });
}

Bool Pathfinder::adjustTargetDestination(const Object *obj, const Object *target, const Coord3D *targetPos, const Weapon *weapon, Coord3D *dest)
{
	return m_routes->adjust("adjustTargetDestination", dest, [&] { return m_routes->adjustTargetDestination(obj, target, targetPos, weapon, dest); },
		[&] { return oldAdjustTargetDestination(obj, target, targetPos, weapon, dest); });
}

Bool Pathfinder::adjustToPossibleDestination(Object *obj, const LocomotorSet &locomotorSet, Coord3D *dest)
{
	return m_routes->adjust("adjustToPossibleDestination", dest, [&] { return m_routes->adjustToPossibleDestination(obj, locomotorSet, dest); },
		[&] { return oldAdjustToPossibleDestination(obj, locomotorSet, dest); });
}

void Pathfinder::snapClosestGoalPosition(Object *obj, Coord3D *pos)
{
	m_routes->adjust("snapClosestGoalPosition", pos, [&] { m_routes->snapClosestGoalPosition(obj, pos); return true; },
		[&] { oldSnapClosestGoalPosition(obj, pos); return true; });
}

Bool Pathfinder::clientSafeQuickDoesPathExist(const LocomotorSet &locomotorSet, const Coord3D *from, const Coord3D *to)
{
	if (TheRouteMode == ROUTES_NEW)
		return m_routes->isConnected(locomotorSet, from, to, false);
	const Bool old = oldQuickDoesPathExist(locomotorSet, from, to);
	if (TheRouteMode == ROUTES_COMPARED)
		stopIfRoutesDiffer("clientSafeQuickDoesPathExist", old, m_routes->isConnected(locomotorSet, from, to, false));
	return old;
}

Bool Pathfinder::clientSafeQuickDoesPathExistForUI(const LocomotorSet &locomotorSet, const Coord3D *from, const Coord3D *to)
{
	if (TheRouteMode == ROUTES_NEW)
		return m_routes->isConnected(locomotorSet, from, to, true);
	const Bool old = oldQuickDoesPathExistForUI(locomotorSet, from, to);
	if (TheRouteMode == ROUTES_COMPARED)
		stopIfRoutesDiffer("clientSafeQuickDoesPathExistForUI", old, m_routes->isConnected(locomotorSet, from, to, true));
	return old;
}
