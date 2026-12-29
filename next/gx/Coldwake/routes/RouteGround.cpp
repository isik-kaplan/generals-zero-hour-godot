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

// Which cells of the ground can be walked on: the terrain itself, and the buildings and fences on it.

#include "PreRTS.h"
#include "routes/RouteSearch.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

RouteFootprint *TheRouteFootprint = nullptr;

void RouteFootprint::start(const Coord3D &pos)
{
	bounds.lo.x = REAL_TO_INT_FLOOR((pos.x + 0.5f) / PATHFIND_CELL_SIZE_F);
	bounds.lo.y = REAL_TO_INT_FLOOR((pos.y + 0.5f) / PATHFIND_CELL_SIZE_F);
	bounds.hi = bounds.lo;
}

void RouteFootprint::add(Int x, Int y)
{
	if (!cells.empty() && cells.back().x == x && cells.back().y == y)
		return;
	ICoord2D cell;
	cell.x = x;
	cell.y = y;
	cells.push_back(cell);
	bounds.lo.x = std::min(bounds.lo.x, x);
	bounds.lo.y = std::min(bounds.lo.y, y);
	bounds.hi.x = std::max(bounds.hi.x, x);
	bounds.hi.y = std::max(bounds.hi.y, y);
}

// The cells below a rectangle. It goes in half cells so that it leaves no holes, adding up as the original does: the sums must
// come to the same bits.
void RouteSearch::coverRectangle(const Object *obj, Real offsetX, Real halfX, Real halfY, RouteFootprint &footprint) const
{
	const Coord3D &pos = *obj->getPosition();
	const Real c = (Real)Cos(obj->getOrientation()), s = (Real)Sin(obj->getOrientation());
	const Real STEP = PATHFIND_CELL_SIZE_F * 0.5f;
	const Real columnX = c * STEP, columnY = s * STEP, rowX = s * STEP, rowY = -c * STEP;
	const Int columns = REAL_TO_INT_CEIL(2.0f * halfX / STEP), rows = REAL_TO_INT_CEIL(2.0f * halfY / STEP);
	Real startX = pos.x - offsetX * c - halfY * s;
	Real startY = pos.y + halfY * c - offsetX * s;
	for (Int row = 0; row < rows; ++row, startX += rowX, startY += rowY)
	{
		Real x = startX, y = startY;
		for (Int column = 0; column < columns; ++column, x += columnX, y += columnY)
		{
			const Int cellX = REAL_TO_INT_FLOOR((x + 0.5f) / PATHFIND_CELL_SIZE_F), cellY = REAL_TO_INT_FLOOR((y + 0.5f) / PATHFIND_CELL_SIZE_F);
			if (cellX >= 0 && cellY >= 0 && cellX < m_map.m_extent.hi.x && cellY < m_map.m_extent.hi.y)
				footprint.add(cellX, cellY);
		}
	}
}

void RouteSearch::coverCircle(const Object *obj, RouteFootprint &footprint) const
{
	const Coord3D &pos = *obj->getPosition();
	const Real radius = obj->getGeometryInfo().getMajorRadius();
	const Int left = REAL_TO_INT_FLOOR(0.5f + (pos.x - radius) / PATHFIND_CELL_SIZE_F) - 1, top = REAL_TO_INT_FLOOR(0.5f + (pos.y - radius) / PATHFIND_CELL_SIZE_F) - 1;
	Real size = radius / PATHFIND_CELL_SIZE_F;
	const Real centerX = pos.x / PATHFIND_CELL_SIZE_F, centerY = pos.y / PATHFIND_CELL_SIZE_F;
	size += 0.4f;
	const Real sizeSqr = size * size;
	const Int right = left + 2 * size + 2, bottom = top + 2 * size + 2;
	for (Int y = top; y < bottom; ++y)
		for (Int x = left; x < right; ++x)
		{
			const Real dx = x + 0.5f - centerX, dy = y + 0.5f - centerY;
			if (dx * dx + dy * dy <= sizeSqr && x >= 0 && y >= 0 && x < m_map.m_extent.hi.x && y < m_map.m_extent.hi.y)
				footprint.add(x, y);
		}
}

void RouteSearch::footprintOfFence(const Object *fence, RouteFootprint &footprint) const
{
	footprint.start(*fence->getPosition());
	// The original did not set this corner: whatever was in memory was either 0 or larger than the map.
	footprint.bounds.hi.x = footprint.bounds.hi.y = m_map.m_classifyFenceZeroInit ? 0 : 1000000;
	coverRectangle(fence, fence->getTemplate()->getFenceXOffset(), fence->getTemplate()->getFenceWidth() / 2, PATHFIND_CELL_SIZE_F / 10.0f, footprint);
}

