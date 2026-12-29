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
#include "routes/RouteZones.h"
#include "routes/RouteTerrain.h"
#include "GameLogic/AIPathfind.h"

void RouteZones::setSize(Int blocksX, Int blocksY)
{
	m_blocksX = blocksX;
	m_blocksY = blocksY;
	m_hasBridge.assign(static_cast<size_t>(blocksX) * blocksY, false);
}

void RouteZones::clear()
{
	setSize(0, 0);
	m_count = 0;
	for (Int kind = 0; kind < KINDS; ++kind)
	{
		m_map[kind].clear();
		m_block[kind].clear();
	}
}

// How two neighbouring cells with these bytes of RouteTerrain are connected, one bit for each kind.
uint8_t RouteZones::kindsInBlock(uint8_t a, uint8_t b)
{
	const uint8_t typeA = a & RouteTerrain::TYPE, typeB = b & RouteTerrain::TYPE;
	if (typeA == RouteTerrain::OFF_MAP || typeB == RouteTerrain::OFF_MAP || (typeA != PathfindCell::CELL_CLEAR && typeB != PathfindCell::CELL_CLEAR))
		return 0;
	const uint8_t type = typeA | typeB; // of the one that is not clear
	uint8_t kinds = 0;
	if (type & PathfindCell::CELL_WATER)
		kinds |= 1 << WATER;	// and rubble, and the edge of a bridge
	if (type == PathfindCell::CELL_RUBBLE)
		kinds |= 1 << RUBBLE;
	if (type == PathfindCell::CELL_CLIFF)
		kinds |= 1 << CLIFF;
	if (type == PathfindCell::CELL_OBSTACLE && ((typeA == type ? a : b) & RouteTerrain::FENCE))
		kinds |= 1 << CRUSHER;
	return kinds;
}

uint8_t RouteZones::kindsOnMap(uint8_t a, uint8_t b)
{
	const uint8_t typeA = a & RouteTerrain::TYPE, typeB = b & RouteTerrain::TYPE;
	if (typeA == RouteTerrain::OFF_MAP || typeB == RouteTerrain::OFF_MAP)
		return 0;
	if (typeA == typeB)
		return 1 << SAME;
	const uint8_t kinds = kindsInBlock(a, b);
	if ((typeA | typeB) == PathfindCell::CELL_OBSTACLE)
		return kinds | 1 << TERRAIN;
	return kinds & 1 << WATER ? 1 << WATER : kinds; // only the first reason counts here
}

void RouteZones::join(Table &table, uint16_t a, uint16_t b)
{
	while (table[a] != a) a = table[a] = table[table[a]];
	while (table[b] != b) b = table[b] = table[table[b]];
	if (a < b)
		table[b] = a;
	else
		table[a] = b;
}

