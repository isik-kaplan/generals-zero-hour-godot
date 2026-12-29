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

// Coldwake: one byte for every ground cell of the route map, kept right by PathfindCell itself, so that a search
// does not have to load the cell. Derived from EA's AIPathfind.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

class PathfindCell;

enum RouteMode { ROUTES_NEW, ROUTES_OLD, ROUTES_COMPARED };
extern const RouteMode TheRouteMode;	///< ZHE_OLD=routes, ZHE_COMPARE=routes

class RouteTerrain
{
public:
	enum : uint8_t
	{
		TYPE = 0x07,      // PathfindCell::CellType
		OFF_MAP = 0x07,   // the border around the map
		FENCE = 0x08,     // isObstacleFence()
		PINCHED = 0x10,
		CONNECTS = 0x20,  // to another layer
		KEPT = 0x40,      // has a record of its own (obstacle, unit or goal), which outlives a search
		UNITS = 0x80      // getFlags() != NO_UNITS
	};

	void set(PathfindCell *cells, int columns, int rows);
	void clear() { m_cells = nullptr; m_count = 0; m_look.clear(); }

	// The byte of cell (x, y) is at ((x + 1) << shift()) + y + 1; there is a border of OFF_MAP cells on every side.
	int shift() const { return m_shift; }
	size_t size() const { return m_look.size(); }
	const uint8_t *look() const { return m_look.data(); }

	void mark(const PathfindCell *cell);
	static uint8_t describe(const PathfindCell &cell);

private:
	const PathfindCell *m_cells = nullptr;
	size_t m_count = 0, m_rows = 0;
	int m_shift = 0;
	std::vector<uint8_t> m_look;
};

extern RouteTerrain TheRouteTerrain;
