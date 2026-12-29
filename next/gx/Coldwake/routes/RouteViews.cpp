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

// What stands in the way of a shot or of an aircraft, and how wide the way is for a group.

#include "PreRTS.h"
#include "routes/RouteSearch.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"

static ObjectID slaverOf(const Object *obj)
{
	for (BehaviorModule **module = obj->getBehaviorModules(); *module; ++module)
		if (SlavedUpdateInterface *slaved = (*module)->getSlavedUpdateInterface())
			return slaved->getSlaverID();
	return INVALID_ID;
}

Bool RouteSearch::isAttackBlocked(const Object *attacker, const Coord3D &from, const Object *victim, const Coord3D &to)
{
	if (!TheAI->getAiData()->m_attackUsesLineOfSight || !attacker->isKindOf(KINDOF_ATTACK_NEEDS_LINE_OF_SIGHT))
		return false;
	// The terrain only counts for those who can move to a better place.
	const Weapon *weapon = attacker->isKindOf(KINDOF_IMMOBILE) ? nullptr : attacker->getCurrentWeapon();
	if (weapon)
	{
		if (weapon->isContactWeapon())
			return false;
		if (!(victim ? weapon->isClearGoalFiringLineOfSightTerrain(attacker, from, victim) : weapon->isClearGoalFiringLineOfSightTerrain(attacker, from, to)))
			return true;
	}

	PathfindLayerEnum layer = victim ? victim->getLayer() : LAYER_GROUND;
	const PathfindCell *victimCell = m_map.getCell(layer, &to);
	Int skip = 0;
	if (attacker->getLayer() != LAYER_GROUND)
	{
		skip = 3; // from a bridge or a wall one sees over its edge
		if (layer == LAYER_GROUND)
			layer = attacker->getLayer();
	}
	ObjectID allowed[6];
	Int count = 0;
	return !walkLine(from, to, layer, [&](const ICoord2D &, const PathfindCell *cell, const PathfindCell *)
	{
		if (skip > 0)
		{
			--skip;
			return true;
		}
		if (cell->getType() != PathfindCell::CELL_OBSTACLE || cell->isObstacleTransparent())
			return true;
		if (count == 0)
		{
			allowed[count++] = attacker->getID();
			allowed[count++] = slaverOf(attacker);
			allowed[count++] = attacker->getContainedBy() ? attacker->getContainedBy()->getID() : INVALID_ID;
			allowed[count++] = victimCell ? victimCell->getObstacleID() : INVALID_ID; // the victim can stand at the edge of another building
			allowed[count++] = victim ? victim->getID() : INVALID_ID;
			allowed[count++] = victim ? slaverOf(victim) : INVALID_ID;
		}
		return std::find(allowed, allowed + count, cell->getObstacleID()) != allowed + count && cell->getObstacleID() != INVALID_ID;
	});
}

Bool Pathfinder::isAttackViewBlockedByObstacle(const Object *attacker, const Coord3D &attackerPos, const Object *victim, const Coord3D &victimPos)
{
	if (TheRouteMode == ROUTES_NEW)
		return m_routes->isAttackBlocked(attacker, attackerPos, victim, victimPos);
	const Bool old = oldIsAttackViewBlockedByObstacle(attacker, attackerPos, victim, victimPos);
	if (TheRouteMode == ROUTES_COMPARED)
	{
		static unsigned count = 0, blocked = 0;
		stopIfRoutesDiffer("isAttackViewBlockedByObstacle", old, m_routes->isAttackBlocked(attacker, attackerPos, victim, victimPos));
		blocked += old;
		if (++count % 10000 == 0)
			printf("ROUTES compared: %u lines of fire, %u blocked, all the same\n", count, blocked);
	}
	return old;
}

Bool Pathfinder::isViewBlockedByObstacle(const Object *obj, const Object *objOther)
{
	return !objOther->isSignificantlyAboveTerrain() && isAttackViewBlockedByObstacle(obj, *obj->getPosition(), objOther, *objOther->getPosition());
}

// -------- how wide the way is --------

