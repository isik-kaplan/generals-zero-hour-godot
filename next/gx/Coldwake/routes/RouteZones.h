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

// Coldwake: zones, the areas of one kind of terrain that a unit can cross without leaving it. Two places with the same effective
// zone are connected for a unit, so most impossible orders are refused without a search. Derived from EA's PathfindZoneManager
// and ZoneBlock, with the same numbers for the same map.
#pragma once

#include "Lib/BaseType.h"
#include "GameLogic/LocomotorSet.h"

#include <cstdint>
#include <vector>

class PathfindCell;
class PathfindLayer;

class RouteZones
{
public:
	enum { BLOCK = 10 };	///< the ground is divided into blocks of 10 x 10 cells; a zone never goes beyond its block

	void setSize(Int blocksX, Int blocksY);
	void clear();

	void calculate(PathfindCell **map, PathfindLayer layers[], const IRegion2D &extent);
	/// Gives cells without a zone, below a new or removed building, the zone of a neighbour of the same kind.
	void fillGaps(PathfindCell **map, const IRegion2D &bounds, const IRegion2D &extent);

	Int count() const { return m_count; }
	uint16_t effective(LocomotorSurfaceTypeMask surfaces, Bool crusher, uint16_t zone) const;	///< on the whole map
	uint16_t inBlock(LocomotorSurfaceTypeMask surfaces, Bool crusher, uint16_t zone) const;	///< looking only at the block of the zone
	uint16_t terrain(uint16_t zone) const { return m_map[SAME][m_map[TERRAIN][zone]]; }	///< as if there were no buildings

	Bool hasBridge(Int block) const { return m_hasBridge[block]; }
	void setBridge(Int block, Bool bridge) { m_hasBridge[block] = bridge; }

private:
	enum Kind { SAME, TERRAIN, CRUSHER, WATER, RUBBLE, CLIFF, KINDS };	///< why two neighbouring zones count as one
	typedef std::vector<uint16_t> Table;	///< zone -> the lowest zone it is connected to

	static uint8_t kindsOnMap(uint8_t a, uint8_t b);
	static uint8_t kindsInBlock(uint8_t a, uint8_t b);
	static Int kindFor(LocomotorSurfaceTypeMask surfaces);
	static void join(Table &table, uint16_t a, uint16_t b);
	void addWaysOverMap(Table &table);

	Int m_count = 0;	///< one more than the highest zone; zone 0 is "none"
	Int m_blocksX = 0, m_blocksY = 0;
	Table m_map[KINDS], m_block[KINDS];
	std::vector<uint8_t> m_hasBridge;
	Table m_zoneAt;	///< of all ground cells, while calculating
};