void RouteZones::calculate(PathfindCell **map, PathfindLayer layers[], const IRegion2D &extent)
{
	const uint8_t *const look = TheRouteTerrain.look();
	const Int shift = TheRouteTerrain.shift();
	const Int columns = extent.hi.x + 1, rows = extent.hi.y + 1;
	const auto lookAt = [&](Int x) { return look + (static_cast<size_t>(x + 1) << shift) + 1; };
	m_zoneAt.assign(static_cast<size_t>(columns) * rows, 0);
	const auto zoneAt = [&](Int x) { return m_zoneAt.data() + static_cast<size_t>(x) * rows; };

	// Number the areas of one type within every block, in the order in which their first cells come, row by row.
	m_count = 1;
	for (Int block = 0; block < m_blocksX * m_blocksY; ++block)
	{
		const Int lowX = block / m_blocksY * BLOCK, lowY = block % m_blocksY * BLOCK;
		const Int width = std::min<Int>(BLOCK, columns - lowX), height = std::min<Int>(BLOCK, rows - lowY);
		uint8_t all = 0, connects = 0;
		const uint8_t first = lookAt(lowX)[lowY];
		for (Int x = lowX; x < lowX + width; ++x)
			for (Int y = lowY; y < lowY + height; ++y)
			{
				all |= lookAt(x)[y] ^ first;
				connects |= lookAt(x)[y];
			}
		Bool bridge = false;
		if (connects & RouteTerrain::CONNECTS)
			for (Int x = lowX; x < lowX + width; ++x)
				for (Int y = lowY; y < lowY + height; ++y)
					bridge = bridge || map[x][y].getConnectLayer() > LAYER_GROUND;
		m_hasBridge[block] = bridge;

		if (!(all & RouteTerrain::TYPE))
		{
			for (Int x = lowX; x < lowX + width; ++x)
				std::fill_n(zoneAt(x) + lowY, height, static_cast<uint16_t>(m_count));
			++m_count;
			continue;
		}
		for (Int y = lowY; y < lowY + height; ++y)
			for (Int x = lowX; x < lowX + width; ++x)
			{
				if (zoneAt(x)[y])
					continue;
				const uint8_t type = lookAt(x)[y] & RouteTerrain::TYPE;
				const uint16_t zone = static_cast<uint16_t>(m_count++);
				ICoord2D open[BLOCK * BLOCK];
				Int numOpen = 0;
				const auto take = [&](Int i, Int j)
				{
					if (i < lowX || i >= lowX + width || j < lowY || j >= lowY + height || zoneAt(i)[j] || (lookAt(i)[j] & RouteTerrain::TYPE) != type)
						return;
					zoneAt(i)[j] = zone;
					open[numOpen].x = i;
					open[numOpen++].y = j;
				};
				take(x, y);
				while (numOpen)
				{
					const ICoord2D at = open[--numOpen];
					take(at.x - 1, at.y);
					take(at.x + 1, at.y);
					take(at.x, at.y - 1);
					take(at.x, at.y + 1);
				}
			}
	}
	for (Int x = 0; x < columns; ++x)
		for (Int y = 0; y < rows; ++y)
			map[x][y].setZone(zoneAt(x)[y]);

	// Every bridge and wall is one zone.
	for (Int i = 0; i <= LAYER_LAST; ++i)
	{
		PathfindLayer &layer = layers[i];
		layer.setZone(m_count++);
		layer.applyZone();
		if (layer.isUnused() || layer.isDestroyed())
			continue;
		ICoord2D ends[2];
		layer.getStartCellIndex(&ends[0]);
		layer.getEndCellIndex(&ends[1]);
		for (const ICoord2D &end : ends)
		{
			const Int x = end.x / BLOCK, y = end.y / BLOCK; // bridges can end outside of the map
			if (x >= 0 && x < m_blocksX && y >= 0 && y < m_blocksY)
				m_hasBridge[x * m_blocksY + y] = true;
		}
	}

	// What is connected for whom.
	for (Int kind = 0; kind < KINDS; ++kind)
	{
		m_map[kind].resize(m_count + 1);
		for (Int zone = 0; zone <= m_count; ++zone)
			m_map[kind][zone] = static_cast<uint16_t>(zone);
		m_block[kind] = m_map[kind];
	}
	uint8_t onMap[16][16], inBlock[16][16];
	for (Int a = 0; a < 16; ++a)
		for (Int b = 0; b < 16; ++b)
		{
			onMap[a][b] = kindsOnMap(static_cast<uint8_t>(a), static_cast<uint8_t>(b));
			inBlock[a][b] = kindsInBlock(static_cast<uint8_t>(a), static_cast<uint8_t>(b));
		}
	const auto connect = [](Table *tables, uint8_t kinds, uint16_t a, uint16_t b)
	{
		for (Int kind = 0; kinds; ++kind, kinds >>= 1)
			if (kinds & 1)
				join(tables[kind], a, b);
	};
	for (Int x = 0; x < columns; ++x)
	{
		const uint8_t *here = lookAt(x), *left = lookAt(x - 1);
		const uint16_t *zones = zoneAt(x), *zonesLeft = x ? zoneAt(x - 1) : nullptr;
		const Bool sameBlockLeft = x % BLOCK != 0;
		for (Int y = 0; y < rows; ++y)
		{
			const uint8_t type = here[y] & 15;
			if ((here[y] & RouteTerrain::CONNECTS) && (type & RouteTerrain::TYPE) == PathfindCell::CELL_CLEAR && map[x][y].getConnectLayer() > LAYER_GROUND)
				join(m_map[SAME], zones[y], static_cast<uint16_t>(layers[map[x][y].getConnectLayer()].getZone()));
			if (x && zones[y] != zonesLeft[y])
			{
				connect(m_map, onMap[type][left[y] & 15], zones[y], zonesLeft[y]);
				if (sameBlockLeft)
					connect(m_block, inBlock[type][left[y] & 15], zones[y], zonesLeft[y]);
			}
			if (y && zones[y] != zones[y - 1])
			{
				connect(m_map, onMap[type][here[y - 1] & 15], zones[y], zones[y - 1]);
				if (y % BLOCK != 0)
					connect(m_block, inBlock[type][here[y - 1] & 15], zones[y], zones[y - 1]);
			}
		}
	}
	for (Int kind = 0; kind < KINDS; ++kind)
		for (Int zone = 0; zone < m_count; ++zone) // a zone never points to a higher one
		{
			m_map[kind][zone] = m_map[kind][m_map[kind][zone]];
			m_block[kind][zone] = m_block[kind][m_block[kind][zone]];
		}
	for (Int kind = TERRAIN; kind < KINDS; ++kind)
		addWaysOverMap(m_map[kind]);
}

