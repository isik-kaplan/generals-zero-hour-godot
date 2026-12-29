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

// Units on the cells of the map: whether one can pass or stop somewhere, and which cells it stands in or is heading for.

#include "PreRTS.h"
#include "routes/RouteSearch.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

#include <cstring>

// The cells below a unit, column by column.
struct RouteSearch::Window
{
	Int x, y, count;
	Window(Int centerX, Int centerY, Int radius, Bool centerInCell) : x(centerX - radius), y(centerY - radius), count(2 * radius + (centerInCell ? 1 : 0)) {}
	Bool isInside(const IRegion2D &e) const { return x >= e.lo.x && x + count - 1 <= e.hi.x && y >= e.lo.y && y + count - 1 <= e.hi.y; }
};

// What obj thinks of the unit with this number.
RouteSearch::KnownUnit RouteSearch::meet(const Object *obj, ObjectID id) const
{
	KnownUnit known;
	known.id = id;
	known.search = m_search;
	known.unit = TheGameLogic->findObjectByID(id);
	if (known.unit)
		known.is = KnownUnit::THERE | (obj->getRelationship(known.unit) == ALLIES ? KnownUnit::ALLY : 0) | (known.unit->getAIUpdateInterface() ? KnownUnit::CAN_THINK : 0)
			| (obj->isKindOf(KINDOF_INFANTRY) && known.unit->isKindOf(KINDOF_INFANTRY) ? KnownUnit::BOTH_INFANTRY : 0);
	return known;
}

// Pathfinder::checkForMovement: who is in the way of a unit in the middle of (x, y)? The answer is a set of RouteCell::MAY_PASS,
// ALLY_MOVING and so on. searching: whether this is the unit of the search
// that goes on; it meets the same few units again and again.
uint8_t RouteSearch::findUnitsInWay(const Object *obj, PathfindLayerEnum layer, Int x, Int y, Int radius, Bool centerInCell, Look look, Bool searching)
{
	if (!obj)
		return RouteCell::MAY_PASS;
	const Window w(x, y, radius, centerInCell);
	const Bool ground = layer == LAYER_GROUND && w.isInside(m_map.m_extent);
	const AIUpdateInterface *ai = obj->getAIUpdateInterface();
	const ObjectID self = obj->getID(), ignored = ai ? ai->getIgnoredObstacleID() : INVALID_ID;

	uint8_t found = 0;
	ObjectID previousID = INVALID_ID; // most often a unit stands in several of the cells
	PathfindCell::CellFlags previousFlags = PathfindCell::NO_UNITS;
	for (Int i = w.x; i < w.x + w.count; ++i)
	{
		uint64_t units = !ground ? (uint64_t(1) << w.count) - 1
			: look == ONLY_STANDING ? ThePathfindUnitBits.getStanding(i, w.y, w.count) : ThePathfindUnitBits.get(i, w.y, w.count);
		for (; units; units &= units - 1)
		{
			const Int j = w.y + std::countr_zero(units);
			const PathfindCell *cell = ground ? &m_map.m_map[i][j] : m_map.getCell(layer, i, j);
			if (!cell)
				return found; // the edge of the map
			const PathfindCell::CellFlags flags = cell->getFlags();
			if (flags == PathfindCell::NO_UNITS)
				continue;
			if (flags == PathfindCell::UNIT_GOAL || flags == PathfindCell::UNIT_GOAL_OTHER_MOVING)
				found |= RouteCell::ALLY_GOAL;
			const ObjectID id = cell->getPosUnit();
			if (flags == PathfindCell::UNIT_GOAL || id == self || id == ignored || (id == previousID && flags == previousFlags))
				continue;
			previousID = id;
			previousFlags = flags;

			KnownUnit local;
			KnownUnit &known = searching ? m_knownUnits[id % KNOWN_UNITS] : local;
			if (!searching || known.search != m_search || known.id != id)
				known = meet(obj, id);
			if (!(known.is & KnownUnit::THERE))
				continue;
			const Bool ally = known.is & KnownUnit::ALLY;
			if (flags != PathfindCell::UNIT_PRESENT_FIXED)
			{
				if (ally)
					found |= RouteCell::ALLY_MOVING;
				if (look != MOVING_TOO)
					continue;
			}
			if (known.is & KnownUnit::BOTH_INFANTRY)
				continue; // infantry walks through infantry
			if (ally)
			{
				if (!(known.is & KnownUnit::CAN_THINK))
					return found;
				found |= RouteCell::ALLY_FIXED;
				if (look == ONLY_STANDING)
					return found;
				continue;
			}
			if (!(known.is & KnownUnit::CRUSH_KNOWN))
				known.is |= KnownUnit::CRUSH_KNOWN | (obj->canCrushOrSquish(known.unit, TEST_CRUSH_OR_SQUISH) ? KnownUnit::CAN_CRUSH : 0);
			if (known.is & KnownUnit::CAN_CRUSH)
				continue;
			found |= RouteCell::ENEMY_FIXED;
			if (look == ONLY_STANDING)
				return found;
		}
	}
	return found | RouteCell::MAY_PASS;
}