// The widest group, up to diameter, that fits around (x, y): two less at each try. 0 when the edge of the map is that near.
Int RouteSearch::widthAt(Bool crusher, Int x, Int y, PathfindLayerEnum layer, Int diameter) const
{
	const auto isOpen = [&](const PathfindCell &cell)
	{
		const PathfindCell::CellType type = cell.getType();
		if (type != PathfindCell::CELL_CLEAR && !(crusher && type == PathfindCell::CELL_OBSTACLE && cell.isObstacleFence()))
			return false;
		if (cell.getFlags() != PathfindCell::UNIT_PRESENT_FIXED || diameter < 2)
			return true;
		const Object *unit = TheGameLogic->findObjectByID(cell.getPosUnit());
		return !unit || unit->getCrushableLevel() <= (crusher ? 1 : 0);
	};
	for (;; diameter -= 2)
	{
		const Int radius = diameter / 2, last = radius == 0 ? 0 : 2 * radius - 1;
		Bool clear = true;
		for (Int i = 0; i <= last; ++i)
			for (Int j = 0; j <= last; ++j)
			{
				if (radius > 1 && (i == 0 || i == last) && (j == 0 || j == last))
					continue; // a corner
				const PathfindCell *cell = m_map.getCell(layer, x - radius + i, y - radius + j);
				if (!cell)
					return 0;
				clear = clear && isOpen(*cell);
				if (!clear)
					break; // the first cell of every other column is still looked at, for the edge of the map
			}
		if (clear)
			return radius == 0 ? 1 : 2 * radius;
		if (diameter < 2)
			return 0;
	}
}

Int Pathfinder::measureClearDiameter(Bool crusher, Int cellX, Int cellY, PathfindLayerEnum layer, Int pathDiameter)
{
	if (TheRouteMode == ROUTES_NEW)
		return m_routes->widthAt(crusher, cellX, cellY, layer, pathDiameter);
	const Int old = oldMeasureClearDiameter(crusher, cellX, cellY, layer, pathDiameter);
	if (TheRouteMode == ROUTES_COMPARED)
	{
		static unsigned count = 0;
		stopIfRoutesDiffer("clearCellForDiameter", old, m_routes->widthAt(crusher, cellX, cellY, layer, pathDiameter));
		if (TheRoutesCompareMore && count % 8 == 0) // also along the edges of the map, where battles hardly ever ask
		{
			const Int across = count / 8 % 12 - 2, columns = m_extent.hi.x + 1, rows = m_extent.hi.y + 1, width = count / 96 % 9;
			const Bool upright = count / 8 % 2, end = count / 16 % 2;
			const Int x = upright ? (end ? columns - across : across) : cellX, y = upright ? cellY : end ? rows - across : across;
			stopIfRoutesDiffer("clearCellForDiameter at the edge", oldMeasureClearDiameter(crusher, x, y, layer, width), m_routes->widthAt(crusher, x, y, layer, width));
		}
		if (++count % 1000000 == 0)
			printf("ROUTES compared: %u widths, all the same\n", count);
	}
	return old;
}

Bool Pathfinder::isGroundPathPassable(Bool isCrusher, const Coord3D &startWorld, PathfindLayerEnum startLayer, const Coord3D &endWorld, Int pathDiameter)
{
	const auto byNew = [&]
	{
		return m_routes->walkLine(startWorld, endWorld, startLayer, [&](const ICoord2D &at, const PathfindCell *cell, const PathfindCell *previous)
		{
			return clearCellForDiameter(isCrusher, at.x, at.y, cell->getLayer(), pathDiameter) == pathDiameter
				|| (previous && cell->getLayer() != LAYER_GROUND && previous->getLayer() == cell->getLayer());
		});
	};
	if (TheRouteMode == ROUTES_NEW)
		return byNew();
	const Bool old = oldIsGroundPathPassable(isCrusher, startWorld, startLayer, endWorld, pathDiameter);
	if (TheRouteMode == ROUTES_COMPARED)
		stopIfRoutesDiffer("isGroundPathPassable", old, byNew());
	return old;
}

// -------- aircraft --------

// A point beside a building, away from the line between two others.
static Coord3D besideBuilding(const Coord3D &from, const Coord3D &to, const Object *building, Real distance)
{
	const Coord3D &center = *building->getPosition();
	const Real dx = to.x - from.x, dy = to.y - from.y;
	const Real side = dx * (center.y - from.y) - dy * (center.x - from.x);
	Coord3D normal;
	normal.x = side > 0 ? dy : -dy;
	normal.y = side > 0 ? -dx : dx;
	normal.z = 0;
	normal.normalize();
	Coord3D result = center;
	result.x += normal.x * distance;
	result.y += normal.y * distance;
	return result;
}

