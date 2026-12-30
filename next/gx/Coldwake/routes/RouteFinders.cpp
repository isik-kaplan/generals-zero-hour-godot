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

// The searches themselves: where they start, when they end and what they return. See RouteSearch.h.
// Not carried over: when the unit's cell or the goal belongs to a wall without a zone, the original forgot to give back the
// records of these two cells, which could make a later search count one cell less.

#include "PreRTS.h"
#include "GeneralsX/Diagnostics/PerfStats.h"
#include "routes/RouteSearch.h"
#include "routes/RouteSteps.h"

#include "WWMath/wwmath.h"
#include "GameClient/Line2D.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

// Pathfinder::internal_findHierarchicalPath. Goes over the edges of blocks of 10 x 10 cells.
Bool RouteSearch::findCorridor(LocomotorSurfaceTypeMask surfaces, const Coord3D *from, const Coord3D *rawTo, Bool crusher, Bool closestOK)
{
	enum { BLOCK = PathfindZoneManager::ZONE_BLOCK_SIZE };
	if ((rawTo->x == 0.0f && rawTo->y == 0.0f) || !m_map.m_isMapReady)
		return false;
	const PathfindZoneManager &zones = m_map.m_zoneManager;
	Coord3D to = *rawTo, clipFrom = *from;
	m_map.clip(&clipFrom, &to);
	m_map.m_isTunneling = false;

	// The rough search goes from block to block and can choose the longer side of a building. A goal this near is found without it, as in the original.
	if (!closestOK && WWMath::Fabs(to.x - clipFrom.x) < ROUGH_SEARCH_FROM && WWMath::Fabs(to.y - clipFrom.y) < ROUGH_SEARCH_FROM)
		return false;

	ICoord2D place;
	m_map.worldToCell(&to, &place);
	const RouteId goal = idOf(TheTerrainLogic->getLayerForDestination(&to), place.x, place.y);
	if (!goal)
		return false;
	m_map.worldToCell(&clipFrom, &place);
	RouteId parent = idOf(TheTerrainLogic->getLayerForDestination(from), place.x, place.y);
	if (!parent)
		return false;
	if (zones.getEffectiveZone(surfaces, crusher, cellOf(parent)->getZone()) != zones.getEffectiveZone(surfaces, crusher, cellOf(goal)->getZone()))
		return false;

	begin();
	setGoal(goal);
	const auto blockZone = [&](const ICoord2D &at) { return zones.getBlockZone(surfaces, crusher, at.x, at.y, m_map.m_map); };
	const auto groundBlockZone = [&](const ICoord2D &at) { return zones.getBlockZone(LOCOMOTORSURFACE_GROUND, crusher, at.x, at.y, m_map.m_map); };
	const Bool goalOnGround = layerOf(goal) == LAYER_GROUND;
	const zoneStorageType goalZone = goalOnGround ? blockZone(m_goalPlace) : cellOf(goal)->getZone();
	start(parent, place);

	const PathfindLayerEnum startLayer = layerOf(parent);
	if (startLayer != LAYER_GROUND)
	{
		// We start on a bridge: go on from both of its ends.
		ICoord2D ends[2];
		m_map.m_layers[startLayer].getStartCellIndex(&ends[0]);
		m_map.m_layers[startLayer].getEndCellIndex(&ends[1]);
		const RouteId ids[2] = { idOf(LAYER_GROUND, ends[0].x, ends[0].y), idOf(LAYER_GROUND, ends[1].x, ends[1].y) };
		if (ids[0] && ids[1])
		{
			parent = takeFirst(place);
			close(parent);
			for (Int i = 0; i < 2; ++i)
			{
				touch(ids[i]);
				listRough(ids[i], parent, roughDistance(ends[i], place), roughDistance(ends[i], m_goalPlace));
			}
		}
	}

	RouteId closest = NO_ROUTE_ID;
	Real closestDistSqr = sqr(HUGE_DIST);
	ICoord2D blocks;
	zones.getExtent(blocks);

	while (!m_queue.empty())
	{
		parent = takeFirst(place);
		const zoneStorageType parentZone = parent < m_groundEnd ? blockZone(place) : cellOf(parent)->getZone();
		const Int blockX = place.x / BLOCK, blockY = place.y / BLOCK;
		Bool reachedGoal = parentZone == goalZone
			&& (!goalOnGround || (blockX == m_goalPlace.x / BLOCK && blockY == m_goalPlace.y / BLOCK));

		if (!reachedGoal && zones.interactsWithBridge(place.x, place.y))
		{
			for (Int i = 0; i <= LAYER_LAST; ++i)
			{
				PathfindLayer &bridge = m_map.m_layers[i];
				if (bridge.isUnused() || bridge.isDestroyed())
					continue;
				const auto inThisBlock = [&](const ICoord2D &at) { return at.x / BLOCK == blockX && at.y / BLOCK == blockY; };
				ICoord2D here, there;
				bridge.getStartCellIndex(&here);
				bridge.getEndCellIndex(&there);
				if (!inThisBlock(here))
					std::swap(here, there);
				if (here.x < 0 || here.y < 0 || there.x < 0 || there.y < 0 || !inThisBlock(here))
					continue;
				if (blockZone(here) != parentZone)
					continue;
				if (bridge.getZone() == goalZone)
				{
					reachedGoal = true;
					break;
				}
				const RouteId farEnd = idOf(LAYER_GROUND, there.x, there.y), nearEnd = idOf(LAYER_GROUND, here.x, here.y);
				if (!farEnd || isListed(farEnd) || !nearEnd)
					continue;
				if (nearEnd != parent)
				{
					if (m_cells[nearEnd].search != m_search)
						touch(nearEnd).cost = keptCost(nearEnd);
					m_links[nearEnd].parent = parent;
					if (!isListed(nearEnd))
						close(nearEnd);
				}
				touch(farEnd);
				const Int cost = static_cast<UnsignedShort>(m_cells[nearEnd].cost + roughDistance(there, here));
				listRough(farEnd, nearEnd, cost, cost + roughDistance(there, m_goalPlace));
			}
		}

		if (reachedGoal)
		{
			if (parent != goal)
				m_links[goal].parent = parent;
			m_map.m_isTunneling = false;
			markCorridor(from, goal);
			finish();
			return true;
		}

		const Real dx = abs(m_goalPlace.x - place.x);
		const Real dy = abs(m_goalPlace.y - place.y);
		const Real distSqr = dx * dx + dy * dy;
		if (distSqr < closestDistSqr)
		{
			closest = parent;
			closestDistSqr = distSqr;
		}
		close(parent);

		// left, right, top, bottom: over each side from its middle outwards, once into every zone behind it
		const Bool sideExists[4] = { blockX > 0, blockX < blocks.x - 1, blockY > 0, blockY < blocks.y - 1 };
		static const ICoord2D steps[4] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
		if (parentZone == PathfindZoneManager::UNINITIALIZED_ZONE)
			continue;
		const UnsignedShort parentCost = m_cells[parent].cost;
		const zoneStorageType parentGlobalZone = zones.getEffectiveZone(LOCOMOTORSURFACE_GROUND, crusher, parentZone);
		Int isGroundZone = -1; // not known yet
		for (Int side = 0; side < 4; ++side)
		{
			if (!sideExists[side])
				continue;
			const ICoord2D &step = steps[side];
			zoneStorageType seen[BLOCK];
			Int numSeen = 0;
			for (Int i = 1; i <= BLOCK; ++i)
			{
				const Int along = BLOCK / 2 + (i & 1 ? -(i >> 1) : i >> 1);
				ICoord2D edge;
				edge.x = blockX * BLOCK + (step.x == 0 ? along : step.x > 0 ? BLOCK - 1 : 0);
				edge.y = blockY * BLOCK + (step.y == 0 ? along : step.y > 0 ? BLOCK - 1 : 0);
				const RouteId edgeId = idOf(LAYER_GROUND, edge.x, edge.y);
				if (!edgeId)
					continue;
				if (isListed(edgeId))
				{
					if (parentZone == blockZone(edge))
						break;
					continue;
				}
				if (isOutsideHumanMap(edge.x, edge.y))
					continue;
				// Pathfinder::processHierarchicalCell. The zone within a block follows from that of the cell.
				if (parentZone != cellOf(edgeId)->getZone())
					continue;
				if (isGroundZone < 0)
					isGroundZone = parentZone == groundBlockZone(edge);
				if (!isGroundZone)
					break;
				ICoord2D next;
				next.x = edge.x + step.x;
				next.y = edge.y + step.y;
				const RouteId nextId = idOf(LAYER_GROUND, next.x, next.y);
				if (!nextId || isListed(nextId))
					continue;
				const zoneStorageType zone = groundBlockZone(next);
				if (zones.getEffectiveZone(LOCOMOTORSURFACE_GROUND, crusher, zone) != parentGlobalZone)
					continue;
				if (std::find(seen, seen + numSeen, zone) != seen + numSeen)
					continue;
				touch(edgeId).cost = keptCost(edgeId);
				close(edgeId);

				Int cost = roughDistance(next, place);
				if ((lookOf(nextId) | lookOf(edgeId)) & RouteTerrain::PINCHED)
					cost += 2 * COST_ORTHOGONAL;
				else
					seen[numSeen++] = zone;
				cost = static_cast<UnsignedShort>(parentCost + cost);
				touch(nextId);
				listRough(nextId, parent, cost, cost + roughDistance(next, m_goalPlace));
			}
		}
	}

	m_map.m_isTunneling = false;
	const Bool found = closestOK && closest;
	if (found)
		markCorridor(from, closest);
	finish();
	return found;
}