// Pathfinder::checkDestination: whether a unit can stay in the middle of (x, y), without taking the goal of another one.
// Without a unit: whether nobody is there.
Bool RouteSearch::findMayStay(const Object *obj, PathfindLayerEnum layer, Int x, Int y, Int radius, Bool centerInCell)
{
	const Window w(x, y, radius, centerInCell);
	if (layer == LAYER_GROUND && w.isInside(m_map.m_extent))
	{
		// Types from 4 on are obstacles and other places without a way; all cells with a unit, goal or obstacle have a record.
		const uint64_t bad = (~uint64_t(0) >> (64 - 8 * w.count)) & (0x0101010101010101ull * (RouteTerrain::KEPT | 0x04));
		uint64_t all = 0;
		const uint8_t *look = m_look + groundId(w.x, w.y);
		for (Int i = 0; i < w.count; ++i, look += size_t(1) << m_shift)
		{
			uint64_t cells;
			memcpy(&cells, look, sizeof(cells));
			all |= cells;
		}
		if (!(all & bad))
			return true;
	}

	const AIUpdateInterface *ai = obj ? obj->getAIUpdateInterface() : nullptr;
	const ObjectID self = ai ? obj->getID() : INVALID_ID, ignored = ai ? ai->getIgnoredObstacleID() : INVALID_ID;
	const Bool aircraft = ai && ai->isAircraftThatAdjustsDestination();
	for (Int i = w.x; i < w.x + w.count; ++i)
		for (Int j = w.y; j < w.y + w.count; ++j)
		{
			const PathfindCell *cell = m_map.getCell(layer, i, j);
			if (!cell)
				return false;
			if (aircraft)
			{
				if (cell->isAircraftGoal() && cell->getGoalAircraft() != self)
					return false;
				continue;
			}
			if (cell->getType() == PathfindCell::CELL_OBSTACLE)
			{
				if (!cell->isObstaclePresent(ignored))
					return false;
				continue;
			}
			if (cell->getType() == PathfindCell::CELL_IMPASSABLE || cell->getType() == PathfindCell::CELL_BRIDGE_IMPASSABLE)
				return false;
			const ObjectID owner = cell->getGoalUnit();
			if (cell->getFlags() == PathfindCell::NO_UNITS || owner == self || owner == ignored || owner == INVALID_ID)
				continue;
			if (!obj)
				return false;
			Object *unit = TheGameLogic->findObjectByID(owner);
			if (!unit)
				continue;
			if (obj->getRelationship(unit) == ALLIES)
				return false;
			if (cell->getFlags() == PathfindCell::UNIT_PRESENT_FIXED && !obj->canCrushOrSquish(unit, TEST_CRUSH_OR_SQUISH))
				return false;
		}
	return true;
}

