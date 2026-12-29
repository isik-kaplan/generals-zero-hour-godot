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

// Units that wait for a route, and units that have to make room for others.

#include "PreRTS.h"
#include "routes/RouteSearch.h"
#include "Common/LatchRestore.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

Bool Pathfinder::queueForPath(ObjectID id)
{
	const auto after = [](Int slot) { return slot + 1 < PATHFIND_QUEUE_LEN ? slot + 1 : 0; };
	Int slot = m_queuePRHead;
	while (slot != m_queuePRTail && m_queuedPathfindRequests[slot] != id)
		slot = after(slot);
	const Bool waits = slot != m_queuePRTail, isFull = after(m_queuePRTail) == m_queuePRHead;
	if (TheRouteMode != ROUTES_NEW)
	{
		const Int tail = m_queuePRTail;
		const Bool old = oldQueueForPath(id);
		if (TheRouteMode == ROUTES_COMPARED)
		{
			stopIfRoutesDiffer("queueForPath", old, waits || !isFull);
			stopIfRoutesDiffer("queueForPath, end of the queue", m_queuePRTail, waits || isFull ? tail : after(tail));
		}
		return old;
	}
	if (!waits && !isFull)
	{
		m_queuedPathfindRequests[m_queuePRTail] = id;
		m_queuePRTail = after(m_queuePRTail);
	}
	return waits || !isFull;
}

// Searches the routes of the units that wait, until enough cells have been looked at in this step.
void Pathfinder::processPathfindQueue()
{
	if (TheRouteMode == ROUTES_OLD)
	{
		oldProcessPathfindQueue();
		return;
	}
	if (!m_isMapReady)
		return;
	if (m_zoneManager.needToCalculateZones())
	{
		m_zoneManager.calculateZones(m_map, m_layers, m_extent);
		return; // enough work for one step
	}
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	m_logicalExtent.lo.x = REAL_TO_INT_FLOOR(extent.lo.x / PATHFIND_CELL_SIZE_F);
	m_logicalExtent.lo.y = REAL_TO_INT_FLOOR(extent.lo.y / PATHFIND_CELL_SIZE_F);
	m_logicalExtent.hi.x = REAL_TO_INT_FLOOR(extent.hi.x / PATHFIND_CELL_SIZE_F) - 1;
	m_logicalExtent.hi.y = REAL_TO_INT_FLOOR(extent.hi.y / PATHFIND_CELL_SIZE_F) - 1;

	m_cumulativeCellsAllocated = 0;
	while (m_cumulativeCellsAllocated < PATHFIND_CELLS_PER_FRAME && m_queuePRTail != m_queuePRHead)
	{
		Object *obj = TheGameLogic->findObjectByID(m_queuedPathfindRequests[m_queuePRHead]);
		m_queuedPathfindRequests[m_queuePRHead] = INVALID_ID;
		if (AIUpdateInterface *ai = obj ? obj->getAIUpdateInterface() : nullptr)
			ai->doPathfind(this);
		m_queuePRHead = m_queuePRHead + 1 < PATHFIND_QUEUE_LEN ? m_queuePRHead + 1 : 0; // only now: units that ask meanwhile see this place as taken
	}
}

// -------- making room --------

RouteAllies::RouteAllies(Pathfinder &map, Object *obj)
	: m_map(map), m_obj(obj), m_ignored(obj->getAIUpdateInterface() ? obj->getAIUpdateInterface()->getIgnoredObstacleID() : INVALID_ID)
{
}

// The ally that stands on this cell and has nothing better to do.
Object *RouteAllies::idleAllyOn(const PathfindCell *cell) const
{
	const ObjectID id = cell ? cell->getPosUnit() : INVALID_ID;
	if (id == INVALID_ID || id == m_obj->getID() || id == m_ignored)
		return nullptr;
	Object *unit = TheGameLogic->findObjectByID(id);
	if (!unit || m_obj->getRelationship(unit) != ALLIES || !unit->getAI() || unit->getAI()->isMoving() || unit->testStatus(OBJECT_STATUS_IS_USING_ABILITY) || unit->getAI()->isBusy())
		return nullptr;
	return unit;
}

RouteAlliesOnPath::RouteAlliesOnPath(Pathfinder &map, Object *obj, Path *path, Int radius, Bool centerInCell)
	: RouteAllies(map, obj), m_path(path), m_node(path->getLastNode()), m_radius(radius), m_width(2 * radius + (centerInCell ? 1 : 0))
{
	enterNode();
}

void RouteAlliesOnPath::enterNode()
{
	m_next = 0;
	if (m_node && m_node != m_path->getFirstNode())
		m_map.worldToCell(m_node->getPosition(), &m_center);
	else
		m_node = nullptr;
}

// Goes on where the last call stopped, and looks at everything anew: the order to the last ally may have changed it.
Object *RouteAlliesOnPath::next()
{
	for (; m_node; m_node = m_node->getPrevious(), enterNode())
		while (m_next < m_width * m_width)
		{
			const Int i = m_next++;
			Object *unit = idleAllyOn(m_map.getCell(m_node->getLayer(), m_center.x - m_radius + i / m_width, m_center.y - m_radius + i % m_width));
			// Infantry walks through infantry, and moves vehicles only when they are really in the way.
			if (!unit || unit->getAI()->isAttacking() || (m_obj->isKindOf(KINDOF_INFANTRY) && (unit->isKindOf(KINDOF_INFANTRY) || !m_path->getBlockedByAlly())))
				continue;
			return unit;
		}
	return nullptr;
}