Int RouteSearch::roughDistance(const ICoord2D &a, const ICoord2D &b)
{
	const Int dx = a.x - b.x, dy = a.y - b.y;
	return REAL_TO_INT_FLOOR(COST_ORTHOGONAL * WWMath::Sqrt((float)(dx * dx + dy * dy)) + 0.5f);
}

// The blocks of the rough route, and those around the start, so that the unit gets around friendly units near it.
void RouteSearch::markCorridor(const Coord3D *from, RouteId goal)
{
	enum { BLOCK = PathfindZoneManager::ZONE_BLOCK_SIZE };
	// The way can lead back to the goal (a unit on a bridge that stays on it). Clearing the parents on the way ends that.
	RouteId id = goal, previous = NO_ROUTE_ID;
	ICoord2D place, previousPlace = { 0, 0 };
	for (; m_links[id].parent; id = m_links[id].parent)
	{
		place = id == m_start ? m_startPlace : placeOf(id);
		m_map.m_zoneManager.setPassable(place.x, place.y, true);
		if (previous && place.x == previousPlace.x && place.y == previousPlace.y)
			continue;
		if (previous)
			m_links[previous].parent = NO_ROUTE_ID;
		previous = id;
		previousPlace = place;
	}
	place = id == m_start ? m_startPlace : placeOf(id);
	m_map.m_zoneManager.setPassable(place.x, place.y, true);

	Coord3D low = *from, high = *from;
	low.x -= BLOCK * PATHFIND_CELL_SIZE_F;
	low.y -= BLOCK * PATHFIND_CELL_SIZE_F;
	high.x += BLOCK * PATHFIND_CELL_SIZE_F;
	high.y += BLOCK * PATHFIND_CELL_SIZE_F;
	ICoord2D first, last;
	m_map.worldToCell(&low, &first);
	m_map.worldToCell(&high, &last);
	for (Int x = first.x / BLOCK; x <= last.x / BLOCK; ++x)
		for (Int y = first.y / BLOCK; y <= last.y / BLOCK; ++y)
			m_map.m_zoneManager.setPassable(x * BLOCK, y * BLOCK, true);
}