uint8_t RouteSearch::unitsInWay(const Object *obj, PathfindLayerEnum layer, Int x, Int y, Int radius, Bool centerInCell, Look look, Bool searching)
{
	const uint8_t found = findUnitsInWay(obj, layer, x, y, radius, centerInCell, look, searching);
	if (TheRouteMode == ROUTES_COMPARED)
	{
		TCheckMovementInfo info;
		info.cell.x = x;
		info.cell.y = y;
		info.layer = layer;
		info.radius = radius;
		info.centerInCell = centerInCell;
		info.considerTransient = look == MOVING_TOO;
		info.acceptableSurfaces = 0;
		const Bool pass = m_map.checkForMovement(obj, info);
		const uint8_t old = static_cast<uint8_t>((pass ? RouteCell::MAY_PASS : 0) | (info.allyMoving ? RouteCell::ALLY_MOVING : 0) | (info.allyGoal ? RouteCell::ALLY_GOAL : 0)
			| (info.enemyFixed ? RouteCell::ENEMY_FIXED : 0) | (info.allyFixedCount > 0 ? RouteCell::ALLY_FIXED : 0));
		if (look == ONLY_STANDING)
			stopIfRoutesDiffer("checkForMovement, on a line", isFree(old), isFree(found));
		else
			stopIfRoutesDiffer("checkForMovement", old, found);
	}
	return found;
}

Bool RouteSearch::mayStay(const Object *obj, PathfindLayerEnum layer, Int x, Int y, Int radius, Bool centerInCell)
{
	const Bool may = findMayStay(obj, layer, x, y, radius, centerInCell);
	if (TheRouteMode == ROUTES_COMPARED)
		stopIfRoutesDiffer("checkDestination", m_map.checkDestination(obj, x, y, layer, radius, centerInCell), may);
	return may;
}

// -------- where units are and where they go --------

std::vector<PlaceChange> *TheRoutePlaceChanges = nullptr;

struct RouteSearch::Places
{
	std::vector<PlaceChange> changes;	///< only while comparing
	ICoord2D goalCell, currentCell;
	Int goalLayer;

	explicit Places(const Object *obj) : goalCell{ 0, 0 }, currentCell{ 0, 0 }, goalLayer(obj->getDestinationLayer())
	{
		if (const AIUpdateInterface *ai = obj->getAIUpdateInterface())
		{
			goalCell = *ai->getPathfindGoalCell();
			currentCell = *ai->getCurPathfindCell();
		}
	}
	bool operator==(const Places &o) const
	{
		return changes == o.changes && goalCell.x == o.goalCell.x && goalCell.y == o.goalCell.y && currentCell.x == o.currentCell.x && currentCell.y == o.currentCell.y
			&& goalLayer == o.goalLayer;
	}
};

void RouteSearch::changePlace(PathfindCell *cell, PlaceChange::Kind kind, ObjectID id, Int x, Int y)
{
	if (m_planned)
	{
		m_planned->changes.push_back(PlaceChange{ cell, kind, id });
		return;
	}
	ICoord2D place;
	place.x = x;
	place.y = y;
	if (kind == PlaceChange::GOAL)
		cell->setGoalUnit(id, place);
	else if (kind == PlaceChange::AIRCRAFT_GOAL)
		cell->setGoalAircraft(id, place);
	else
		cell->setPosUnit(id, place);
}

// In which cell a unit is that is at pos, or whose goal is there: the middle one, or the one right above the middle.
static ICoord2D cellFor(const Coord3D *pos, Bool centerInCell)
{
	const Real half = centerInCell ? 0.0f : 0.5f;
	ICoord2D cell;
	cell.x = REAL_TO_INT_FLOOR(half + pos->x / PATHFIND_CELL_SIZE_F);
	cell.y = REAL_TO_INT_FLOOR(half + pos->y / PATHFIND_CELL_SIZE_F);
	return cell;
}

void RouteSearch::setCells(const Object *obj, PathfindLayerEnum layer, const ICoord2D &at, Int radius, Bool centerInCell, PlaceChange::Kind kind)
{
	// At the end of a bridge a unit is on the bridge and on the ground.
	const Bool onLayer = layer != LAYER_GROUND;
	const Bool onGround = !onLayer || TheTerrainLogic->objectInteractsWithBridgeEnd(const_cast<Object *>(obj), layer);
	const Window w(at.x, at.y, radius, centerInCell);
	for (Int x = w.x; x < w.x + w.count; ++x)
		for (Int y = w.y; y < w.y + w.count; ++y)
		{
			PathfindCell *ground = m_map.getCell(LAYER_GROUND, x, y);
			if (!ground)
				continue;
			PathfindCell *cell = onLayer ? m_map.getCell(layer, x, y) : ground;
			changePlace(cell, kind, obj->getID(), x, y);
			if (onGround && cell != ground)
				changePlace(ground, kind, obj->getID(), x, y);
		}
}

