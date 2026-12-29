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

// Which cells of a bridge or wall a unit can walk on, and where it can step on it from the ground.

#include "PreRTS.h"
#include "routes/RouteSearch.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "WWMath/wwmath.h"

// The cells that bounds touches and one more on every side.
void PathfindLayer::makeCells(const Region2D &bounds, const IRegion2D &extent)
{
	m_xOrigin = std::max<Int>(REAL_TO_INT_FLOOR(bounds.lo.x / PATHFIND_CELL_SIZE) - 1, extent.lo.x);
	m_yOrigin = std::max<Int>(REAL_TO_INT_FLOOR(bounds.lo.y / PATHFIND_CELL_SIZE) - 1, extent.lo.y);
	const Int endX = std::min<Int>(REAL_TO_INT_CEIL(bounds.hi.x / PATHFIND_CELL_SIZE) + 1, extent.hi.x);
	const Int endY = std::min<Int>(REAL_TO_INT_CEIL(bounds.hi.y / PATHFIND_CELL_SIZE) + 1, extent.hi.y);
	m_width = m_height = 0;
	if (endX <= m_xOrigin || endY <= m_yOrigin)
		return;
	m_width = endX - m_xOrigin;
	m_height = endY - m_yOrigin;
	m_blockOfMapCells = MSGNEW("PathfindMapCells") PathfindCell[m_width * m_height];
	m_layerCells = MSGNEW("PathfindMapCells") PathfindCellP[m_width];
	for (Int i = 0; i < m_width; ++i)
		m_layerCells[i] = m_blockOfMapCells + i * m_height;
}

void PathfindLayer::newAllocateCells(const IRegion2D *extent)
{
	if (m_bridge)
		makeCells(*m_bridge->getBounds(), *extent);
}

void PathfindLayer::newAllocateCellsForWallLayer(const IRegion2D *extent, ObjectID *wallPieces, Int numPieces)
{
	if (m_layer != LAYER_WALL)
		return;
	Region2D all;
	Bool any = false;
	for (Int i = 0; i < numPieces; ++i)
	{
		const Object *piece = TheGameLogic->findObjectByID(wallPieces[i]);
		if (!piece)
			continue;
		Region2D bounds;
		piece->getGeometryInfo().get2DBounds(*piece->getPosition(), piece->getOrientation(), bounds);
		if (any)
			all.uniteWith(bounds);
		else
			all = bounds;
		any = true;
	}
	if (any) // the original goes on with whatever is in memory
		makeCells(all, *extent);
}

// Makes all cells anew: clear where all four corners are on it, impassable where none is.
template <typename IsOn>
void PathfindLayer::classifyByCorners(IsOn &&isOn)
{
	std::vector<uint8_t> on(static_cast<size_t>(m_width + 1) * (m_height + 1));
	for (Int i = 0; i <= m_width; ++i)
		for (Int j = 0; j <= m_height; ++j)
		{
			Coord3D corner;
			corner.set((i + m_xOrigin) * PATHFIND_CELL_SIZE_F, (j + m_yOrigin) * PATHFIND_CELL_SIZE_F, 0.0f);
			on[i * (m_height + 1) + j] = isOn(corner);
		}
	for (Int i = 0; i < m_width; ++i)
		for (Int j = 0; j < m_height; ++j)
		{
			const uint8_t *corner = &on[i * (m_height + 1) + j];
			const Int count = corner[0] + corner[1] + corner[m_height + 1] + corner[m_height + 2];
			PathfindCell &cell = m_layerCells[i][j];
			cell.reset();
			cell.setLayer(m_layer);
			cell.setType(count == 4 ? PathfindCell::CELL_CLEAR : count ? PathfindCell::CELL_BRIDGE_IMPASSABLE : PathfindCell::CELL_IMPASSABLE);
		}
}