static ICoord2D cellAt(Pathfinder &map, const Coord3D &pos)
{
	ICoord2D cell;
	map.worldToCell(&pos, &cell);
	return cell;
}

RouteAlliesOnLine::RouteAlliesOnLine(Pathfinder &map, Object *obj, const Coord3D &to, PathfindLayerEnum layer)
	: RouteAllies(map, obj), m_at(cellAt(map, *obj->getPosition())), m_walk(m_at, cellAt(map, to)), m_layer(layer)
{
}

Object *RouteAlliesOnLine::next()
{
	while (m_walk.visits >= 0)
	{
		const PathfindCell *cell = m_map.getCell(m_layer, m_at.x, m_at.y);
		if (!cell)
			break;
		Object *unit = idleAllyOn(cell);
		if (m_walk.visits-- > 0)
		{
			if (m_walk.nextIsX())
				m_at.x += m_walk.signX;
			else
				m_at.y += m_walk.signY;
		}
		if (unit)
			return unit;
	}
	m_walk.visits = -1;
	return nullptr;
}

void RouteAllies::check(const Object *old)
{
	static unsigned count = 0;
	const Object *now = next();
	stopIfRoutesDiffer("an ally makes room", old ? old->getID() : INVALID_ID, now ? now->getID() : INVALID_ID);
	if (old && ++count % 1000 == 0)
		printf("ROUTES compared: %u allies made room, all the same\n", count);
}

Bool Pathfinder::moveAllies(Object *obj, Path *path)
{
	// Bulldozers and trucks always want a clear way.
	if (!path->getBlockedByAlly() && !obj->isKindOf(KINDOF_DOZER) && !obj->isKindOf(KINDOF_HARVESTER))
		return false;
	LatchRestore<Int> depth(m_moveAlliesDepth, m_moveAlliesDepth + 1);
	if (m_moveAlliesDepth > MOVE_ALLIES_MAX_DEPTH)
		return false;
	Int radius;
	Bool centerInCell;
	getRadiusAndCenter(obj, radius, centerInCell);
	RouteAlliesOnPath allies(*this, obj, path, radius, centerInCell);
	if (TheRouteMode == ROUTES_NEW)
		while (Object *ally = allies.next())
			ally->getAI()->aiMoveAwayFromUnit(obj, CMD_FROM_AI);
	else
		oldMoveAllies(obj, path, TheRouteMode == ROUTES_COMPARED ? &allies : nullptr);
	return true;
}

void Pathfinder::moveAlliesAwayFromDestination(Object *obj, const Coord3D &destination)
{
	PathfindLayerEnum layer = obj->getLayer();
	if (layer == LAYER_GROUND)
		layer = TheTerrainLogic->getLayerForDestination(&destination);
	RouteAlliesOnLine allies(*this, obj, destination, layer);
	if (TheRouteMode == ROUTES_NEW)
		while (Object *ally = allies.next())
			ally->getAI()->aiMoveAwayFromUnit(obj, CMD_FROM_AI);
	else
		oldMoveAlliesAwayFromDestination(obj, destination, TheRouteMode == ROUTES_COMPARED ? &allies : nullptr);
}

// -------- broken bridges --------

// The broken bridge that would join two places which no way joins now.
Bool RouteSearch::brokenBridgeBetween(const LocomotorSet &locomotorSet, const Coord3D *from, const Coord3D *to, ObjectID &bridge)
{
	PathfindZoneManager &zones = m_map.m_zoneManager;
	const LocomotorSurfaceTypeMask surfaces = locomotorSet.getValidSurfaces();
	const auto zoneOf = [&](const Coord3D *pos) -> Int
	{
		const PathfindCell *cell = m_map.getClippedCell(TheTerrainLogic->getLayerForDestination(pos), pos);
		return zones.getEffectiveZone(surfaces, false, zones.getEffectiveTerrainZone(zones.getEffectiveZone(surfaces, false, cell->getZone())));
	};
	bridge = INVALID_ID;
	const Int zoneTo = zoneOf(to), zoneFrom = zoneOf(from);
	if (zoneTo == zoneFrom)
		return false;
	for (PathfindLayer &layer : m_map.m_layers)
		if (layer.isDestroyed() && layer.connectsZones(&zones, locomotorSet, zoneFrom, zoneTo))
		{
			bridge = layer.getBridgeID();
			return true;
		}
	return false;
}

Bool Pathfinder::findBrokenBridge(const LocomotorSet &locomotorSet, const Coord3D *from, const Coord3D *to, ObjectID *bridgeID)
{
	if (TheRouteMode == ROUTES_NEW)
		return m_routes->brokenBridgeBetween(locomotorSet, from, to, *bridgeID);
	const Bool old = oldFindBrokenBridge(locomotorSet, from, to, bridgeID);
	if (TheRouteMode == ROUTES_COMPARED)
	{
		static unsigned count = 0, found = 0;
		ObjectID bridge;
		stopIfRoutesDiffer("findBrokenBridge", old, m_routes->brokenBridgeBetween(locomotorSet, from, to, bridge));
		stopIfRoutesDiffer("findBrokenBridge, bridge", *bridgeID, bridge);
		found += old;
		if (++count % 1000 == 0 || old)
			printf("ROUTES compared: %u searches for broken bridges, %u found, all the same\n", count, found);
	}
	return old;
}
