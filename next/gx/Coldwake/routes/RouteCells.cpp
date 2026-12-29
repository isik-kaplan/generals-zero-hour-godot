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

// What a cell remembers: its kind of terrain, the building on it, the unit on it and the units that are on their way to it.
// The original keeps the numbers in records from a pool that can run out; here every cell has its own place for them.

#include "PreRTS.h"
#include "routes/RouteSearch.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"

/// Whether the original has a record for this cell that outlives a search.
Bool PathfindCell::isKept() const
{
	return m_type == CELL_OBSTACLE || m_flags != NO_UNITS || m_aircraftGoal;
}

// What the original forgets when it takes the record away. A fence that is gone still counts as one until the unit on it has left.
void PathfindCell::forget()
{
	m_goalUnit = m_posUnit = m_goalAircraft = INVALID_ID;
	m_keptCost = 0;
	m_blockedByAlly = false;
	m_obstacleIsFence = false;
	m_obstacleIsTransparent = false;
	TheRouteTerrain.mark(this);
}

void PathfindCell::changeUnits(ObjectID goal, ObjectID pos)
{
	m_goalUnit = goal;
	m_posUnit = pos;
	setFlags(goal == INVALID_ID ? pos == INVALID_ID ? NO_UNITS : UNIT_PRESENT_MOVING : pos == INVALID_ID ? UNIT_GOAL : goal == pos ? UNIT_PRESENT_FIXED : UNIT_GOAL_OTHER_MOVING);
	if (!isKept())
		forget();
}

void PathfindCell::newSetPosUnit(ObjectID unit)
{
	if (unit == INVALID_ID || m_goalUnit == INVALID_ID || m_goalUnit != m_posUnit) // nobody takes the place of a unit that stands still
		changeUnits(m_goalUnit, unit);
}

void PathfindCell::newSetGoalAircraft(ObjectID unit)
{
	m_goalAircraft = unit;
	m_aircraftGoal = unit != INVALID_ID;
	if (!isKept())
		forget();
	TheRouteTerrain.mark(this);
}

Bool PathfindCell::newSetTypeAsObstacle(Object *obstacle, Bool isFence)
{
	if (m_type != CELL_CLEAR && m_type != CELL_IMPASSABLE)
		return false;
	const BodyModuleInterface *body = obstacle->getBodyModule();
	const Bool rubble = body && body->getDamageState() == BODY_RUBBLE;
	m_type = rubble ? CELL_RUBBLE : CELL_OBSTACLE;
	m_obstacleID = rubble ? INVALID_ID : obstacle->getID();
	if (!rubble)
	{
		m_obstacleIsFence = isFence;
		m_obstacleIsTransparent = obstacle->isKindOf(KINDOF_CAN_SEE_THROUGH_STRUCTURE);
	}
	else if (!isKept())
		forget();
	TheRouteTerrain.mark(this);
	return true;
}

Bool PathfindCell::newRemoveObstacle(const Object *obstacle)
{
	const Bool removed = m_obstacleID == obstacle->getID();
	if (removed || m_type == CELL_RUBBLE)
		m_type = CELL_CLEAR;
	if (removed)
	{
		m_obstacleID = INVALID_ID;
		if (!isKept())
			forget();
	}
	TheRouteTerrain.mark(this);
	return removed;
}

