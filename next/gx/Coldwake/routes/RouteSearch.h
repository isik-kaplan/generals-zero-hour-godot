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

// Coldwake: the route searches of the Pathfinder. They give exactly the routes of EA's code (AIPathfind.cpp), which this is
// derived from, down to the order in which equal cells are tried, but keep all they need in flat arrays (RouteMemory.h).
#pragma once

#include "GameLogic/AIPathfind.h"
#include "routes/RouteMemory.h"
#include "routes/RouteSteps.h"
#include "routes/RouteTerrain.h"

#include <cstdio>

struct PlaceChange
{
	enum Kind { GOAL, AIRCRAFT_GOAL, POSITION };
	const PathfindCell *cell;
	Kind kind;
	ObjectID id;	///< INVALID_ID: the unit leaves the cell
	bool operator==(const PlaceChange &o) const { return cell == o.cell && kind == o.kind && id == o.id; }
};
extern std::vector<PlaceChange> *TheRoutePlaceChanges;	///< what the old code changes, while comparing

/// The cells below a building, in the order in which they are visited, and the rectangle around them.
struct RouteFootprint
{
	std::vector<ICoord2D> cells;
	IRegion2D bounds;
	void start(const Coord3D &pos);
	void add(Int x, Int y);
};
extern RouteFootprint *TheRouteFootprint;	///< what the old code covers, while comparing

/// What becomes of the cells of a rectangle: type and RouteTerrain::PINCHED, column by column.
struct RouteEdges
{
	IRegion2D at;
	std::vector<uint8_t> look;
};

/// Finds one ally after the other that has to make room for a unit. Each is looked for only after the one before got its order.
class RouteAllies
{
public:
	virtual ~RouteAllies() = default;
	virtual Object *next() = 0;	///< nullptr: that was all
	void check(const Object *old);	///< stops when next() is not what the old code found
protected:
	RouteAllies(Pathfinder &map, Object *obj);
	Object *idleAllyOn(const PathfindCell *cell) const;
	Pathfinder &m_map;
	Object *m_obj;
	ObjectID m_ignored;
};

class RouteAlliesOnPath : public RouteAllies
{
public:
	RouteAlliesOnPath(Pathfinder &map, Object *obj, Path *path, Int radius, Bool centerInCell);
	virtual Object *next() override;
private:
	void enterNode();
	Path *m_path;
	PathNode *m_node;
	Int m_radius, m_width, m_next = 0;
	ICoord2D m_center;
};

class RouteAlliesOnLine : public RouteAllies
{
public:
	RouteAlliesOnLine(Pathfinder &map, Object *obj, const Coord3D &to, PathfindLayerEnum layer);
	virtual Object *next() override;
private:
	ICoord2D m_at;
	LineWalk m_walk;
	PathfindLayerEnum m_layer;
};

class RouteSearch
{
public:
	explicit RouteSearch(Pathfinder &map) : m_map(map) {}

	void setMap();	///< after the cells of the ground and of the bridges have been allocated
	void clear();

	// The same calls as in Pathfinder.
	Path *findPath(Object *obj, const LocomotorSet &locomotorSet, const Coord3D *from, const Coord3D *rawTo);
	Path *findClosestPath(Object *obj, const LocomotorSet &locomotorSet, const Coord3D *from, Coord3D *rawTo, Bool blocked, Real pathCostMultiplier);
	Path *findAttackPath(const Object *obj, const LocomotorSet &locomotorSet, const Coord3D *from, const Object *victim, const Coord3D *victimPos, const Weapon *weapon);
	Path *findSafePath(const Object *obj, const LocomotorSet &locomotorSet, const Coord3D *repulsorPos1, const Coord3D *repulsorPos2, Real repulsorRadius);
	Path *patchPath(const Object *obj, const LocomotorSet &locomotorSet, Path *originalPath, Bool blocked);
	Path *getMoveAwayFromPath(Object *obj, Object *otherObj, Path *pathToAvoid, Path *pathToAvoid2);
	Path *findGroundPath(const Coord3D *from, const Coord3D *rawTo, Int pathDiameter, Bool crusher);

	Bool isLinePassable(const Object *obj, LocomotorSurfaceTypeMask surfaces, PathfindLayerEnum layer, const Coord3D &from, const Coord3D &to, Bool blocked, Bool allowPinched);

	// Buildings and terrain.
	void footprintOfFence(const Object *fence, RouteFootprint &footprint) const;
	void footprintOfBuilding(const Object *building, RouteFootprint &footprint) const;
	Bool applyFootprint(Object *obj, Bool insert, Bool isFence, const RouteFootprint &footprint);
	RouteEdges planEdges(const IRegion2D &footprint, Bool insert) const;
	RouteEdges planGround() const;
	void applyEdges(const RouteEdges &edges);
	void checkEdges(const RouteEdges &edges);

