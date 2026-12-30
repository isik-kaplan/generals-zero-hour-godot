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

// Whether a unit can go to a place in a straight line. Every moving unit asks this on every step.

#include "PreRTS.h"
#include "routes/RouteSearch.h"
#include "routes/RouteSteps.h"
#include "GameLogic/Object.h"

#include <cstring>

// Whether the line visits this cell. The step beyond its end is left out.
static Bool visits(const LineWalk &line, const ICoord2D &from, const ICoord2D &cell)
{
	const Int x = (cell.x - from.x) * line.signX, y = (cell.y - from.y) * line.signY;
	const Int ahead = line.alongX ? x : y, aside = line.alongX ? y : x;
	if (ahead < 0 || ahead > line.den || aside < 0 || aside > line.add || line.den == 0)
		return false;
	const Int sum = line.den / 2 + ahead * line.add;
	return aside == sum / line.den || (ahead < line.den && aside == (sum + line.add) / line.den); // the second: the corner before the next step
}

Bool RouteSearch::isLinePassable(const Object *obj, LocomotorSurfaceTypeMask surfaces, PathfindLayerEnum layer,
	const Coord3D &from, const Coord3D &to, Bool blocked, Bool allowPinched)
{
	ICoord2D at, end;
	m_map.worldToCell(&from, &at);
	m_map.worldToCell(&to, &end);
	Int radius;
	Bool centerInCell;
	m_map.getRadiusAndCenter(obj, radius, centerInCell);
	const Bool crusher = obj ? obj->getCrusherLevel() > 0 : false;

	// Whether units (and the edge of the map) let us through one cell.
	const auto unitsLetPass = [&](PathfindLayerEnum cellLayer) -> Bool
	{
		return isFree(unitsInWay(obj, cellLayer, at.x, at.y, radius, centerInCell, blocked ? MOVING_TOO : ONLY_STANDING));
	};
	const auto terrainLetsPass = [&](RouteId id, uint8_t look) -> Bool
	{
		const uint8_t type = look & RouteTerrain::TYPE;
		if (!allowPinched && (look & RouteTerrain::PINCHED))
			return false;
		return (Pathfinder::validLocomotorSurfacesForCellType(static_cast<PathfindCell::CellType>(type)) & surfaces) != 0
			|| (crusher && (look & RouteTerrain::FENCE))
			|| (type == PathfindCell::CELL_OBSTACLE && cellOf(id)->isObstaclePresent(m_map.m_ignoreObstacleID));
	};

	LineWalk walk(at, end);
	const IRegion2D &e = m_map.m_extent;
	const Int margin = radius + 1; // for the step past the end
	const auto isInside = [&](const ICoord2D &cell)
	{
		return cell.x >= e.lo.x + margin && cell.x <= e.hi.x - margin && cell.y >= e.lo.y + margin && cell.y <= e.hi.y - margin;
	};

	if (layer != LAYER_GROUND || !isInside(at) || !isInside(end))
	{
		RouteId id = idOf(layer, at.x, at.y);
		PathfindLayerEnum previousLayer = LAYER_INVALID;
		for (;; --walk.visits)
		{
			if (!id)
				return true; // the line leaves the map
			const PathfindLayerEnum cellLayer = layerOf(id);
			const uint8_t look = lookOf(id);
			if (!unitsLetPass(cellLayer))
				return false;
			// On a bridge everything that is clear is good.
			const Bool goesOnOverBridge = cellLayer != LAYER_GROUND && previousLayer == cellLayer && (look & RouteTerrain::TYPE) == PathfindCell::CELL_CLEAR
				&& (allowPinched || !(look & RouteTerrain::PINCHED));
			if (!goesOnOverBridge && !terrainLetsPass(id, look))
				return false;
			if (walk.visits == 0)
				return true;
			previousLayer = cellLayer;
			if (walk.nextIsX())
				at.x += walk.signX;
			else
				at.y += walk.signY;
			id = idOf(layer, at.x, at.y);
		}
	}

	// Routes are shortened by trying many lines that end next to each other, and most fail at the same cell.
	for (const ICoord2D &cell : m_blocked.cells)
		if (m_blocked.isOn && cell.x >= 0 && visits(walk, at, cell))
			return false;
	const auto isBlocked = [&]
	{
		if (m_blocked.isOn)
			m_blocked.cells[m_blocked.next++ % BlockedCells::COUNT] = at;
		return false;
	};

	// On the ground. A step brings only one new row or column of cells below the unit, so that is all that has to be looked at.
	// When somebody is there, the whole place is checked until we are past him.
	const Int width = 2 * radius + (centerInCell ? 1 : 0);
	const uint64_t rowUnits = (~uint64_t(0) >> (64 - 8 * width)) & (0x0101010101010101ull * RouteTerrain::UNITS);
	const Int newColumn = walk.signX > 0 ? width - 1 - radius : -radius, newRow = walk.signY > 0 ? width - 1 - radius : -radius;
	const uint8_t *look = m_look + groundId(at.x, at.y);
	const ptrdiff_t stepX = static_cast<ptrdiff_t>(walk.signX) * (ptrdiff_t(1) << m_shift), stepY = walk.signY;
	const ptrdiff_t column = (ptrdiff_t(1) << m_shift);
	uint8_t lastGood = RouteTerrain::OFF_MAP; // most lines go over one kind of terrain
	Int checks = obj ? 2 * width : 0;
	for (;; --walk.visits)
	{
		const uint8_t here = *look & ~(RouteTerrain::UNITS | RouteTerrain::KEPT | RouteTerrain::CONNECTS);
		if (here != lastGood)
		{
			if (!terrainLetsPass(static_cast<RouteId>(look - m_look), here))
				return isBlocked();
			lastGood = (here & RouteTerrain::TYPE) == PathfindCell::CELL_OBSTACLE ? uint8_t(RouteTerrain::OFF_MAP) : here;
		}
		if (checks > 0)
		{
			--checks;
			if (!unitsLetPass(LAYER_GROUND))
				return isBlocked();
		}
		if (walk.visits == 0)
			return true;
		if (walk.nextIsX())
		{
			at.x += walk.signX;
			look += stepX;
			uint64_t cells;
			memcpy(&cells, look + newColumn * column - radius, sizeof(cells));
			if ((cells & rowUnits) && obj)
				checks = 2 * width;
		}
		else
		{
			at.y += walk.signY;
			look += stepY;
			uint8_t any = 0;
			const uint8_t *cell = look + newRow - radius * column;
			for (Int i = 0; i < width; ++i, cell += column)
				any |= *cell;
			if ((any & RouteTerrain::UNITS) && obj)
				checks = 2 * width;
		}
	}
}