void RouteSearch::footprintOfBuilding(const Object *building, RouteFootprint &footprint) const
{
	const GeometryInfo &geometry = building->getGeometryInfo();
	footprint.start(*building->getPosition());
	if (geometry.getGeomType() == GEOMETRY_BOX)
		coverRectangle(building, geometry.getMajorRadius(), geometry.getMajorRadius(), geometry.getMinorRadius(), footprint);
	else
		coverCircle(building, footprint);
}

// Puts a building on its cells or takes it away; returns whether anything changed.
Bool RouteSearch::applyFootprint(Object *obj, Bool insert, Bool isFence, const RouteFootprint &footprint)
{
	Bool changed = false;
	for (const ICoord2D &at : footprint.cells)
	{
		PathfindCell &cell = m_map.m_map[at.x][at.y];
		if (insert ? cell.setTypeAsObstacle(obj, isFence, at) : cell.removeObstacle(obj))
		{
			cell.setZone(PathfindZoneManager::UNINITIALIZED_ZONE);
			changed = true;
		}
	}
	return changed;
}

// Around a building: closes cells that are too narrow, and marks the cells next to it. The result has the type and PINCHED.
RouteEdges RouteSearch::planEdges(const IRegion2D &footprint, Bool insert) const
{
	RouteEdges edges;
	edges.at = footprint;
	edges.at.lo.x -= 2;
	edges.at.lo.y -= 2;
	edges.at.hi.x += 2;
	edges.at.hi.y += 2;
	edges.at.intersectWith(m_map.m_extent);
	const Int columns = edges.at.hi.x - edges.at.lo.x + 1, rows = edges.at.hi.y - edges.at.lo.y + 1;
	if (columns <= 0 || rows <= 0)
		return edges;

	const Int stride = rows + 2; // with one cell more on each side
	std::vector<uint8_t> type(static_cast<size_t>(columns + 2) * stride);
	for (Int x = 0; x < columns + 2; ++x)
		for (Int y = 0; y < stride; ++y)
		{
			uint8_t &t = type[x * stride + y];
			t = m_look[groundId(edges.at.lo.x + x - 1, edges.at.lo.y + y - 1)] & RouteTerrain::TYPE;
			if (!insert && t == PathfindCell::CELL_IMPASSABLE && x > 0 && y > 0 && x <= columns && y <= rows)
				t = PathfindCell::CELL_CLEAR;
		}
	edges.look.resize(static_cast<size_t>(columns) * rows);
	for (Int x = 0; x < columns; ++x)
		for (Int y = 0; y < rows; ++y)
		{
			const uint8_t *t = &type[(x + 1) * stride + y + 1];
			const auto isClear = [t](Int offset) { return t[offset] == PathfindCell::CELL_CLEAR ? 1 : 0; };
			const Int straight = isClear(1) + isClear(-1) + isClear(stride) + isClear(-stride);
			const Int all = straight + isClear(stride + 1) + isClear(stride - 1) + isClear(-stride + 1) + isClear(-stride - 1);
			const Bool besideBuilding = t[1] == PathfindCell::CELL_OBSTACLE || t[-1] == PathfindCell::CELL_OBSTACLE || t[stride] == PathfindCell::CELL_OBSTACLE || t[-stride] == PathfindCell::CELL_OBSTACLE;
			edges.look[x * rows + y] = *t != PathfindCell::CELL_CLEAR ? *t : straight < 2 || all < 4 ? uint8_t(PathfindCell::CELL_IMPASSABLE)
				: besideBuilding ? uint8_t(PathfindCell::CELL_CLEAR | RouteTerrain::PINCHED) : uint8_t(PathfindCell::CELL_CLEAR);
		}
	return edges;
}

template <typename Visit>
void RouteSearch::visitEdges(const RouteEdges &edges, Visit &&visit)
{
	size_t i = 0;
	if (!edges.look.empty())
		for (Int x = edges.at.lo.x; x <= edges.at.hi.x; ++x)
			for (Int y = edges.at.lo.y; y <= edges.at.hi.y; ++y, ++i)
				visit(m_map.m_map[x][y], edges.look[i]);
}

void RouteSearch::applyEdges(const RouteEdges &edges)
{
	visitEdges(edges, [](PathfindCell &cell, uint8_t look)
	{
		const PathfindCell::CellType type = static_cast<PathfindCell::CellType>(look & RouteTerrain::TYPE);
		const Bool pinched = (look & RouteTerrain::PINCHED) != 0;
		if (cell.getType() != type)
			cell.setType(type);
		if (cell.getPinched() != pinched)
			cell.setPinched(pinched);
	});
}