void PathfindLayer::newClassifyCells()
{
	m_startCell.x = m_startCell.y = m_endCell.x = m_endCell.y = -1;
	if (m_width == 0)
		return;
	classifyByCorners([this](const Coord3D &corner) { return m_bridge->isPointOnBridge(&corner); });

	Pathfinder &map = *TheAI->pathfinder();
	for (Int i = 0; i < m_width; ++i)
		for (Int j = 0; j < m_height; ++j)
		{
			PathfindCell &cell = m_layerCells[i][j];
			PathfindCell *ground = map.getCell(LAYER_GROUND, i + m_xOrigin, j + m_yOrigin);
			Region2D bounds;
			bounds.lo.x = (i + m_xOrigin) * PATHFIND_CELL_SIZE_F;
			bounds.lo.y = (j + m_yOrigin) * PATHFIND_CELL_SIZE_F;
			bounds.hi.x = bounds.lo.x + PATHFIND_CELL_SIZE_F;
			bounds.hi.y = bounds.lo.y + PATHFIND_CELL_SIZE_F;
			if (cell.getType() != PathfindCell::CELL_CLEAR)
			{
				if (m_bridge->isCellOnSide(&bounds))
					cell.setType(PathfindCell::CELL_BRIDGE_IMPASSABLE);
				else if (m_bridge->isCellEntryPoint(&bounds))
				{
					cell.setType(PathfindCell::CELL_CLEAR);
					cell.setConnectLayer(LAYER_GROUND);
					ground->setConnectLayer(m_layer);
				}
				else if (m_bridge->isCellOnEnd(&bounds))
					cell.setType(PathfindCell::CELL_CLEAR);
			}
			if (cell.getType() == PathfindCell::CELL_IMPASSABLE || cell.getConnectLayer() == LAYER_GROUND || ground->getType() == PathfindCell::CELL_OBSTACLE)
				continue;
			// Nobody fits below the bridge where it is too low.
			Coord3D center;
			center.set(bounds.lo.x + PATHFIND_CELL_SIZE / 2, bounds.lo.y + PATHFIND_CELL_SIZE / 2, 0.0f);
			if (TheTerrainLogic->getLayerHeight(center.x, center.y, LAYER_GROUND) + LAYER_Z_CLOSE_ENOUGH_F > m_bridge->getBridgeHeight(&center, nullptr))
				ground->setType(PathfindCell::CELL_BRIDGE_IMPASSABLE);
		}

	// The cells on the ground right before both ends.
	BridgeInfo info;
	m_bridge->getBridgeInfo(&info);
	Coord3D dir = info.to;
	dir.x -= info.from.x;
	dir.y -= info.from.y;
	dir.z -= info.from.z;
	dir.normalize();
	dir.x *= PATHFIND_CELL_SIZE_F * 0.7f;
	dir.y *= PATHFIND_CELL_SIZE_F * 0.7f;
	m_startCell.x = REAL_TO_INT_FLOOR((info.from.x - dir.x) / PATHFIND_CELL_SIZE_F);
	m_startCell.y = REAL_TO_INT_FLOOR((info.from.y - dir.y) / PATHFIND_CELL_SIZE_F);
	m_endCell.x = REAL_TO_INT_FLOOR((info.to.x + dir.x) / PATHFIND_CELL_SIZE_F);
	m_endCell.y = REAL_TO_INT_FLOOR((info.to.y + dir.y) / PATHFIND_CELL_SIZE_F);
	if (m_destroyed)
		closeAll(PathfindCell::CELL_BRIDGE_IMPASSABLE);
}

void PathfindLayer::closeAll(Int type)
{
	for (Int i = 0; i < m_width; ++i)
		for (Int j = 0; j < m_height; ++j)
		{
			PathfindCell &cell = m_layerCells[i][j];
			if (cell.getConnectLayer() == LAYER_GROUND)
				TheAI->pathfinder()->getCell(LAYER_GROUND, i + m_xOrigin, j + m_yOrigin)->setConnectLayer(LAYER_INVALID);
			cell.setType(static_cast<PathfindCell::CellType>(type));
		}
}

void PathfindLayer::newClassifyWallCells(ObjectID *wallPieces, Int numPieces)
{
	if (m_layer != LAYER_WALL || !m_layerCells)
		return;
	classifyByCorners([&](const Coord3D &corner) { return newIsPointOnWall(wallPieces, numPieces, &corner); });
	if (m_destroyed)
		closeAll(PathfindCell::CELL_IMPASSABLE);

	// Nobody walks on the outermost row of cells.
	std::vector<PathfindCell *> edge;
	for (Int i = 1; i < m_width - 1; ++i)
		for (Int j = 1; j < m_height - 1; ++j)
		{
			Bool inside = true;
			for (Int k = 0; k < 9; ++k)
				inside = inside && m_layerCells[i - 1 + k / 3][j - 1 + k % 3].getType() == PathfindCell::CELL_CLEAR;
			if (!inside && m_layerCells[i][j].getType() == PathfindCell::CELL_CLEAR)
				edge.push_back(&m_layerCells[i][j]);
		}
	for (PathfindCell *cell : edge)
		cell->setType(PathfindCell::CELL_CLIFF);
}

