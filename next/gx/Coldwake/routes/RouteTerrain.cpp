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

#include "PreRTS.h"
#include "routes/RouteTerrain.h"
#include "GameLogic/AIPathfind.h"

RouteTerrain TheRouteTerrain;

void RouteTerrain::set(PathfindCell *cells, int columns, int rows)
{
	m_cells = cells;
	m_rows = rows;
	m_count = static_cast<size_t>(columns) * rows;
	m_shift = 1;
	while ((1 << m_shift) < rows + 2)
		++m_shift;
	m_look.assign(static_cast<size_t>(columns + 2) << m_shift, OFF_MAP);
	for (size_t i = 0; i < m_count; ++i)
		mark(cells + i);
}

uint8_t RouteTerrain::describe(const PathfindCell &cell)
{
	const uint8_t type = static_cast<uint8_t>(cell.getType());
	const bool units = cell.getFlags() != PathfindCell::NO_UNITS;
	return type | (cell.isObstacleFence() ? FENCE : 0) | (cell.getPinched() ? PINCHED : 0) | (cell.getConnectLayer() != LAYER_INVALID ? CONNECTS : 0)
		| (units || cell.isAircraftGoal() || type == PathfindCell::CELL_OBSTACLE ? KEPT : 0) | (units ? UNITS : 0);
}

void RouteTerrain::mark(const PathfindCell *cell)
{
	const uintptr_t offset = reinterpret_cast<uintptr_t>(cell) - reinterpret_cast<uintptr_t>(m_cells);
	if (!m_cells || offset >= m_count * sizeof(PathfindCell))
		return; // a cell of a bridge or a wall
	const size_t index = offset / sizeof(PathfindCell);
	m_look[((index / m_rows + 1) << m_shift) + index % m_rows + 1] = describe(*cell);
}