// ZoneBlock::flattenZones: joins a table with the zones that are connected anyway. The result is not always the lowest zone, and
// in rare cases two connected zones stay apart; routes depend on it, so the order of the steps is that of the original.
void RouteZones::addWaysOverMap(Table &table)
{
	const Table &same = m_map[SAME];
	for (Int i = 0; i < m_count; ++i)
		table[i] = same[table[same[table[i]]]];

	// All zones with one value, as a chain, so that a join does not have to look at the others.
	Table first(m_count, 0), last(m_count, 0), next(m_count, 0);
	const auto add = [&](uint16_t value, uint16_t from, uint16_t to)
	{
		if (first[value]) next[last[value]] = from; else first[value] = from;
		last[value] = to;
	};
	for (Int i = 1; i < m_count; ++i) // zone 0 stays alone
		add(table[i], static_cast<uint16_t>(i), static_cast<uint16_t>(i));
	for (Int i = 1; i < m_count; ++i)
	{
		if (table[i] == same[i])
			continue;
		const uint16_t values[2] = { table[table[i]], table[same[i]] };
		const uint16_t joined = table[std::min(values[0], values[1])];
		for (const uint16_t value : values)
		{
			if (value == joined || !first[value])
				continue;
			for (uint16_t zone = first[value]; zone; zone = next[zone])
				table[zone] = joined;
			add(joined, first[value], last[value]);
			first[value] = 0;
		}
	}
}

void RouteZones::fillGaps(PathfindCell **map, const IRegion2D &bounds, const IRegion2D &extent)
{
	const Int lowX = std::max<Int>(bounds.lo.x, 0), lowY = std::max<Int>(bounds.lo.y, 0);
	const Int highX = std::min(bounds.hi.x, extent.hi.x), highY = std::min(bounds.hi.y, extent.hi.y);
	if (lowX > highX || lowY > highY)
		return;
	for (Int blockX = lowX / BLOCK; blockX * BLOCK <= highX; ++blockX)
		for (Int blockY = lowY / BLOCK; blockY * BLOCK <= highY; ++blockY)
		{
			const Int firstX = std::max(lowX, blockX * BLOCK), lastX = std::min(highX, blockX * BLOCK + BLOCK - 1);
			const Int firstY = std::max(lowY, blockY * BLOCK), lastY = std::min(highY, blockY * BLOCK + BLOCK - 1);
			m_hasBridge[blockX * m_blocksY + blockY] = false; // like the original, until the next calculation
			const auto fill = [&](Int x, Int y, Int side, Int row)
			{
				PathfindCell &cell = map[x][y];
				const auto takeFrom = [&](Int fromX, Int fromY)
				{
					if (cell.getZone() == 0 && map[fromX][fromY].getType() == cell.getType())
						cell.setZone(map[fromX][fromY].getZone());
				};
				const Bool hasRow = y + row >= firstY && y + row <= lastY;
				if (x + side >= firstX && x + side <= lastX)
					takeFrom(x + side, y);
				if (hasRow)
					takeFrom(x, y + row);
				if (hasRow && x < lastX && map[x + 1][y].getType() == cell.getType())
					takeFrom(x + 1, y + row);
			};
			for (Int y = firstY; y <= lastY; ++y)
				for (Int x = firstX; x <= lastX; ++x)
					fill(x, y, -1, -1);
			for (Int y = lastY; y >= firstY; --y)
				for (Int x = lastX; x >= firstX; --x)
					fill(x, y, 1, 1);
		}
}

// The table of connections for what a unit can move on; SAME when it can do no more than stay on its kind of terrain.
Int RouteZones::kindFor(LocomotorSurfaceTypeMask surfaces)
{
	if (!(surfaces & LOCOMOTORSURFACE_GROUND))
		return SAME;
	return surfaces & LOCOMOTORSURFACE_CLIFF ? CLIFF : surfaces & LOCOMOTORSURFACE_WATER ? WATER : surfaces & LOCOMOTORSURFACE_RUBBLE ? RUBBLE : SAME;
}

static Bool goesEverywhere(LocomotorSurfaceTypeMask surfaces)
{
	const LocomotorSurfaceTypeMask all = LOCOMOTORSURFACE_GROUND | LOCOMOTORSURFACE_WATER | LOCOMOTORSURFACE_CLIFF;
	return (surfaces & LOCOMOTORSURFACE_AIR) || (surfaces & all) == all;
}

uint16_t RouteZones::effective(LocomotorSurfaceTypeMask surfaces, Bool crusher, uint16_t zone) const
{
	if (zone > m_count)
		return 0;
	if (goesEverywhere(surfaces))
		return 1;
	return m_map[kindFor(surfaces)][crusher ? m_map[CRUSHER][zone] : zone];
}

uint16_t RouteZones::inBlock(LocomotorSurfaceTypeMask surfaces, Bool crusher, uint16_t zone) const
{
	if (zone == 0 || zone > m_count)
		return 0;
	if (goesEverywhere(surfaces))
		return 1;
	zone = crusher ? m_block[CRUSHER][zone] : zone;
	const Int kind = kindFor(surfaces);
	return kind == SAME ? zone : m_block[kind][zone];
}