static Real radiusAround(const Object *building)
{
	return building->getGeometryInfo().getBoundingCircleRadius() + 2 * PATHFIND_CELL_SIZE_F;
}

// Moves pos out of the circle around a building; false when it is outside already.
static Bool pushOut(Coord3D &pos, const Object *building, Real radius)
{
	const Coord3D &center = *building->getPosition();
	Coord2D delta;
	delta.x = pos.x - center.x;
	delta.y = pos.y - center.y;
	const Real distance = delta.length();
	if (!(distance <= radius * 0.98))
		return false;
	if (distance < 0.1)
		delta.x = 1;
	delta.normalize();
	delta.x *= radius;
	delta.y *= radius;
	pos.x = center.x + delta.x;
	pos.y = center.y + delta.y;
	return true;
}

// Three points around the first tall building between two nodes. The second node is moved when it is too near to it.
Bool RouteSearch::wayAroundBuilding(const PathNode *node, PathNode *next, ObjectID ignored, Coord3D around[3])
{
	Coord3D from = *node->getPosition(), to = *next->getPosition();
	for (Int tries = 0; tries < 2; ++tries)
	{
		const Object *building = nullptr;
		walkLine(from, to, LAYER_GROUND, [&](const ICoord2D &, const PathfindCell *cell, const PathfindCell *)
		{
			if (cell->getType() != PathfindCell::CELL_OBSTACLE)
				return true;
			const Object *obstacle = TheGameLogic->findObjectByID(cell->getObstacleID());
			if (obstacle && obstacle->isKindOf(KINDOF_AIRCRAFT_PATH_AROUND) && obstacle->getID() != ignored)
				building = obstacle;
			return building == nullptr;
		});
		if (!building)
			continue;
		const Real radius = radiusAround(building);
		if (pushOut(to, building, radius))
		{
			next->setPosition(&to);
			continue;
		}
		pushOut(from, building, radius);
		around[1] = besideBuilding(from, to, building, radius);
		around[0] = besideBuilding(from, around[1], building, radius);
		around[2] = besideBuilding(around[1], to, building, radius);
		return true;
	}
	return false;
}

// Aircraft fly straight, but around tall buildings.
Path *RouteSearch::aircraftPath(const Object *obj, const Coord3D *to)
{
	const AIUpdateInterface *ai = obj->getAI();
	const ObjectID ignored = ai ? ai->getBuildingToNotPathAround() : INVALID_ID;
	Coord3D goal = *to;
	if (ai && ai->getCurLocomotor() && ai->getCurLocomotor()->getAppearance() == LOCO_WINGS)
	{
		// It will fly in circles around the goal, and they must not touch a building either.
		const Real circle = 100;
		PartitionFilterAcceptByKindOf tall(MAKE_KINDOF_MASK(KINDOF_AIRCRAFT_PATH_AROUND), KINDOFMASK_NONE);
		PartitionFilter *filters[] = { &tall, nullptr };
		if (const Object *building = ThePartitionManager->getClosestObject(to, circle, FROM_BOUNDINGSPHERE_2D, filters))
		{
			goal = besideBuilding(*obj->getPosition(), *to, building, circle + radiusAround(building));
			const Object *other = ThePartitionManager->getClosestObject(&goal, circle, FROM_BOUNDINGSPHERE_2D, filters);
			if (other && other != building)
				goal = besideBuilding(*obj->getPosition(), goal, other, circle + radiusAround(other));
		}
	}

	Path *path = newInstance(Path);
	path->prependNode(&goal, LAYER_GROUND);
	Coord3D start = *obj->getPosition();
	start.z = to->z;
	path->prependNode(&start, LAYER_GROUND);
	Int buildings = 21;
	for (PathNode *node = path->getFirstNode(); node && node->getNext() && buildings > 0; node = node->getNext(), --buildings)
	{
		Coord3D around[3];
		if (!wayAroundBuilding(node, node->getNext(), ignored, around))
			continue;
		PathNode *last = node;
		for (const Coord3D &pos : around)
		{
			PathNode *added = newInstance(PathNode);
			added->setPosition(&pos);
			added->setLayer(LAYER_GROUND);
			last->append(added);
			last = added;
		}
		node = last->getPrevious();
	}
	for (PathNode *node = path->getFirstNode(); node->getNext(); node = node->getNext())
		node->setNextOptimized(node->getNext());
	path->markOptimized();
	return path;
}