// Asks the new code, the old code or both.
template <typename New, typename Old>
void PathfindLayer::classify(const char *what, New &&byNew, Old &&byOld)
{
	if (TheRouteMode == ROUTES_NEW)
		byNew();
	else
	{
		typedef std::vector<Int> State;
		const auto ground = [this](Int i) { return TheAI->pathfinder()->getCell(LAYER_GROUND, m_xOrigin + i / m_height, m_yOrigin + i % m_height); };
		const Int count = m_width * m_height;
		const auto state = [&]
		{
			State s = { m_startCell.x, m_startCell.y, m_endCell.x, m_endCell.y };
			for (Int i = 0; i < count; ++i)
				for (const PathfindCell *cell : { static_cast<const PathfindCell *>(&m_blockOfMapCells[i]), static_cast<const PathfindCell *>(ground(i)) })
				{
					s.push_back(cell->getType());
					s.push_back(cell->getConnectLayer());
					s.push_back(cell->getLayer() * 2 + cell->getPinched());
				}
			return s;
		};
		const State before = state();
		byOld();
		if (TheRouteMode == ROUTES_OLD)
			return;
		const State old = state();
		for (Int i = 0; i < count; ++i)
		{
			ground(i)->setType(static_cast<PathfindCell::CellType>(before[4 + i * 6 + 3]));
			ground(i)->setConnectLayer(static_cast<PathfindLayerEnum>(before[4 + i * 6 + 4]));
		}
		byNew();
		const State now = state();
		for (size_t i = 0; i < old.size(); ++i)
			stopIfRoutesDiffer(what, old[i], now[i]);
		printf("ROUTES compared: %s %d with %d cells, destroyed %d, the same\n", what, m_layer, count, m_destroyed);
	}
}

void PathfindLayer::classifyCells()
{
	if (TheRoutesCompareMore && m_width) // also as if it were destroyed or repaired, which battles hardly ever do
	{
		m_destroyed = !m_destroyed;
		classify("bridge, invented", [this] { newClassifyCells(); }, [this] { oldClassifyCells(); });
		closeAll(PathfindCell::CELL_CLEAR);
		m_destroyed = !m_destroyed;
	}
	classify("bridge", [this] { newClassifyCells(); }, [this] { oldClassifyCells(); });
}

void PathfindLayer::classifyWallCells(ObjectID *wallPieces, Int numPieces)
{
	classify("wall", [&] { newClassifyWallCells(wallPieces, numPieces); }, [&] { oldClassifyWallCells(wallPieces, numPieces); });
}

// Whether a broken bridge would join two zones.
Bool PathfindLayer::newConnectsZones(PathfindZoneManager *zones, const LocomotorSet &locomotorSet, Int zone1, Int zone2)
{
	Bool found1 = false, found2 = false;
	for (Int i = 0; m_destroyed && i < m_width * m_height; ++i)
	{
		if (m_blockOfMapCells[i].getConnectLayer() != LAYER_GROUND)
			continue;
		const PathfindCell *ground = TheAI->pathfinder()->getCell(LAYER_GROUND, m_xOrigin + i / m_height, m_yOrigin + i % m_height);
		const Int zone = zones->getEffectiveTerrainZone(zones->getEffectiveZone(locomotorSet.getValidSurfaces(), true, ground->getZone()));
		found1 = found1 || zone == zone1;
		found2 = found2 || zone == zone2;
	}
	return found1 && found2;
}

Bool PathfindLayer::newIsPointOnWall(ObjectID *wallPieces, Int numPieces, const Coord3D *pt)
{
	for (Int i = 0; i < numPieces; ++i)
	{
		const Object *piece = TheGameLogic->findObjectByID(wallPieces[i]);
		if (!piece)
			continue;
		const GeometryInfo &geometry = piece->getGeometryInfo();
		const Real major = geometry.getMajorRadius(), minor = geometry.getGeomType() == GEOMETRY_SPHERE ? major : geometry.getMinorRadius();
		const Real c = (Real)Cos(-piece->getOrientation()), s = (Real)Sin(-piece->getOrientation());
		const Real x = pt->x - piece->getPosition()->x, y = pt->y - piece->getPosition()->y;
		if ((Real)WWMath::Fabs(x * c - y * s) <= major && (Real)WWMath::Fabs(x * s + y * c) <= minor)
			return true;
	}
	return false;
}