Path *RouteSearch::findPath(Object *obj, const LocomotorSet &locomotorSet, const Coord3D *from, const Coord3D *rawTo)
{
	if (!m_map.clientSafeQuickDoesPathExist(locomotorSet, from, rawTo))
		return nullptr;
	Int radius = 0;
	Bool centerInCell = true;
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	setUnit(obj, locomotorSet, radius, centerInCell);

	m_map.m_zoneManager.clearPassableFlags();
	if (!findCorridor(m_surfaces, from, rawTo, m_crusher, false))
		m_map.m_zoneManager.setAllPassable();
	return directPath(obj, locomotorSet, from, rawTo);
}

// Pathfinder::internalFindPath
Path *RouteSearch::directPath(Object *obj, const LocomotorSet &locomotorSet, const Coord3D *from, const Coord3D *rawTo)
{
	GeneralsX::Diagnostics::PerfStats::incPathfindCall();
	GeneralsX::Diagnostics::PerfStats::ScopedNsTimer perfTimer(&GeneralsX::Diagnostics::PerfStats::addPathfindNs);

	if ((rawTo->x == 0.0f && rawTo->y == 0.0f) || !m_map.m_isMapReady)
		return nullptr;
	Coord3D to = *rawTo, clipFrom = *from;
	m_map.clip(&clipFrom, &to);
	if (!m_centerInCell)
	{
		to.x += PATHFIND_CELL_SIZE_F / 2;
		to.y += PATHFIND_CELL_SIZE_F / 2;
	}
	m_map.m_isTunneling = false;

	const PathfindLayerEnum goalLayer = TheTerrainLogic->getLayerForDestination(&to);
	ICoord2D place;
	if (m_map.worldToCell(&to, &place))
		return nullptr;
	const RouteId goal = idOf(goalLayer, place.x, place.y);
	if (!goal || !mayStay(obj, goalLayer, place.x, place.y, m_radius, m_centerInCell))
		return nullptr;
	const PathfindLayerEnum layer = obj ? obj->getLayer() : LAYER_GROUND;
	m_map.worldToCell(&clipFrom, &m_unitCell);
	RouteId id = idOf(layer, m_unitCell.x, m_unitCell.y);
	if (!id)
		return nullptr;

	// A route that starts inside of an obstacle may ignore obstacles until it is out of it.
	m_map.m_isTunneling = (lookOf(id) & RouteTerrain::TYPE) == PathfindCell::CELL_OBSTACLE;

	const PathfindZoneManager &zones = m_map.m_zoneManager;
	Int zone1 = zones.getEffectiveZone(m_surfaces, m_crusher, cellOf(id)->getZone());
	Int zone2 = zones.getEffectiveZone(m_surfaces, m_crusher, cellOf(goal)->getZone());
	if ((layer == LAYER_WALL && zone1 == 0) || (goalLayer == LAYER_WALL && zone2 == 0))
		return nullptr;
	if (cellOf(goal)->isObstaclePresent(m_map.m_ignoreObstacleID) || m_map.m_isTunneling)
	{
		// into or out of a building: the zones of the terrain count
		zone1 = zones.getEffectiveZone(m_surfaces, m_crusher, zones.getEffectiveTerrainZone(zone1));
		zone2 = zones.getEffectiveZone(m_surfaces, m_crusher, zones.getEffectiveTerrainZone(zone2));
	}
	if (zone1 != zone2)
		return nullptr;
	if (!m_map.validMovementPosition(m_crusher, goalLayer, locomotorSet, &to))
	{
		m_map.m_isTunneling = false;
		return nullptr;
	}
	if (!m_map.validMovementPosition(m_crusher, layer, locomotorSet, from))
		m_map.m_isTunneling = true; // somehow we got to an impassable place

	begin();
	setGoal(goal);
	start(id, m_unitCell);
	while (!m_queue.empty())
	{
		id = takeFirst(place);
		if (id == goal)
		{
			m_map.m_isTunneling = false;
			Path *path = makePath(obj, m_surfaces, from, goal, m_centerInCell, false);
			finish();
			return path;
		}
		close(id);
		expand(id, place);
	}
	m_map.m_isTunneling = false;
	finish();
	return nullptr;
}