void RouteSearch::updateGoal(Object *obj, const Coord3D *newGoal, PathfindLayerEnum layer)
{
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (obj->isKindOf(KINDOF_IMMOBILE) || !ai)
		return;
	const Bool onGround = ai->isDoingGroundMovement();
	const Bool unmannedHelicopter = !onGround && obj->isKindOf(KINDOF_PRODUCED_AT_HELIPAD) && obj->isDisabledByType(DISABLED_UNMANNED); // is on the ground
	if (!onGround && !unmannedHelicopter)
	{
		updateAircraftGoal(obj, newGoal);
		return;
	}
	Bool centerInCell;
	Int radius;
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	const ICoord2D cell = cellFor(newGoal, centerInCell), old = *ai->getPathfindGoalCell();
	if (obj->getDestinationLayer() == layer && cell.x == old.x && cell.y == old.y)
		return;
	removeGoal(obj);
	if (m_planned)
	{
		m_planned->goalLayer = layer;
		m_planned->goalCell = cell;
	}
	else
	{
		obj->setDestinationLayer(layer);
		ai->setPathfindGoalCell(cell);
	}
	setCells(obj, layer, cell, radius, centerInCell, PlaceChange::GOAL);
}

void RouteSearch::updateAircraftGoal(Object *obj, const Coord3D *newGoal)
{
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (obj->isKindOf(KINDOF_IMMOBILE) || !ai)
		return;
	removeGoal(obj);
	if (ai->isDoingGroundMovement() || !ai->isAircraftThatAdjustsDestination())
		return;
	Bool centerInCell;
	Int radius;
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	const ICoord2D cell = cellFor(newGoal, centerInCell);
	if (cell.x == -1 && cell.y == -1)
		return;
	if (m_planned)
		m_planned->goalCell = cell;
	else
		ai->setPathfindGoalCell(cell);
	setCells(obj, LAYER_GROUND, cell, radius, centerInCell, PlaceChange::AIRCRAFT_GOAL);
}

void RouteSearch::removeGoal(Object *obj)
{
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (obj->isKindOf(KINDOF_IMMOBILE) || !ai)
		return;
	const ICoord2D old = *ai->getPathfindGoalCell();
	if (old.x == -1 && old.y == -1)
		return;
	ICoord2D none;
	none.x = none.y = -1;
	if (m_planned)
		m_planned->goalCell = none;
	else
		ai->setPathfindGoalCell(none);
	if (old.x < 0 || old.y < 0)
		return;

	Bool centerInCell;
	Int radius;
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	const Window w(old.x, old.y, std::max(radius, 1), centerInCell); // at least one more cell than was set
	const ObjectID id = obj->getID();
	const PathfindLayerEnum layer = obj->getDestinationLayer();
	for (Int x = w.x; x < w.x + w.count; ++x)
		for (Int y = w.y; y < w.y + w.count; ++y)
		{
			PathfindCell *ground = m_map.getCell(LAYER_GROUND, x, y);
			if (!ground)
				continue;
			if (ground->getGoalUnit() == id)
				changePlace(ground, PlaceChange::GOAL, INVALID_ID, x, y);
			if (ground->getGoalAircraft() == id)
				changePlace(ground, PlaceChange::AIRCRAFT_GOAL, INVALID_ID, x, y);
			PathfindCell *cell = layer != LAYER_GROUND ? m_map.getCell(layer, x, y) : ground;
			if (cell != ground && cell->getGoalUnit() == id)
				changePlace(cell, PlaceChange::GOAL, INVALID_ID, x, y);
		}
}

void RouteSearch::clearCells(const Object *obj, const ICoord2D &at, Int radius, Bool centerInCell)
{
	if (at.x < 0 || at.y < 0)
		return;
	const Window w(at.x, at.y, radius, centerInCell);
	const PathfindLayerEnum layer = obj->getLayer();
	for (Int x = w.x; x < w.x + w.count; ++x)
		for (Int y = w.y; y < w.y + w.count; ++y)
		{
			PathfindCell *ground = m_map.getCell(LAYER_GROUND, x, y);
			if (!ground)
				continue;
			PathfindCell *cell = layer != LAYER_GROUND ? m_map.getCell(layer, x, y) : ground;
			if (cell != ground && cell->getPosUnit() == obj->getID())
				changePlace(cell, PlaceChange::POSITION, INVALID_ID, x, y);
			if (ground->getPosUnit() == obj->getID())
				changePlace(ground, PlaceChange::POSITION, INVALID_ID, x, y);
		}
}