	// What is in the way.
	Bool isAttackBlocked(const Object *attacker, const Coord3D &from, const Object *victim, const Coord3D &to);
	Int widthAt(Bool crusher, Int x, Int y, PathfindLayerEnum layer, Int diameter) const;
	Bool brokenBridgeBetween(const LocomotorSet &locomotorSet, const Coord3D *from, const Coord3D *to, ObjectID &bridge);
	Path *aircraftPath(const Object *obj, const Coord3D *to);

	/// Calls visit(place, cell, cell before it) for the cells on a line, until it returns false or the line leaves the map.
	template <typename Visit> Bool walkLine(const Coord3D &from, const Coord3D &to, PathfindLayerEnum layer, Visit &&visit) const
	{
		ICoord2D at, end;
		m_map.worldToCell(&from, &at);
		m_map.worldToCell(&to, &end);
		const PathfindCell *previous = nullptr;
		for (LineWalk walk(at, end);; --walk.visits)
		{
			const PathfindCell *cell = m_map.getCell(layer, at.x, at.y);
			if (!cell)
				return true;
			if (!visit(at, cell, previous))
				return false;
			if (walk.visits == 0)
				return true;
			previous = cell;
			if (walk.nextIsX())
				at.x += walk.signX;
			else
				at.y += walk.signY;
		}
	}

	// A place near the one a unit was sent to.
	Bool adjustDestination(Object *obj, const LocomotorSet &locomotorSet, Coord3D *dest, const Coord3D *groupDest);
	Bool adjustToLandingDestination(Object *obj, Coord3D *dest);
	Bool adjustTargetDestination(const Object *obj, const Object *target, const Coord3D *targetPos, const Weapon *weapon, Coord3D *dest);
	Bool adjustToPossibleDestination(Object *obj, const LocomotorSet &locomotorSet, Coord3D *dest);
	void snapClosestGoalPosition(Object *obj, Coord3D *pos);
	void compareBridges(const LocomotorSet &locomotorSet, const Coord3D &from, const Coord3D &to);
	Bool isConnected(const LocomotorSet &locomotorSet, const Coord3D *from, const Coord3D *to, Bool terrainOnly);
	template <typename New, typename Old> Bool adjust(const char *what, Coord3D *pos, New &&byNew, Old &&byOld);

	// Where units are and where they go.
	void updateGoal(Object *obj, const Coord3D *newGoal, PathfindLayerEnum layer);
	void updateAircraftGoal(Object *obj, const Coord3D *newGoal);
	void removeGoal(Object *obj);
	void updatePos(Object *obj, const Coord3D *newPos);
	void removePos(Object *obj);
	template <typename New, typename Old> void place(const char *what, Object *obj, New &&byNew, Old &&byOld);

	/// Asks the new code, the old code or both. changed: a position that the call may change.
	template <typename New, typename Old> Path *ask(const char *what, Coord3D *changed, New &&byNew, Old &&byOld);

private:
	enum { NO_TURN = 9 };	///< a cell without a parent
	struct Span { RouteId first; Int x, y, width, height; };	///< cells of a bridge or wall
	struct KeptValue { const PathfindCell *cell; UnsignedShort cost; Bool blocked, hasBlocked; };

	struct KnownUnit	///< what the unit of a search thinks of another one
	{
		enum : uint8_t { THERE = 1, ALLY = 2, BOTH_INFANTRY = 4, CAN_THINK = 8, CRUSH_KNOWN = 16, CAN_CRUSH = 32 };
		Object *unit = nullptr;
		ObjectID id = INVALID_ID;
		uint16_t search = 0;
		uint8_t is = 0;
	};
	enum { KNOWN_UNITS = 64 };
	struct Window;
	struct Places;

	// units
	enum Look
	{
		ONLY_STANDING,	///< units that stand still; enough for isFree()
		ALL_UNITS,		///< also tells about units that pass by and about goals
		MOVING_TOO		///< units that pass by are in the way as well
	};
	KnownUnit meet(const Object *obj, ObjectID id) const;
	uint8_t unitsInWay(const Object *obj, PathfindLayerEnum layer, Int x, Int y, Int radius, Bool centerInCell, Look look, Bool searching = false);
	uint8_t findUnitsInWay(const Object *obj, PathfindLayerEnum layer, Int x, Int y, Int radius, Bool centerInCell, Look look, Bool searching);
	static Bool isFree(uint8_t units) { return (units & (RouteCell::MAY_PASS | RouteCell::ENEMY_FIXED | RouteCell::ALLY_FIXED)) == RouteCell::MAY_PASS; }
	static Bool isStuck(uint8_t units) { return (units & (RouteCell::MAY_PASS | RouteCell::ENEMY_FIXED)) != RouteCell::MAY_PASS; }
	Bool mayStay(const Object *obj, PathfindLayerEnum layer, Int x, Int y, Int radius, Bool centerInCell);
	Bool findMayStay(const Object *obj, PathfindLayerEnum layer, Int x, Int y, Int radius, Bool centerInCell);
	void changePlace(PathfindCell *cell, PlaceChange::Kind kind, ObjectID id, Int x, Int y);
	void setCells(const Object *obj, PathfindLayerEnum layer, const ICoord2D &at, Int radius, Bool centerInCell, PlaceChange::Kind kind);
	void clearCells(const Object *obj, const ICoord2D &at, Int radius, Bool centerInCell);