Path *RouteSearch::findClosestPath(Object *obj, const LocomotorSet &locomotorSet, const Coord3D *from, Coord3D *rawTo, Bool blocked, Real pathCostMultiplier)
{
	if (locomotorSet.getValidSurfaces() == 0 || !m_map.m_isMapReady)
		return nullptr;
	m_map.m_isTunneling = false;
	if (!obj)
		return nullptr;

	Bool centerInCell;
	Int radius;
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	setUnit(obj, locomotorSet, radius, centerInCell);

	Coord3D to = *rawTo, clipFrom = *from;
	if (!centerInCell)
	{
		to.x += PATHFIND_CELL_SIZE_F / 2;
		to.y += PATHFIND_CELL_SIZE_F / 2;
	}
	m_map.clip(&clipFrom, &to);

	const PathfindLayerEnum goalLayer = TheTerrainLogic->getLayerForDestination(&to);
	ICoord2D place;
	m_map.worldToCell(&to, &place);
	const RouteId goal = idOf(goalLayer, place.x, place.y);
	if (!goal || (goalLayer == LAYER_WALL && cellOf(goal)->getZone() == 0))
		return nullptr;

	Bool goalOnObstacle = false;
	if (m_map.m_ignoreObstacleID != INVALID_ID)
	{
		// The goal may be a building, or a place on an airfield.
		if (Object *goalObj = TheGameLogic->findObjectByID(m_map.m_ignoreObstacleID))
		{
			const ObjectID goalObstacle = cellOf(goal)->getObstacleID();
			if (goalObstacle != INVALID_ID && goalObstacle == m_map.getClippedCell(goalObj->getLayer(), goalObj->getPosition())->getObstacleID())
			{
				const Object *obstacle = TheGameLogic->findObjectByID(goalObstacle);
				if (obstacle && obstacle->isKindOf(KINDOF_FS_AIRFIELD))
				{
					m_map.m_ignoreObstacleID = goalObstacle;
					goalOnObstacle = true;
				}
				else if (m_map.m_ignoreObstacleID == goalObstacle)
					goalOnObstacle = true;
			}
		}
	}

	m_map.worldToCell(from, &m_unitCell);
	ICoord2D startPlace;
	m_map.worldToCell(&clipFrom, &startPlace);
	RouteId id = idOf(obj->getLayer(), startPlace.x, startPlace.y);
	if (!id)
		return nullptr;

	// When we can't move from where we are, the conditions are relaxed.
	if (!mayMoveTo(id, lookOf(id)))
		m_map.m_isTunneling = true;
	if (isStuck(unitsInWay(obj, obj->getLayer(), m_unitCell.x, m_unitCell.y, radius, centerInCell, blocked ? MOVING_TOO : ALL_UNITS)))
		m_map.m_isTunneling = true;

	Bool hasCorridor = false;
	const Bool startedStuck = m_map.m_isTunneling;
	if (!startedStuck)
	{
		m_map.m_zoneManager.clearPassableFlags();
		hasCorridor = findCorridor(m_surfaces, from, rawTo, false, true);
	}
	if (!hasCorridor)
		m_map.m_zoneManager.setAllPassable();

	begin();
	setGoal(goal);
	start(id, startPlace);
	RouteId closest = NO_ROUTE_ID;
	Real closestDistanceSqr = FLT_MAX;
	Real closestDistScreenSqr = FLT_MAX;
	Int count = 0;
	Bool foundGoal = false;
	while (!m_queue.empty())
	{
		id = takeFirst(place);
		const PathfindLayerEnum layer = layerOf(id);
		if (id == goal)
		{
			if (!goalOnObstacle && closest && !m_throughUnits && !mayStay(obj, layer, place.x, place.y, radius, centerInCell))
			{
				foundGoal = true; // The goal is taken. Look through the rest of the queue for a cell that is closer.
				continue;
			}
			m_map.m_isTunneling = false;
			Path *path = makePath(obj, m_surfaces, from, goal, centerInCell, blocked);
			finish();
			return path;
		}
		close(id);

		const Real dx = abs(m_goalPlace.x - place.x);
		const Real dy = abs(m_goalPlace.y - place.y);
		if (!m_map.m_isTunneling && mayStay(obj, layer, place.x, place.y, radius, centerInCell)
			&& (!startedStuck || mayMoveTo(id, lookOf(id))))
		{
			Real distSqr = dx * dx + dy * dy;
			if (distSqr < closestDistScreenSqr)
				closestDistScreenSqr = distSqr;
			const UnsignedInt cost = m_cells[id].cost;
			distSqr += (cost * (cost * COST_TO_DISTANCE_FACTOR_SQR)) * pathCostMultiplier;
			if (distSqr < closestDistanceSqr)
			{
				closest = id;
				closestDistanceSqr = distSqr;
			}
		}

		// Don't go on from cells that are twice as far away as the closest one.
		const Real distSqr = dx * dx + dy * dy;
		if (distSqr > closestDistScreenSqr * 4 && (!hasCorridor || count > 2000 || closestDistScreenSqr < 10 * 10 * PATHFIND_CELL_SIZE_F))
			continue;
		if (!foundGoal)
			count += expand(id, place);
	}

	m_map.m_isTunneling = false;
	Path *path = nullptr;
	if (closest)
	{
		place = closest == m_start ? m_startPlace : placeOf(closest);
		rawTo->x = place.x * PATHFIND_CELL_SIZE_F + PATHFIND_CELL_SIZE_F / 2.0f;
		rawTo->y = place.y * PATHFIND_CELL_SIZE_F + PATHFIND_CELL_SIZE_F / 2.0f;
		path = makePath(obj, m_surfaces, from, closest, centerInCell, blocked);
	}
	finish();
	return path;
}