// Asks the new code, the old code or both. The old one keeps its numbers in m_info, the new one in the cell.
template <typename New, typename Old>
Bool PathfindCell::change(const char *what, New &&byNew, Old &&byOld)
{
	if (TheRouteMode == ROUTES_NEW)
		return byNew();
	if (TheRouteMode == ROUTES_OLD)
		return byOld();
	struct Look
	{
		Int type, flags, aircraftGoal, fence, transparent;
		ObjectID obstacle;
	};
	const auto look = [this] { return Look{ (Int)m_type, (Int)m_flags, (Int)m_aircraftGoal, (Int)m_obstacleIsFence, (Int)m_obstacleIsTransparent, m_obstacleID }; };
	const Look before = look();
	const Bool oldAnswer = byOld();
	const Look old = look();
	m_type = before.type;
	m_aircraftGoal = before.aircraftGoal;
	m_obstacleIsFence = before.fence;
	m_obstacleIsTransparent = before.transparent;
	m_obstacleID = before.obstacle;
	setFlags(static_cast<CellFlags>(before.flags));
	stopIfRoutesDiffer(what, oldAnswer, byNew());
	stopIfRoutesDiffer("type of a cell", old.type, m_type);
	stopIfRoutesDiffer("units of a cell", old.flags, m_flags);
	stopIfRoutesDiffer("aircraft of a cell", old.aircraftGoal, m_aircraftGoal);
	stopIfRoutesDiffer("record of a cell", m_info != nullptr, isKept());
	stopIfRoutesDiffer("goal unit", m_info ? m_info->m_goalUnitID : INVALID_ID, m_goalUnit);
	stopIfRoutesDiffer("unit", m_info ? m_info->m_posUnitID : INVALID_ID, m_posUnit);
	stopIfRoutesDiffer("goal aircraft", m_info ? m_info->m_goalAircraftID : INVALID_ID, m_goalAircraft);
	stopIfRoutesDiffer("obstacle", m_info ? m_info->m_obstacleID : INVALID_ID, m_obstacleID);
	stopIfRoutesDiffer("fence", m_info ? m_info->m_obstacleIsFence : 0, m_obstacleIsFence);
	stopIfRoutesDiffer("transparent obstacle", m_info ? m_info->m_obstacleIsTransparent : 0, m_obstacleIsTransparent);
	stopIfRoutesDiffer("cost of a cell", m_info ? m_info->m_costSoFar : 0, m_keptCost);
	stopIfRoutesDiffer("blocked by ally", m_info ? m_info->m_blockedByAlly : 0, m_blockedByAlly);
	static unsigned count = 0;
	if (++count % 1000000 == 0)
		printf("ROUTES compared: %u changes of cells, all the same\n", count);
	return oldAnswer;
}

static void note(const PathfindCell *cell, PlaceChange::Kind kind, ObjectID unit)
{
	if (TheRoutePlaceChanges)
		TheRoutePlaceChanges->push_back(PlaceChange{ cell, kind, unit });
}

void PathfindCell::setGoalUnit(ObjectID unit, const ICoord2D &pos)
{
	note(this, PlaceChange::GOAL, unit);
	change("setGoalUnit", [&] { changeUnits(unit, m_posUnit); return true; }, [&] { oldSetGoalUnit(unit, pos); return true; });
}

void PathfindCell::setPosUnit(ObjectID unit, const ICoord2D &pos)
{
	note(this, PlaceChange::POSITION, unit);
	change("setPosUnit", [&] { newSetPosUnit(unit); return true; }, [&] { oldSetPosUnit(unit, pos); return true; });
}

void PathfindCell::setGoalAircraft(ObjectID unit, const ICoord2D &pos)
{
	note(this, PlaceChange::AIRCRAFT_GOAL, unit);
	change("setGoalAircraft", [&] { newSetGoalAircraft(unit); return true; }, [&] { oldSetGoalAircraft(unit, pos); return true; });
}

Bool PathfindCell::setTypeAsObstacle(Object *obstacle, Bool isFence, const ICoord2D &pos)
{
	return change("setTypeAsObstacle", [&] { return newSetTypeAsObstacle(obstacle, isFence); }, [&] { return oldSetTypeAsObstacle(obstacle, isFence, pos); });
}

Bool PathfindCell::removeObstacle(Object *obstacle)
{
	return change("removeObstacle", [&] { return newRemoveObstacle(obstacle); }, [&] { return oldRemoveObstacle(obstacle); });
}

void PathfindCell::setType(CellType type)
{
	const auto byNew = [&]
	{
		m_type = m_obstacleID != INVALID_ID ? CELL_OBSTACLE : type;
		TheRouteTerrain.mark(this);
		return true;
	};
	change("setType", byNew, [&] { oldSetType(type); return true; });
}