	// buildings and aircraft
	void coverRectangle(const Object *obj, Real offsetX, Real halfX, Real halfY, RouteFootprint &footprint) const;
	void coverCircle(const Object *obj, RouteFootprint &footprint) const;
	template <typename Visit> void visitEdges(const RouteEdges &edges, Visit &&visit);
	Bool wayAroundBuilding(const PathNode *node, PathNode *next, ObjectID ignored, Coord3D around[3]);

	// places
	Bool cellAt(const Coord3D &pos, Bool centerInCell, ICoord2D &cell) const;
	Bool adjustTo(Object *obj, const LocomotorSet &locomotorSet, Bool human, const ICoord2D &at, PathfindLayerEnum layer, Int radius, Bool centerInCell, Coord3D *dest, const Coord3D *groupDest);
	void pullTowards(Object *obj, const LocomotorSet &locomotorSet, Coord3D *place, const Coord3D *to);
	Int costBetween(const Object *obj, const LocomotorSet &locomotorSet, const Coord3D *from, const Coord3D *to);

	// cells
	RouteId idOf(PathfindLayerEnum layer, Int x, Int y) const;	///< like Pathfinder::getCell, NO_ROUTE_ID outside of the map
	RouteId groundId(Int x, Int y) const { return (static_cast<RouteId>(x + 1) << m_shift) + static_cast<RouteId>(y + 1); }
	PathfindLayerEnum layerOf(RouteId id) const;
	ICoord2D placeOf(RouteId id) const;
	PathfindCell *cellOf(RouteId id) const;
	uint8_t lookOf(RouteId id) const { return id < m_groundEnd ? m_look[id] : RouteTerrain::describe(*cellOf(id)); }
	RouteCell &touch(RouteId id)
	{
		RouteCell &cell = m_cells[id];
		if (cell.search != m_search)
			cell = RouteCell{ m_search, 0, 0, 0, 0 };
		return cell;
	}
	Bool isListed(RouteId id) const { return m_cells[id].search == m_search && (m_cells[id].state & RouteCell::LISTED); }

	/// The last cells that stopped a line, while one route is shortened. Nothing moves meanwhile.
	struct BlockedCells
	{
		enum { COUNT = 4 };
		ICoord2D cells[COUNT];
		unsigned next = 0;
		Bool isOn = false;
		void start() { std::fill(cells, cells + COUNT, ICoord2D{ -1, -1 }); isOn = true; }
		void stop() { isOn = false; }
	} m_blocked;
	void optimize(Path *path, const Object *obj, LocomotorSurfaceTypeMask surfaces, Bool blocked);

	// one search
	void begin();
	void setUnit(const Object *obj, const LocomotorSet &locomotorSet, Int radius, Bool centerInCell);
	void setGoal(RouteId id);
	void start(RouteId id, const ICoord2D &place);
	RouteId takeFirst(ICoord2D &place);
	void close(RouteId id) { m_cells[id].state |= RouteCell::LISTED; ++m_listed; }
	void list(RouteId id, RouteId parent, uint32_t turn, uint16_t cost, uint16_t total);
	void keep(RouteId id, Bool withBlocked);
	void finish() { m_map.m_cumulativeCellsAllocated += m_listed; }