Path *RouteSearch::findAttackPath(const Object *obj, const LocomotorSet &locomotorSet, const Coord3D *from, const Object *victim, const Coord3D *victimPos, const Weapon *weapon)
{
	if (!m_map.m_isMapReady)
		return nullptr;
	Int radius;
	Bool centerInCell;
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	setUnit(obj, locomotorSet, radius, centerInCell);

	// First see whether a few cells towards the victim are enough.
	{
		Coord3D curPos = *obj->getPosition();
		const Coord3D goalPos = victim ? *victim->getPosition() : *victimPos;
		Coord3D delta;
		delta.set(goalPos.x - curPos.x, goalPos.y - curPos.y, 0);
		delta.normalize();
		delta.x *= PATHFIND_CELL_SIZE_F;
		delta.y *= PATHFIND_CELL_SIZE_F;
		for (Int i = 1; i < 10; ++i)
		{
			Coord3D testPos = curPos;
			testPos.x += delta.x * i * 0.5f;
			testPos.y += delta.y * i * 0.5f;
			ICoord2D place;
			m_map.worldToCell(&testPos, &place);
			const RouteId id = idOf(obj->getLayer(), place.x, place.y);
			if (!id || !mayMoveTo(id, lookOf(id)) || !mayStay(obj, obj->getLayer(), place.x, place.y, radius, centerInCell))
				break;
			if (!weapon->isGoalPosWithinAttackRange(obj, &testPos, victim, victimPos) || m_map.isAttackViewBlockedByObstacle(obj, testPos, victim, *victimPos))
				continue;
			Path *path = newInstance(Path);
			path->prependNode(&testPos, obj->getLayer());
			path->prependNode(&curPos, obj->getLayer());
			path->getFirstNode()->setNextOptimized(path->getFirstNode()->getNext());
			return path;
		}
	}

	const Int CELL_LIMIT = 2500;
	m_map.m_zoneManager.clearPassableFlags();
	if (!findCorridor(m_surfaces, from, victimPos, m_crusher, true))
		m_map.m_zoneManager.setAllPassable();

	const Int attackDistance = weapon->getAttackDistance(obj, victim, victimPos) + 3 * PATHFIND_CELL_SIZE;
	Coord3D objPos = *obj->getPosition();
	if (centerInCell)
	{
		objPos.x += PATHFIND_CELL_SIZE_F / 2.0f;
		objPos.y += PATHFIND_CELL_SIZE_F / 2.0f;
	}
	if (!obj->getAIUpdateInterface())
		return nullptr;
	m_map.worldToCell(&objPos, &m_unitCell);
	RouteId id = idOf(obj->getLayer(), m_unitCell.x, m_unitCell.y);
	if (!id)
		return nullptr;
	ICoord2D victimCell;
	m_map.worldToCell(victim ? victim->getPosition() : victimPos, &victimCell);
	const RouteId goal = idOf(LAYER_GROUND, victimCell.x, victimCell.y);
	if (!goal)
		return nullptr;

	begin();
	start(id, m_unitCell); // without an estimate
	setGoal(goal);
	m_attackDistance = attackDistance;
	Int count = 0;
	const Bool checkView = !victim || !victim->isSignificantlyAboveTerrain();
	ICoord2D place;
	while (!m_queue.empty())
	{
		id = takeFirst(place);
		const PathfindLayerEnum layer = layerOf(id);
		Coord3D cellCenter;
		m_map.adjustCoordToCell(place.x, place.y, centerInCell, cellCenter, layer);
		if (weapon->isGoalPosWithinAttackRange(obj, &cellCenter, victim, victimPos) && mayStay(obj, layer, place.x, place.y, radius, centerInCell))
		{
			// Never accept the cell where we are: if we could attack from there, nobody would have asked.
			Bool viewBlocked = checkView && m_map.isAttackViewBlockedByObstacle(obj, cellCenter, victim, *victimPos);
			const Real dx = cellCenter.x - objPos.x;
			const Real dy = cellCenter.y - objPos.y;
			if (id == m_start || sqr(dx) + sqr(dy) < sqr(PATHFIND_CELL_SIZE_F * 0.5f))
				viewBlocked = true;
			if (!viewBlocked)
			{
				close(id);
				if (obj->isKindOf(KINDOF_VEHICLE))
				{
					// Go back along the route to a place where nobody is in the way.
					RouteId lastBlocked = NO_ROUTE_ID;
					Bool useLargeRadius = false;
					Int cells = 12; // about 4 times the width of a vehicle
					for (RouteId at = id; at && cells > 0; at = m_links[at].parent, --cells)
					{
						const ICoord2D cellPlace = at == m_start ? m_startPlace : placeOf(at);
						const PathfindLayerEnum cellLayer = layerOf(at);
						Bool unitIdle = false;
						if (const PathfindCell *cell = m_map.getCell(cellLayer, cellPlace.x, cellPlace.y))
						{
							Object *unit = TheGameLogic->findObjectByID(cell->getPosUnit());
							unitIdle = unit && unit->getAI() && unit->getAI()->isIdle(); // an idle unit does not block allies
						}
						const uint8_t units = unitsInWay(obj, cellLayer, cellPlace.x, cellPlace.y, useLargeRadius ? radius : 0, useLargeRadius ? centerInCell : true, ALL_UNITS);
						useLargeRadius = isStuck(units) || (!unitIdle && (units & (RouteCell::ALLY_FIXED | RouteCell::ALLY_GOAL)));
						if (useLargeRadius)
							lastBlocked = at;
					}
					if (lastBlocked)
						id = m_links[lastBlocked].parent ? m_links[lastBlocked].parent : lastBlocked;
				}
				Path *path = makePath(obj, m_surfaces, obj->getPosition(), id, centerInCell, false);
				finish();
				return path;
			}
		}
		close(id);
		if (count < CELL_LIMIT)
			count += expand(id, place);
	}
	m_map.m_isTunneling = false;
	finish();
	return nullptr;
}