void RouteSearch::updatePos(Object *obj, const Coord3D *newPos)
{
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (obj->isKindOf(KINDOF_IMMOBILE) || !m_map.m_isMapReady || !ai)
		return;
	const ICoord2D old = *ai->getCurPathfindCell();
	if (!ai->isDoingGroundMovement())
	{
		if (old.x >= 0 && old.y >= 0)
			removePos(obj);
		return;
	}
	Bool centerInCell;
	Int radius;
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	const ICoord2D cell = cellFor(newPos, centerInCell);
	if (cell.x == old.x && cell.y == old.y)
		return;
	if (m_planned)
		m_planned->currentCell = cell;
	else
		ai->setCurPathfindCell(cell);
	clearCells(obj, old, radius, centerInCell);
	setCells(obj, obj->getLayer(), cell, radius, centerInCell, PlaceChange::POSITION);
}

void RouteSearch::removePos(Object *obj)
{
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (obj->isKindOf(KINDOF_IMMOBILE) || !m_map.m_isMapReady || !ai)
		return;
	const ICoord2D old = *ai->getCurPathfindCell();
	ICoord2D none;
	none.x = none.y = -1;
	if (m_planned)
		m_planned->currentCell = none;
	else
		ai->setCurPathfindCell(none);
	Bool centerInCell;
	Int radius;
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	clearCells(obj, old, radius, centerInCell);
}

// Asks the new code, the old code or both. When comparing, the new code only writes down what it would change.
template <typename New, typename Old>
void RouteSearch::place(const char *what, Object *obj, New &&byNew, Old &&byOld)
{
	if (TheRouteMode == ROUTES_NEW)
	{
		byNew();
		return;
	}
	if (TheRouteMode == ROUTES_OLD || m_planned || TheRoutePlaceChanges)
	{
		byOld();
		return;
	}
	Places now(obj);
	m_planned = &now;
	byNew();
	m_planned = nullptr;
	std::vector<PlaceChange> changes;
	TheRoutePlaceChanges = &changes;
	byOld();
	TheRoutePlaceChanges = nullptr;
	Places old(obj);
	// Where a bridge has no cell the original changes the cell of the ground twice.
	for (const PlaceChange &change : changes)
		if (old.changes.empty() || !(old.changes.back() == change))
			old.changes.push_back(change);
	if (!(old == now))
		stopRoutes(what, static_cast<Int>(old.changes.size()), static_cast<Int>(now.changes.size()));
	static unsigned count = 0, changed = 0;
	changed += !changes.empty();
	if (++count % 100000 == 0)
		printf("ROUTES compared: %u updates of places, %u changed cells, all the same\n", count, changed);
}

void Pathfinder::updateGoal(Object *obj, const Coord3D *newGoalPos, PathfindLayerEnum layer)
{
	m_routes->place("updateGoal", obj, [&] { m_routes->updateGoal(obj, newGoalPos, layer); }, [&] { oldUpdateGoal(obj, newGoalPos, layer); });
}

void Pathfinder::updateAircraftGoal(Object *obj, const Coord3D *newGoalPos)
{
	m_routes->place("updateAircraftGoal", obj, [&] { m_routes->updateAircraftGoal(obj, newGoalPos); }, [&] { oldUpdateAircraftGoal(obj, newGoalPos); });
}

void Pathfinder::removeGoal(Object *obj)
{
	m_routes->place("removeGoal", obj, [&] { m_routes->removeGoal(obj); }, [&] { oldRemoveGoal(obj); });
}

void Pathfinder::updatePos(Object *obj, const Coord3D *newPos)
{
	m_routes->place("updatePos", obj, [&] { m_routes->updatePos(obj, newPos); }, [&] { oldUpdatePos(obj, newPos); });
}

void Pathfinder::removePos(Object *obj)
{
	m_routes->place("removePos", obj, [&] { m_routes->removePos(obj); }, [&] { oldRemovePos(obj); });
}
