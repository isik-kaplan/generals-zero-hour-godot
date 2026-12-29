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

#pragma once

#include "PathfindCellInfo.h"
#include "routes/RouteTerrain.h"
#include <cstdint>
#include <vector>

class Object;
class PathfindCellList;
class PathfindOpenList;

typedef UnsignedShort zoneStorageType;

#if !RETAIL_COMPATIBLE_PATHFINDING
#undef RETAIL_COMPATIBLE_PATHFINDING_ALLOCATION
#endif

/**
 * This represents one cell in the pathfinding grid.
 * These cells categorize the world into idealized cellular states,
 * and are also used for efficient A* pathfinding.
 * @todo Optimize memory usage of pathfind grid.
 */
class PathfindCell
{
public:

	enum CellType
	{
		CELL_CLEAR		= 0x00,									///< clear, unobstructed ground
		CELL_WATER		= 0x01,									///< water area
		CELL_CLIFF		= 0x02,									///< steep altitude change
		CELL_RUBBLE		= 0x03,									///< Cell is occupied by rubble.
		CELL_OBSTACLE	= 0x04,									///< Occupied by a structure
		CELL_BRIDGE_IMPASSABLE = 0x05,				///< Piece of a bridge that is impassable.
		CELL_IMPASSABLE = 0x06								///< Just plain impassable except for aircraft.
	};

	enum CellFlags
	{
		NO_UNITS		= 0x00,						///< No units in this cell.
		UNIT_GOAL		= 0x01,						///< A unit is heading to this cell.
		UNIT_PRESENT_MOVING	= 0x02,		///< A unit is moving through this cell.
		UNIT_PRESENT_FIXED	= 0x03,		///< A unit is stationary in this cell.
		UNIT_GOAL_OTHER_MOVING	= 0x05		///< A unit is moving through this cell, and another unit has this as it's goal.
	};

	/// reset the cell
	void reset();

	PathfindCell();
	~PathfindCell();

	Bool setTypeAsObstacle( Object *obstacle, Bool isFence, const ICoord2D &pos );				///< flag this cell as an obstacle, from the given one
	Bool removeObstacle( Object *obstacle );				///< unflag this cell as an obstacle, from the given one
	void setType( CellType type );	///< set the cell type
	CellType getType() const { return (CellType)m_type; }				///< get the cell type
	CellFlags getFlags() const { return (CellFlags)m_flags; }				///< get the cell type
	Bool isAircraftGoal() const {return m_aircraftGoal != 0;}

	Bool isObstaclePresent( ObjectID objID ) const;					///< return true if the given object ID is registered as an obstacle in this cell
#if RETAIL_COMPATIBLE_PATHFINDING_ALLOCATION
	// TheSuperHackers @info isObstructionInvalid() and clearObstruction() only used during retail compatible pathfinding failover cleanup
	Bool isObstructionInvalid() const { return m_obstacleID != INVALID_ID && m_info == nullptr && (m_type == CELL_OBSTACLE || m_type == CELL_IMPASSABLE); }
	void clearObstruction() { m_type = CELL_CLEAR; m_obstacleID = INVALID_ID; m_obstacleIsFence = false; m_obstacleIsTransparent = false; TheRouteTerrain.mark(this); }
#endif

	Bool isObstacleTransparent() const;
	Bool isObstacleFence() const;

	/// Return estimated cost from given cell to reach goal cell
	UnsignedInt costToGoal( PathfindCell *goal );

	UnsignedInt costToHierGoal( PathfindCell *goal );

	UnsignedInt costSoFar( PathfindCell *parent );

#if RETAIL_COMPATIBLE_PATHFINDING
	// Forward insertion sort that is 100% retail compatible
	void forwardInsertionSortRetailCompatible(PathfindCellList& list);
#endif

	// Forward insertion sort, in ascending cost order
	void forwardInsertionSort(PathfindCellList& list);

	// Reverse insertion sort, in ascending cost order
	void reverseInsertionSort(PathfindCellList& list);

	/// put self on "open" list in ascending cost order
	void putOnSortedOpenList( PathfindOpenList &list );

	/// remove self from "open" list
	void removeFromOpenList( PathfindOpenList &list );

	/// put self on "closed" list, return new list
	void putOnClosedList( PathfindCellList &list );

	/// remove self from "closed" list
	void removeFromClosedList( PathfindCellList &list );

	/// remove all cells from closed list.
	static Int releaseClosedList( PathfindCellList &list );

	/// remove all cells from open list.
	static Int releaseOpenList( PathfindOpenList &list );

	PathfindCell *getNextOpen() {return m_info->m_nextOpen?m_info->m_nextOpen->m_cell: nullptr;}
	PathfindCell *getPrevOpen() {return m_info->m_prevOpen?m_info->m_prevOpen->m_cell: nullptr;}