Path *RouteSearch::findSafePath(const Object *obj, const LocomotorSet &locomotorSet, const Coord3D *repulsorPos1, const Coord3D *repulsorPos2, Real repulsorRadius)
{
	if (!m_map.m_isMapReady)
		return nullptr;
	Bool centerInCell;
	Int radius;
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	setUnit(obj, locomotorSet, radius, centerInCell);
	const Real repulsorDistSqr = repulsorRadius * repulsorRadius;

	m_map.m_zoneManager.setAllPassable();
	m_map.worldToCell(obj->getPosition(), &m_unitCell);
	RouteId id = idOf(obj->getLayer(), m_unitCell.x, m_unitCell.y);
	if (!id || !obj->getAIUpdateInterface())
		return nullptr;

	begin();
	start(id, m_unitCell);
	Int count = 0;
	Real farthestDistanceSqr = 0;
	ICoord2D place;
	while (!m_queue.empty())
	{
		id = takeFirst(place);
		const PathfindLayerEnum layer = layerOf(id);
		Coord3D cellCenter;
		m_map.adjustCoordToCell(place.x, place.y, centerInCell, cellCenter, layer);
		Real dx = cellCenter.x - repulsorPos1->x;
		Real dy = cellCenter.y - repulsorPos1->y;
		Real distSqr = dx * dx + dy * dy;
		dx = cellCenter.x - repulsorPos2->x;
		dy = cellCenter.y - repulsorPos2->y;
		const Real distSqr2 = dx * dx + dy * dy;
		if (distSqr2 < distSqr)
			distSqr = distSqr2;
		Bool ok = distSqr > repulsorDistSqr || (m_queue.empty() && count > 0); // far enough, or the last cell there is
		if (distSqr > farthestDistanceSqr)
		{
			farthestDistanceSqr = distSqr;
			if (count > (Int)MAX_SAFE_PATH_CELL_COUNT)
				ok = true; // the search has taken long enough
		}
		if (ok && mayStay(obj, layer, place.x, place.y, radius, centerInCell))
		{
			Path *path = makePath(obj, m_surfaces, obj->getPosition(), id, centerInCell, false);
			finish();
			return path;
		}
		close(id);
		count += expand(id, place);
	}
	m_map.m_isTunneling = false;
	finish();
	return nullptr;
}

Path *RouteSearch::getMoveAwayFromPath(Object *obj, Object *otherObj, Path *pathToAvoid, Path *pathToAvoid2)
{
	if (!m_map.m_isMapReady || !obj->getAIUpdateInterface())
	{
		if (m_map.m_isMapReady)
			m_map.m_zoneManager.setAllPassable();
		return nullptr;
	}
	Bool otherCenter, centerInCell;
	Int otherRadius, radius;
	m_map.getRadiusAndCenter(otherObj, otherRadius, otherCenter);
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	setUnit(obj, obj->getAIUpdateInterface()->getLocomotorSet(), radius, centerInCell);
	m_map.m_zoneManager.setAllPassable();

	Coord3D startPos = *obj->getPosition();
	if (!centerInCell)
		startPos.x += PATHFIND_CELL_SIZE_F; // the original adds half a cell twice to x, instead of once to x and once to y
	m_map.worldToCell(&startPos, &m_unitCell);
	ICoord2D place;
	m_map.worldToCell(obj->getPosition(), &place);
	RouteId id = idOf(obj->getLayer(), place.x, place.y);
	if (!id)
		return nullptr;

	// When we can't move from where we are, the conditions are relaxed.
	m_map.m_isTunneling = !mayMoveTo(id, lookOf(id));
	if (isStuck(unitsInWay(obj, obj->getLayer(), m_unitCell.x, m_unitCell.y, radius, centerInCell, ALL_UNITS)))
		m_map.m_isTunneling = true;

	begin();
	start(id, (lookOf(id) & RouteTerrain::KEPT) ? place : m_unitCell);
	Real boxHalfWidth = radius * PATHFIND_CELL_SIZE_F - (PATHFIND_CELL_SIZE_F / 4.0f);
	if (centerInCell)
		boxHalfWidth += PATHFIND_CELL_SIZE_F / 2;
	boxHalfWidth += otherRadius * PATHFIND_CELL_SIZE_F;
	if (otherCenter)
		boxHalfWidth += PATHFIND_CELL_SIZE_F / 2;

	while (!m_queue.empty())
	{
		id = takeFirst(place);
		const PathfindLayerEnum layer = layerOf(id);
		Coord3D cellCenter;
		m_map.adjustCoordToCell(place.x, place.y, centerInCell, cellCenter, layer);
		Region2D bounds;
		bounds.lo.x = cellCenter.x - boxHalfWidth;
		bounds.lo.y = cellCenter.y - boxHalfWidth;
		bounds.hi.x = cellCenter.x + boxHalfWidth;
		bounds.hi.y = cellCenter.y + boxHalfWidth;
		const auto crosses = [&bounds](Path *path)
		{
			for (PathNode *node = path ? path->getFirstNode() : nullptr; node && node->getNextOptimized(); node = node->getNextOptimized())
			{
				Coord2D a = node->getPosition()->asCoord2D(), b = node->getNextOptimized()->getPosition()->asCoord2D();
				if (LineInRegion(&a, &b, &bounds))
					return true;
			}
			return false;
		};
		const Bool moved = place.x != m_unitCell.x || place.y != m_unitCell.y; // always move at least one cell
		if (moved && !crosses(pathToAvoid) && !crosses(pathToAvoid2) && mayStay(obj, layer, place.x, place.y, radius, centerInCell))
		{
			m_map.m_isTunneling = false;
			Path *path = makePath(obj, m_surfaces, obj->getPosition(), id, centerInCell, false);
			finish();
			return path;
		}
		close(id);
		expand(id, place);
	}
	m_map.m_isTunneling = false;
	finish();
	return nullptr;
}