void RouteSearch::checkEdges(const RouteEdges &edges)
{
	visitEdges(edges, [](const PathfindCell &cell, uint8_t look)
	{
		stopIfRoutesDiffer("cells around a building", cell.getType() | (cell.getPinched() ? RouteTerrain::PINCHED : 0), look);
	});
}

// Compares the cells that the old code went over with those of the new one.
static void checkFootprint(const RouteFootprint &old, const RouteFootprint &now)
{
	static unsigned count = 0;
	stopIfRoutesDiffer("footprint, number of cells", static_cast<Int>(old.cells.size()), static_cast<Int>(now.cells.size()));
	for (size_t i = 0; i < old.cells.size(); ++i)
	{
		stopIfRoutesDiffer("footprint, x", old.cells[i].x, now.cells[i].x);
		stopIfRoutesDiffer("footprint, y", old.cells[i].y, now.cells[i].y);
	}
	stopIfRoutesDiffer("footprint, left", old.bounds.lo.x, now.bounds.lo.x);
	stopIfRoutesDiffer("footprint, top", old.bounds.lo.y, now.bounds.lo.y);
	stopIfRoutesDiffer("footprint, right", old.bounds.hi.x, now.bounds.hi.x);
	stopIfRoutesDiffer("footprint, bottom", old.bounds.hi.y, now.bounds.hi.y);
	if (++count % 500 == 0)
		printf("ROUTES compared: %u footprints of buildings and fences, all the same\n", count);
}

void Pathfinder::classifyFence(Object *obj, Bool insert)
{
	RouteFootprint now;
	if (TheRouteMode != ROUTES_OLD)
		m_routes->footprintOfFence(obj, now);
	if (TheRouteMode != ROUTES_NEW)
	{
		RouteFootprint old;
		TheRouteFootprint = &old;
		oldClassifyFence(obj, insert);
		TheRouteFootprint = nullptr;
		if (TheRouteMode == ROUTES_COMPARED)
			checkFootprint(old, now);
	}
	else if (m_routes->applyFootprint(obj, insert, true, now))
	{
		m_zoneManager.markZonesDirty();
		m_zoneManager.updateZonesForModify(m_map, m_layers, now.bounds, m_extent);
	}
}

void Pathfinder::internal_classifyObjectFootprint(Object *obj, Bool insert)
{
	RouteFootprint now;
	if (TheRouteMode != ROUTES_OLD)
		m_routes->footprintOfBuilding(obj, now);
	if (TheRouteMode != ROUTES_NEW)
	{
		RouteFootprint old;
		TheRouteFootprint = &old;
		oldInternalClassifyObjectFootprint(obj, insert);
		TheRouteFootprint = nullptr;
		if (TheRouteMode == ROUTES_COMPARED)
			checkFootprint(old, now);
		return;
	}
	m_zoneManager.markZonesDirty();
	m_routes->applyFootprint(obj, insert, false, now);
	m_zoneManager.updateZonesForModify(m_map, m_layers, now.bounds, m_extent);
	m_routes->applyEdges(m_routes->planEdges(now.bounds, insert));
}

// A building, fence or wall appears or goes away.
void Pathfinder::classifyObjectFootprint(Object *obj, Bool insert)
{
	if (TheRouteMode == ROUTES_OLD)
	{
		oldClassifyObjectFootprint(obj, insert);
		return;
	}
	if (obj->isKindOf(KINDOF_MINE) || obj->isKindOf(KINDOF_PROJECTILE) || obj->isKindOf(KINDOF_BRIDGE_TOWER))
		return;
	if (obj->getTemplate()->getFenceWidth() > 0.0f && !obj->isKindOf(KINDOF_DEFENSIVE_WALL))
	{
		classifyFence(obj, insert);
		return;
	}
	const Bool crater = obj->isKindOf(KINDOF_BLAST_CRATER);
	if (!insert)
	{
		if (crater)
			return; // stays for ever
		removeUnitFromPathfindMap(obj); // it can be the wreck of something that moved
		if (obj->isKindOf(KINDOF_WALK_ON_TOP_OF_WALL) && !m_layers[LAYER_WALL].isUnused())
			removeWall(obj);
	}
	if (!obj->isKindOf(KINDOF_STRUCTURE) || obj->isMobile() || obj->getGeometryInfo().getIsSmall())
		return;
	if (obj->getHeightAboveTerrain() > PATHFIND_CELL_SIZE_F && !crater)
		return; // up in the air
	internal_classifyObjectFootprint(obj, insert);
}