	UnsignedShort getXIndex() const {return m_info->m_pos.x;}
	UnsignedShort getYIndex() const {return m_info->m_pos.y;}

	Bool isBlockedByAlly() const;
	void setBlockedByAlly(Bool blocked);

	Bool getOpen() const {return m_info->m_open;}
	Bool getClosed() const {return m_info->m_closed;}
	UnsignedInt getCostSoFar() const {return m_info->m_costSoFar;}
	UnsignedInt getTotalCost() const {return m_info->m_totalCost;}

	UnsignedInt getTotalCostDifference(PathfindCell& other) const;

	void setCostSoFar(UnsignedInt cost) { if( m_info ) m_info->m_costSoFar = cost;}
	void setTotalCost(UnsignedInt cost) { if( m_info ) m_info->m_totalCost = cost;}

	void setParentCell(PathfindCell* parent);
	void clearParentCell();
	void setParentCellHierarchical(PathfindCell* parent);
	PathfindCell* getParentCell() const {return m_info ? m_info->m_pathParent ? m_info->m_pathParent->m_cell : nullptr : nullptr;}

	Bool startPathfind( PathfindCell *goalCell );
	Bool getPinched() const {return m_pinched;}
	void setPinched(Bool pinch) { m_pinched = pinch; TheRouteTerrain.mark(this); }

	Bool allocateInfo(const ICoord2D &pos);
	void releaseInfo();
	Bool hasInfo() const {return m_info!=nullptr;}
	zoneStorageType getZone() const {return m_zone;}
	void setZone(zoneStorageType zone) {m_zone = zone;}
	void setGoalUnit(ObjectID unit, const ICoord2D &pos );
	void setGoalAircraft(ObjectID unit, const ICoord2D &pos );
	void setPosUnit(ObjectID unit, const ICoord2D &pos );
	Bool isKept() const;	///< something is in the cell that has to be remembered
	ObjectID getGoalUnit() const {if (TheRouteMode == ROUTES_NEW) return m_goalUnit; ObjectID id = m_info?m_info->m_goalUnitID:INVALID_ID; return id;}
	ObjectID getGoalAircraft() const {if (TheRouteMode == ROUTES_NEW) return m_goalAircraft; ObjectID id = m_info?m_info->m_goalAircraftID:INVALID_ID; return id;}
	ObjectID getPosUnit() const {if (TheRouteMode == ROUTES_NEW) return m_posUnit; ObjectID id = m_info?m_info->m_posUnitID:INVALID_ID; return id;}

	ObjectID getObstacleID() const;

	void setLayer( PathfindLayerEnum layer ) { m_layer = layer; }	///< set the cell layer
	PathfindLayerEnum getLayer() const { return (PathfindLayerEnum)m_layer; }				///< get the cell layer

	void setConnectLayer( PathfindLayerEnum layer ) { m_connectsToLayer = layer; TheRouteTerrain.mark(this); }	///< set the cell layer	connect id
	PathfindLayerEnum getConnectLayer() const { return (PathfindLayerEnum)m_connectsToLayer; }				///< get the cell layer connect id

	static Bool typesMatch(const PathfindCell& targetCell, const PathfindCell& sourceCell);
	static Bool waterGround(const PathfindCell& targetCell, const PathfindCell& sourceCell);
	static Bool groundRubble(const PathfindCell& targetCell, const PathfindCell& sourceCell);
	static Bool terrain(const PathfindCell& targetCell, const PathfindCell& sourceCell);
	static Bool crusherGround(const PathfindCell& targetCell, const PathfindCell& sourceCell);
	static Bool groundCliff(const PathfindCell& targetCell, const PathfindCell& sourceCell);

private:
	// TheSuperHackers @fix Mauller 20/11/2026 Prefer greater cost-so-far when total path costs are tied.
	// Equal total and cost-so-far values retain insertion order.
	static Bool hasHigherPriority(const PathfindCellInfo* a, const PathfindCellInfo* b)
	{
		if (a->m_totalCost == b->m_totalCost)
		{
			return a->m_costSoFar > b->m_costSoFar;
		}

		return a->m_totalCost < b->m_totalCost;
	}

	friend class PathfindOpenList;
	friend class RouteSearch;

	void setFlags( CellFlags flags );	///< the only place that changes m_flags, so that UnitBits stays right