Path *RouteSearch::patchPath(const Object *obj, const LocomotorSet &locomotorSet, Path *originalPath, Bool blocked)
{
	if (!originalPath)
		return nullptr;
	Bool centerInCell;
	Int radius;
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	setUnit(obj, locomotorSet, radius, centerInCell);
	m_map.m_zoneManager.setAllPassable();

	const Coord3D currentPosition = *obj->getPosition();
	Coord3D startPos = currentPosition;
	if (!centerInCell)
		startPos.x += PATHFIND_CELL_SIZE_F; // see getMoveAwayFromPath
	m_map.worldToCell(&startPos, &m_unitCell);
	ICoord2D place;
	m_map.worldToCell(&currentPosition, &place);
	RouteId id = idOf(obj->getLayer(), place.x, place.y);
	if (!id || !obj->getAIUpdateInterface())
		return nullptr;
	m_map.m_isTunneling = false;

	begin();
	start(id, (lookOf(id) & RouteTerrain::KEPT) ? place : m_unitCell);

	// The free part of the old route, from its end.
	PathNode *startNode;
	Coord3D goalPos = *originalPath->getLastNode()->getPosition();
	Real goalDeltaSqr = sqr(goalPos.x - currentPosition.x) + sqr(goalPos.y - currentPosition.y);
	for (startNode = originalPath->getLastNode(); startNode != originalPath->getFirstNode(); startNode = startNode->getPrevious())
	{
		ICoord2D cell;
		m_map.worldToCell(startNode->getPosition(), &cell);
		const Bool moving = blocked && abs(cell.x - m_unitCell.x) <= 2 && abs(cell.y - m_unitCell.y) <= 2;
		if (!isFree(unitsInWay(obj, startNode->getLayer(), cell.x, cell.y, radius, centerInCell, moving ? MOVING_TOO : ONLY_STANDING)))
			break;
		const Real curSqr = sqr(startNode->getPosition()->x - currentPosition.x) + sqr(startNode->getPosition()->y - currentPosition.y);
		if (curSqr < goalDeltaSqr)
		{
			goalPos = *startNode->getPosition();
			goalDeltaSqr = curSqr;
		}
	}
	if (startNode == originalPath->getLastNode())
	{
		finish();
		return nullptr;
	}
	ICoord2D goalCell;
	m_map.worldToCell(&goalPos, &goalCell);
	m_uncounted = idOf(LAYER_GROUND, goalCell.x, goalCell.y);

	const Int CELL_LIMIT = 2000;
	Int count = 0;
	while (!m_queue.empty())
	{
		id = takeFirst(place);
		Coord3D cellCenter;
		m_map.adjustCoordToCell(place.x, place.y, centerInCell, cellCenter, layerOf(id));
		PathNode *match = originalPath->getLastNode();
		while (match != startNode && (cellCenter.x != match->getPosition()->x || cellCenter.y != match->getPosition()->y))
			match = match->getPrevious();
		if (match != startNode)
		{
			m_map.m_isTunneling = false;
			Path *path = newInstance(Path);
			for (PathNode *node = originalPath->getLastNode(); node != match; node = node->getPrevious())
				path->prependNode(node->getPosition(), node->getLayer());
			addCells(path, obj->getPosition(), id, centerInCell);
			optimize(path, obj, m_surfaces, blocked);
			finish();
			return path;
		}
		close(id);
		if (count < CELL_LIMIT)
			count += expand(id, place);
	}
	m_map.m_isTunneling = false;
	finish();
	return nullptr;
}

// The direct line to the goal for a group, as far as it is wide enough and new.
void RouteSearch::walkGroundPath(RouteId id, const ICoord2D &start, Int diameter, Bool crusher)
{
	const ICoord2D &end = m_goalPlace;
	const PathfindLayerEnum layer = layerOf(id);
	const Int deltaX = abs(end.x - start.x), deltaY = abs(end.y - start.y);
	const Int signX = end.x >= start.x ? 1 : -1, signY = end.y >= start.y ? 1 : -1;
	const Bool alongX = deltaX >= deltaY;
	const Int den = alongX ? deltaX : deltaY, add = alongX ? deltaY : deltaX;
	Int num = den / 2, x = start.x, y = start.y;
	RouteId from = id;

	const auto visit = [&](Int dx, Int dy) -> Bool
	{
		x += dx;
		y += dy;
		const RouteId to = idOf(layer, x, y);
		if (!to || isListed(to) || m_map.clearCellForDiameter(crusher, x, y, layerOf(to), diameter) != diameter)
			return false;
		touch(to).state &= ~RouteCell::BLOCKED_BY_ALLY;
		const uint16_t cost = static_cast<uint16_t>(m_cells[from].cost + COST_ORTHOGONAL / 2);
		list(to, from, turnOf(-dx, -dy), cost, static_cast<uint16_t>(cost + estimate(x, y)));
		keep(to, true);
		from = to;
		return true;
	};
	for (Int i = 0; ; ++i)
	{
		num += add;
		if (num >= den)
		{
			num -= den;
			if (!visit(alongX ? 0 : signX, alongX ? signY : 0))
				return;
		}
		if (i == den || !visit(alongX ? signX : 0, alongX ? 0 : signY))
			return;
	}
}