template <typename New, typename Old>
void PathfindLayer::allocate(New &&byNew, Old &&byOld)
{
	if (TheRouteMode != ROUTES_NEW)
		byOld();
	if (TheRouteMode == ROUTES_OLD)
		return;
	const Int old[4] = { m_xOrigin, m_yOrigin, m_width, m_height };
	delete[] m_layerCells;
	delete[] m_blockOfMapCells;
	m_layerCells = nullptr;
	m_blockOfMapCells = nullptr;
	byNew();
	if (TheRouteMode != ROUTES_COMPARED)
		return;
	const Int now[4] = { m_xOrigin, m_yOrigin, m_width, m_height };
	for (Int i = 0; i < 4; ++i)
		stopIfRoutesDiffer("size of a bridge", old[i], now[i]);
}

void PathfindLayer::allocateCells(const IRegion2D *extent)
{
	allocate([&] { newAllocateCells(extent); }, [&] { oldAllocateCells(extent); });
}

void PathfindLayer::allocateCellsForWallLayer(const IRegion2D *extent, ObjectID *wallPieces, Int numPieces)
{
	allocate([&] { newAllocateCellsForWallLayer(extent, wallPieces, numPieces); }, [&] { oldAllocateCellsForWallLayer(extent, wallPieces, numPieces); });
}

Bool PathfindLayer::connectsZones(PathfindZoneManager *zones, const LocomotorSet &locomotorSet, Int zone1, Int zone2)
{
	if (TheRouteMode == ROUTES_NEW)
		return newConnectsZones(zones, locomotorSet, zone1, zone2);
	const Bool old = oldConnectsZones(zones, locomotorSet, zone1, zone2);
	if (TheRouteMode == ROUTES_COMPARED)
		stopIfRoutesDiffer("connectsZones", old, newConnectsZones(zones, locomotorSet, zone1, zone2));
	return old;
}

Bool PathfindLayer::isPointOnWall(ObjectID *wallPieces, Int numPieces, const Coord3D *pt)
{
	if (TheRouteMode == ROUTES_NEW)
		return newIsPointOnWall(wallPieces, numPieces, pt);
	const Bool old = oldIsPointOnWall(wallPieces, numPieces, pt);
	if (TheRouteMode == ROUTES_COMPARED)
		stopIfRoutesDiffer("isPointOnWall", old, newIsPointOnWall(wallPieces, numPieces, pt));
	return old;
}

// ZHE_COMPARE=routes-more: asks for every bridge, as if it were broken, whether it joins its two ends and whether it joins the route.
void RouteSearch::compareBridges(const LocomotorSet &locomotorSet, const Coord3D &from, const Coord3D &to)
{
	static unsigned count = 0, joined = 0;
	PathfindZoneManager &zones = m_map.m_zoneManager;
	const auto zoneOf = [&](const PathfindCell *cell)
	{
		return cell ? static_cast<Int>(zones.getEffectiveTerrainZone(zones.getEffectiveZone(locomotorSet.getValidSurfaces(), true, cell->getZone()))) : -1;
	};
	for (PathfindLayer &layer : m_map.m_layers)
	{
		if (!layer.m_width)
			continue;
		const Bool destroyed = layer.m_destroyed;
		layer.m_destroyed = true;
		const Int ends[4] = { zoneOf(m_map.getCell(LAYER_GROUND, layer.m_startCell.x, layer.m_startCell.y)), zoneOf(m_map.getCell(LAYER_GROUND, layer.m_endCell.x, layer.m_endCell.y)),
			zoneOf(m_map.getCell(LAYER_GROUND, &from)), zoneOf(m_map.getCell(LAYER_GROUND, &to)) };
		for (Int i = 0; i < 4; ++i)
			joined += layer.connectsZones(&zones, locomotorSet, ends[i], ends[(i + 1) % 4]);
		layer.m_destroyed = destroyed;
		if ((count += 4) % 4000 == 0)
			printf("ROUTES compared: %u questions about broken bridges, %u joined, all the same\n", count, joined);
	}
}