	// Coldwake/routes/RouteCells.cpp
	void forget();
	void changeUnits(ObjectID goal, ObjectID pos);
	void newSetPosUnit(ObjectID unit);
	void newSetGoalAircraft(ObjectID unit);
	Bool newSetTypeAsObstacle(Object *obstacle, Bool isFence);
	Bool newRemoveObstacle(const Object *obstacle);
	template <typename New, typename Old> Bool change(const char *what, New &&byNew, Old &&byOld);
	// EA's code, for comparison until the new one has passed on every system. It keeps its values in m_info.
	void oldSetGoalUnit(ObjectID unit, const ICoord2D &pos);
	void oldSetGoalAircraft(ObjectID unit, const ICoord2D &pos);
	void oldSetPosUnit(ObjectID unit, const ICoord2D &pos);
	Bool oldSetTypeAsObstacle(Object *obstacle, Bool isFence, const ICoord2D &pos);
	Bool oldRemoveObstacle(Object *obstacle);
	void oldSetType(CellType type);

	PathfindCellInfo *m_info;
	ObjectID m_goalUnit, m_posUnit, m_goalAircraft;	///< the unit that is on its way to this cell, the one in it, and the aircraft that will land here
	UnsignedShort m_keptCost = 0;					///< the cost that the last search left here; the original's rough search reads it later
	ObjectID m_obstacleID;	                  ///< the object ID who overlaps this cell
	UnsignedInt m_blockedByAlly : 1;          ///< True if this cell is blocked by an allied unit.
	UnsignedInt m_obstacleIsFence : 1;        ///< True if occupied by a fence.
	UnsignedInt m_obstacleIsTransparent : 1;  ///< True if obstacle is transparent (undefined if obstacleid is invalid)

	zoneStorageType m_zone : 14;              ///< Zone. Each zone is a set of adjacent terrain type.  If from & to in the same zone, you can successfully pathfind.  If not,
	                                          /// you still may be able to if you can cross multiple terrain types.
	UnsignedShort m_aircraftGoal : 1;         ///< This is an aircraft goal cell.
	UnsignedShort m_pinched : 1;              ///< This cell is surrounded by obstacle cells.
	UnsignedByte m_type : 4;                  ///< what type of cell terrain this is.
	UnsignedByte m_flags : 4;                 ///< what type of units are in or moving through this cell.
	UnsignedByte m_connectsToLayer : 4;       ///< This cell can pathfind onto this layer, if > LAYER_TOP.
	UnsignedByte m_layer : 4;                 ///< Layer of this cell.
};

typedef PathfindCell *PathfindCellP;

// Two bits for every ground cell: does any unit stand in it, pass it or head for it (getFlags() != NO_UNITS), and does one stand
// still in it (UNIT_PRESENT_FIXED)? Most cells are empty, and the check whether a unit fits somewhere looks at up to 25 cells,
// so it asks here first.
class PathfindUnitBits
{
public:
	void set( PathfindCell *cells, size_t columns, size_t stride )	///< all cells must be free of units
	{
		m_cells = cells;
		m_count = columns * stride;
		m_stride = stride;
		m_words = stride / 64 + 2;	// one spare word, so that a read may cross into the next one
		m_bits.assign(columns * m_words, 0);
		m_standing.assign(columns * m_words, 0);
	}
	void clear() { m_cells = nullptr; m_count = 0; m_bits.clear(); m_standing.clear(); }

	/// bit n is the cell (x, y + n); count is below 64 and all cells are on the map
	uint64_t get( Int x, Int y, Int count ) const { return read(m_bits, x, y, count); }
	uint64_t getStanding( Int x, Int y, Int count ) const { return read(m_standing, x, y, count); }

	void mark( const PathfindCell *cell, PathfindCell::CellFlags flags )
	{
		const uintptr_t offset = reinterpret_cast<uintptr_t>(cell) - reinterpret_cast<uintptr_t>(m_cells);
		if (!m_cells || offset >= m_count * sizeof(PathfindCell))
			return;	// a cell of a bridge or a wall
		const size_t index = offset / sizeof(PathfindCell);
		const size_t word = index / m_stride * m_words + ((index % m_stride) >> 6);
		const uint64_t bit = uint64_t(1) << (index % m_stride & 63u);
		if (flags != PathfindCell::NO_UNITS) m_bits[word] |= bit; else m_bits[word] &= ~bit;
		if (flags == PathfindCell::UNIT_PRESENT_FIXED) m_standing[word] |= bit; else m_standing[word] &= ~bit;
	}

private:
	uint64_t read( const std::vector<uint64_t> &from, Int x, Int y, Int count ) const
	{
		const uint64_t *word = &from[static_cast<size_t>(x) * m_words + (static_cast<size_t>(y) >> 6)];
		const unsigned shift = static_cast<unsigned>(y) & 63u;
		uint64_t bits = word[0] >> shift;
		if (shift)
			bits |= word[1] << (64u - shift);
		return bits & ((uint64_t(1) << count) - 1);
	}

	PathfindCell *m_cells = nullptr;
	size_t m_count = 0, m_stride = 0, m_words = 0;
	std::vector<uint64_t> m_bits, m_standing;
};

extern PathfindUnitBits ThePathfindUnitBits;