Path *RouteSearch::findGroundPath(const Coord3D *from, const Coord3D *rawTo, Int diameter, Bool crusher)
{
	PathfindZoneManager &zones = m_map.m_zoneManager;
	m_human = true;
	zones.clearPassableFlags();
	if (!findCorridor(LOCOMOTORSURFACE_GROUND, from, rawTo, false, false))
		zones.setAllPassable();
	if ((rawTo->x == 0.0f && rawTo->y == 0.0f) || !m_map.m_isMapReady)
		return nullptr;

	Coord3D to = *rawTo, clipFrom = *from;
	m_map.clip(&clipFrom, &to);
	m_map.m_isTunneling = false;
	const PathfindLayerEnum goalLayer = TheTerrainLogic->getLayerForDestination(&to);
	ICoord2D cell;
	m_map.worldToCell(&to, &cell);

	Pathfinder::ScopedWidthCache widthCache(&m_map, crusher, diameter);
	const auto wideEnough = [&](const ICoord2D &at) { return m_map.clearCellForDiameter(crusher, at.x, at.y, goalLayer, diameter) == diameter; };
	if (!wideEnough(cell))
	{
		// around the goal, in growing squares
		static const ICoord2D around[8] = { { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 }, { 0, -1 }, { 1, -1 } };
		const ICoord2D center = cell;
		Bool found = false;
		for (Int offset = 1; offset < 8 && !found; ++offset)
			for (Int i = 0; i < 8 && !found; ++i)
			{
				cell.x = center.x + around[i].x * offset;
				cell.y = center.y + around[i].y * offset;
				found = wideEnough(cell);
			}
		if (!found)
			return nullptr;
	}
	const RouteId goal = idOf(goalLayer, cell.x, cell.y);
	if (!goal)
		return nullptr;
	ICoord2D place;
	m_map.worldToCell(&clipFrom, &place);
	RouteId id = idOf(TheTerrainLogic->getLayerForDestination(from), place.x, place.y);
	if (!id || zones.getEffectiveZone(LOCOMOTORSURFACE_GROUND, false, cellOf(id)->getZone()) != zones.getEffectiveZone(LOCOMOTORSURFACE_GROUND, false, cellOf(goal)->getZone()))
		return nullptr;

	begin();
	setGoal(goal);
	start(id, place);
	while (!m_queue.empty())
	{
		id = takeFirst(place);
		if (id == goal)
		{
			m_map.m_isTunneling = false;
			Path *path = newInstance(Path);
			addCells(path, from, goal, false);
			path->optimizeGroundPath(crusher, diameter);
			finish();
			return path;
		}
		close(id);
		if (lookOf(id) & RouteTerrain::CONNECTS)
			changeLayer(id, place);
		walkGroundPath(id, place, diameter, crusher);

		const PathfindLayerEnum layer = layerOf(id);
		const uint8_t *turnCosts = s_turns.cost[m_links[id].turn];
		Bool open[8] = { false };
		for (Int i = 0; i < 8; ++i)
		{
			const Int x = place.x + s_delta[i].x, y = place.y + s_delta[i].y;
			const RouteId next = idOf(layer, x, y);
			if (!next)
				continue;
			if (next < m_groundEnd && !zones.isPassable(x, y) && !zones.clipIsPassable(x + 3, y + 3) && !zones.clipIsPassable(x - 3, y + 3)
				&& !zones.clipIsPassable(x + 3, y - 3) && !zones.clipIsPassable(x - 3, y - 3))
				continue;
			const uint32_t turn = turnOf(-s_delta[i].x, -s_delta[i].y);
			RouteCell &c = touch(next);
			const uint8_t look = lookOf(next);
			Int width = 0; // the goal costs as much as the narrowest way
			if (next != goal)
			{
				if (i >= 4 && !open[i - 4] && !open[(i - 3) & 3])
					continue;
				if ((look & RouteTerrain::TYPE) != PathfindCell::CELL_CLEAR || (look & RouteTerrain::PINCHED))
					continue;
				open[i] = true;
				width = m_map.clearCellForDiameter(crusher, x, y, layerOf(next), diameter);
			}
			UnsignedInt cost = m_cells[id].cost + (i < 4 ? COST_ORTHOGONAL : COST_DIAGONAL) + turnCosts[turn];
			if (look & RouteTerrain::PINCHED)
				cost += COST_DIAGONAL;
			if (width < diameter)
			{
				const Int missing = diameter - width;
				cost += 0.6f * (missing * COST_ORTHOGONAL);
			}
			if (c.state & RouteCell::BLOCKED_BY_ALLY)
			{
				c.state &= ~RouteCell::BLOCKED_BY_ALLY;
				keep(next, true);
			}
			if ((c.state & RouteCell::LISTED) && c.cost <= cost)
				continue;
			const uint16_t shortCost = static_cast<uint16_t>(cost);
			list(next, id, turn, shortCost, static_cast<uint16_t>(shortCost + estimate(x, y)));
			keep(next, true);
		}
	}
	m_map.m_isTunneling = false;
	finish();
	return nullptr;
}