	Int estimate(Int x, Int y) const;
	Bool mayMoveTo(RouteId id, uint8_t look) const;
	uint8_t checkUnits(PathfindLayerEnum layer, Int x, Int y);
	uint8_t unitsAt(RouteCell &cell, Int x, Int y)
	{
		if (!(cell.units & RouteCell::UNITS_KNOWN))
			cell.units = checkUnits(LAYER_GROUND, x, y);
		return cell.units;
	}
	Bool isOutsideHumanMap(Int x, Int y) const
	{
		const IRegion2D &e = m_map.m_logicalExtent;
		return m_human && (x < e.lo.x || x > e.hi.x || y < e.lo.y || y > e.hi.y);
	}
	Int expand(RouteId id, const ICoord2D &place);	///< tries the line to the goal and the 8 neighbours; returns how many cells it reached first
	void changeLayer(RouteId id, const ICoord2D &place);
	Bool lineMayPass(RouteId id, uint8_t look, Int x, Int y, uint8_t units) const;
	Bool visitOnLine(RouteId from, RouteId to, uint32_t turn);
	void walkTowardsGoal(RouteId id, const ICoord2D &from);
	void walkOnLayer(RouteId id, PathfindLayerEnum layer, const ICoord2D &from);
	void relax(RouteId from, UnsignedInt fromCost, RouteId to, uint32_t turn);
	void walkGroundPath(RouteId id, const ICoord2D &from, Int diameter, Bool crusher);

	// rough search from block to block, which marks the blocks the exact search may use
	Bool findCorridor(LocomotorSurfaceTypeMask surfaces, const Coord3D *from, const Coord3D *rawTo, Bool crusher, Bool closestOK);
	void markCorridor(const Coord3D *from, RouteId goal);
	void listRough(RouteId id, RouteId parent, Int cost, Int total) { list(id, parent, NO_TURN, static_cast<uint16_t>(cost), static_cast<uint16_t>(total)); keep(id, false); }
	UnsignedShort keptCost(RouteId id) const;
	static Int roughDistance(const ICoord2D &a, const ICoord2D &b);

	Path *directPath(Object *obj, const LocomotorSet &locomotorSet, const Coord3D *from, const Coord3D *rawTo);
	void addCells(Path *path, const Coord3D *from, RouteId goal, Bool center);
	Path *makePath(const Object *obj, LocomotorSurfaceTypeMask surfaces, const Coord3D *from, RouteId goal, Bool center, Bool blocked);

	Pathfinder &m_map;
	const uint8_t *m_look = nullptr;
	Int m_shift = 0;
	RouteId m_groundEnd = 0;
	Span m_spans[LAYER_LAST + 1] = {};
	std::vector<RouteCell> m_cellMemory;
	std::vector<RouteLink> m_linkMemory;
	RouteCell *m_cells = nullptr;
	RouteLink *m_links = nullptr;
	RouteQueue m_queue;

	/// For each ground cell that was listed and may be passed by the line to the goal: lineTag() | cost so far. Entries of older
	/// searches are higher than everything this search compares them with. Once column by column, like the cells, and once row by
	/// row, so that the cells of a line are close together in one of them.
	std::vector<uint32_t> m_lineCosts[2];
	enum { LAST_SEARCH = 0x7FFF };
	uint32_t lineTag() const { return static_cast<uint32_t>(LAST_SEARCH - m_search) << 17; } // 17: a cost and a step more must not reach the next one
	Int m_turnedShift = 0;
	RouteId turned(RouteId id) const { return (id & ((1u << m_shift) - 1)) << m_turnedShift | id >> m_shift; }
	void setLineCost(RouteId id, uint16_t cost) { m_lineCosts[0][id] = m_lineCosts[1][turned(id)] = lineTag() | cost; }

	uint16_t m_search = 0;
	Int m_listed = 0;		///< cells on the open and closed lists
	RouteId m_start = NO_ROUTE_ID, m_goal = NO_ROUTE_ID;
	RouteId m_uncounted = NO_ROUTE_ID;	///< a cell whose record the original makes before the search, so that it does not count it as reached
	ICoord2D m_startPlace, m_goalPlace;	///< the original gives the start cell coordinates that can differ from its place on the map

	const Object *m_obj = nullptr;
	LocomotorSurfaceTypeMask m_surfaces = 0;
	uint8_t m_mayMoveTo[16] = {};		///< for each type of cell, without and with a fence
	Int m_radius = 0;
	Bool m_centerInCell = false, m_human = true, m_crusher = false, m_downhillOnly = false, m_dozer = false, m_throughUnits = false;
	ICoord2D m_unitCell;	///< where the unit is; the first cells around it cost more when allies move there
	Int m_attackDistance = 0;	///< 0: go to the goal itself

	KnownUnit m_knownUnits[KNOWN_UNITS];

	// comparison with the old code
	Places *m_planned = nullptr;
	Bool m_comparing = false;
	std::vector<KeptValue> m_keptValues;
	struct Result;
	Result resultOf(Path *path, const Coord3D *changed) const;
	Bool checkKeptValues() const;
};

extern const Bool TheRoutesCompareMore;	///< ZHE_COMPARE=routes-more: also asks questions that battles hardly ever ask

[[noreturn]] void stopRoutes(const char *what, Int old, Int now);
inline void stopIfRoutesDiffer(const char *what, Int old, Int now)
{
	if (old != now)
		stopRoutes(what, old, now);
}