// Everybody on this piece of a wall falls down, and nobody can walk there any more.
void Pathfinder::removeWall(const Object *wall)
{
	ObjectID id = wall->getID();
	for (Int i = 0; i < m_numWallPieces; ++i)
		if (m_wallPieces[i] == id)
			m_wallPieces[i] = INVALID_ID;
	for (Object *unit = TheGameLogic->getFirstObject(); unit; unit = unit->getNextObject())
	{
		if (unit->getLayer() != LAYER_WALL || !m_layers[LAYER_WALL].isPointOnWall(&id, 1, unit->getPosition()))
			continue;
		DamageInfo fall;
		fall.in.m_damageType = DAMAGE_FALLING;
		fall.in.m_deathType = DEATH_SPLATTED;
		fall.in.m_sourceID = unit->getID();
		fall.in.m_amount = HUGE_DAMAGE_AMOUNT;
		unit->attemptDamage(&fall);
	}
	m_layers[LAYER_WALL].classifyWallCells(m_wallPieces, m_numWallPieces);
}

// The terrain alone: a cell is water when one of its corners is, or cliff; cliffs grow by one cell, and the cells next to them are pinched.
RouteEdges RouteSearch::planGround() const
{
	RouteEdges ground;
	ground.at = m_map.m_extent;
	const Int left = ground.at.lo.x, top = ground.at.lo.y, columns = ground.at.hi.x - left + 1, rows = ground.at.hi.y - top + 1;
	std::vector<uint8_t> water(static_cast<size_t>(columns + 1) * (rows + 1));
	for (Int x = 0; x <= columns; ++x)
		for (Int y = 0; y <= rows; ++y)
			water[x * (rows + 1) + y] = TheTerrainLogic->isUnderwater((left + x) * PATHFIND_CELL_SIZE_F, (top + y) * PATHFIND_CELL_SIZE_F);

	const Int stride = rows + 2;
	std::vector<uint8_t> look(static_cast<size_t>(columns + 2) * stride, RouteTerrain::OFF_MAP);
	std::vector<Int> cliffs;
	for (Int x = 0; x < columns; ++x)
		for (Int y = 0; y < rows; ++y)
		{
			const uint8_t *corner = &water[x * (rows + 1) + y];
			const Int i = (x + 1) * stride + y + 1;
			if (m_map.m_map[left + x][top + y].getType() == PathfindCell::CELL_OBSTACLE)
				look[i] = PathfindCell::CELL_OBSTACLE;
			else if (corner[0] || corner[1] || corner[rows + 1] || corner[rows + 2])
				look[i] = PathfindCell::CELL_WATER;
			else if (TheTerrainLogic->isCliffCell((left + x) * PATHFIND_CELL_SIZE_F, (top + y) * PATHFIND_CELL_SIZE_F))
			{
				look[i] = PathfindCell::CELL_CLIFF;
				cliffs.push_back(i);
			}
			else
				look[i] = PathfindCell::CELL_CLEAR;
		}
	const Int around[8] = { 1, -1, stride, -stride, stride + 1, stride - 1, -stride + 1, -stride - 1 };
	const auto grow = [&](size_t from, uint8_t into)
	{
		for (const size_t end = cliffs.size(); from < end; ++from)
			for (const Int step : around)
			{
				const Int next = cliffs[from] + step;
				if (look[next] != PathfindCell::CELL_CLEAR)
					continue;
				look[next] = into;
				if (into != (PathfindCell::CELL_CLEAR | RouteTerrain::PINCHED))
					cliffs.push_back(next);
			}
	};
	grow(0, PathfindCell::CELL_CLIFF | RouteTerrain::PINCHED);
	grow(0, PathfindCell::CELL_CLEAR | RouteTerrain::PINCHED);

	ground.look.resize(static_cast<size_t>(columns) * rows);
	for (Int x = 0; x < columns; ++x)
		for (Int y = 0; y < rows; ++y)
			ground.look[x * rows + y] = look[(x + 1) * stride + y + 1];
	return ground;
}

void Pathfinder::classifyMap()
{
	RouteEdges ground;
	if (TheRouteMode != ROUTES_OLD)
		ground = m_routes->planGround();
	if (TheRouteMode == ROUTES_NEW)
		m_routes->applyEdges(ground);
	else
		oldClassifyGround();
	if (TheRouteMode == ROUTES_COMPARED)
	{
		m_routes->checkEdges(ground);
		printf("ROUTES compared: the whole ground, %zu cells, all the same\n", ground.look.size());
	}

	for (Int i = 0; i < LAYER_LAST; ++i)
		if (!m_layers[i].isUnused())
			m_layers[i].classifyCells();
	if (!m_layers[LAYER_WALL].isUnused())
		m_layers[LAYER_WALL].classifyWallCells(m_wallPieces, m_numWallPieces);
	m_zoneManager.calculateZones(m_map, m_layers, m_extent);
}
