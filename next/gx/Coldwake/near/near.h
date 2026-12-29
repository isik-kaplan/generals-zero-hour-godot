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

// Coldwake: which units are near, what they touch, what every player sees. Replaces the inside of EA's PartitionManager and gives exactly
// the same answers in the same order (derived from their PartitionManager.cpp).
//
// The map is a grid of cells. Every unit is in the list of each cell that its shape touches, the newest arrival first.
// A search visits the cells ring by ring around its centre, inside a ring row by row, and each list from the front. That order decides
// which of two equally distant units wins, so it is part of the rules of the game: see Map::closest.
//
// ZHE_OLD=near uses EA's code instead. ZHE_COMPARE=near lets both answer everything and ends the program at the first difference.
#pragma once

#include "Common/Geometry.h"
#include "GameClient/Display.h"
#include <vector>

class GeometryInfo;
struct FindPositionOptions;
class Object;
class PartitionData;
class PartitionFilter;
class SimpleObjectIterator;
class Xfer;

namespace nearby
{
enum Mode { OURS, OLD, COMPARE };
extern const Mode mode;
inline bool runs() { return mode != OLD; }    // our state is kept
inline bool decides() { return mode == OURS; } // and it is the one that counts
[[noreturn]] void differs(const char *what, ...); // ZHE_COMPARE found a difference
void report();
extern UnsignedInt compared[15]; // how many answers were compared, by kind: a comparison that never ran proves nothing
enum { SEARCHES, FILTERS, SHAPES, CONTACTS, CELLS, FOG, STATUS, LISTS, NESTED, COUNTS, PLACES, LINES, WORTHS, CLIPS, LAMPS };

inline Int down(Real v) { if (!(fabsf(v) < 1.0e9f)) return REAL_TO_INT_FLOOR(v); const Int i = (Int)v; return i - (v < (Real)i); } // the cell that a number lies in

struct Touch // a unit in the list of one cell
{
	PartitionData *who;
	Touch *next, *prev;
	Int cell;
};

struct Unit // what we keep about each unit; a search reads only the first line of memory
{
	Object *object = nullptr;                 // none: a building that is gone, but that somebody remembers in the fog
	Real x = 0, y = 0, z = 0;                 // a copy of the object's place, see placed()
	Real circle = 0, sphere = 0, toCenter = 0; // and of its size
	UnsignedInt seen = 0;                     // the last search or scan that came across it
	Int found = 0;                            // where that search noted it
	Int lastCell = -1;                        // the cell of its centre at the last update, -1: none
	Int touches = 0, room = 0;
	Bool collides = true;                     // not KINDOF_NO_COLLIDE
	UnsignedInt pairRound = 0;                // the last update in which the next two were set
	Int lastPair = -1;                        // the last pair that another unit found with this one
	Bool paired = false;                      // it has looked for pairs itself
	Touch *touch = nullptr;                   // the cells it touches, in the order in which its shape is filled
	Touch few[4];                             // enough for nearly all
	UnsignedByte status[MAX_PLAYER_COUNT] = {}, before[MAX_PLAYER_COUNT] = {}; // ObjectShroudStatus now and before
	Bool everSeen[MAX_PLAYER_COUNT] = {};

	~Unit() { if (touch != few) delete[] touch; }
	void placed(const Object *object);
};

// Too far from each other to touch, whatever their shapes and directions: no corner is farther out than 1.4143 times the size.
inline bool apart(const Unit &a, const Unit &b)
{
	const Real dx = a.x - b.x, dy = a.y - b.y, sizes = a.circle + b.circle;
	return dx * dx + dy * dy > sizes * sizes * 2.01f + 1.0f;
}

struct Heights { Real low, high; };

struct Shape // one side of a collision
{
	Real x, y, z, angle, major, minor, height;
	GeometryType type;
	Shape(const Coord3D &at, const GeometryInfo &g, Real a);
	Real above() const { return type == GEOMETRY_SPHERE ? major : height; }
	Real below() const { return type == GEOMETRY_SPHERE ? major : 0.0f; }
};
// Do they touch, and roughly where? Heights are compared by the caller.
bool collide(const Shape &a, const Shape &b, Coord3D *where);
bool objectsCollide(const Object *a, const Object *b, Coord3D *where);

// The direction in which "from" looks against the way to a place, as cosine. Whether the angle is larger than a limit up to a right angle, to either
// side, is nearly always clear from the cosine alone; only close to the limit the angle itself is calculated, as EA's code always did.
Real cosineTo(const Object *from, const Coord3D &to);
bool angleBeyond(Real cosine, Real limit);

// The four ways to measure: from the centres or the edges, flat or in space. A missing geometry is a point.
Real distance(Int how, const Coord3D &a, const GeometryInfo *ga, const Coord3D &b, const GeometryInfo *gb, Coord3D *way);

class Map
{
public:
	void open(Int width, Int height, Real cellSize, Real left, Real top);
	void close();
	Int cells() const { return (Int)m_first.size(); }
	Int cellOf(Real x, Real y) const; // -1: outside

	// units
	void enter(PartitionData *who, Int room);
	void cover(PartitionData *who, GeometryType type, Bool isSmall, const Coord3D &at, Real angle, Real major, Real minor);
	void leave(PartitionData *who);
	Int count(Int cell) const;
	const Touch *first(Int cell) const { return m_first[cell]; }
	Object *closest(const Object *self, const Coord3D &at, Real maxDist, Int how, PartitionFilter **filters, SimpleObjectIterator *all, Real &bestSqr);

	// what the latest search came across, for the comparison
	UnsignedInt latest() const { return m_search; }
	std::vector<PartitionData *> seen() const;
	void setSeen(const std::vector<PartitionData *> &units);

	// pairs of units that share a cell, gathered during one update
	struct Pair { PartitionData *a, *b; Int next; }; // next: the pair before this one that was found by another unit and has the same b, -1: none
	std::vector<Pair> pairs;
	void startPairs();
	void addPairs(PartitionData *who);
	void forget(PartitionData *who);

	// Fog. For every cell and player: 1 never seen, 0 seen before, below 0 the number of those who look; and the number of those who hide it.
	enum Change { LOOK, UNLOOK, HIDE, UNHIDE };
	void change(Change what, Int player, Int cell, Int n = 1);
	void changeDisc(Change what, Int x, Int y, Int radius, UnsignedInt players);
	CellShroudStatus seen(Int player, Int cell) const { const Short l = m_level[at(player, cell)]; return l == 1 ? CELLSHROUD_SHROUDED : l == 0 ? CELLSHROUD_FOGGED : CELLSHROUD_CLEAR; }
	enum Memory { NOTHING, REMEMBER, FORGET };
	ObjectShroudStatus status(PartitionData *who, Int player, Memory &memory);
	void getLevels(Int cell, ShroudLevel *levels) const;
	void setLevels(Int cell, const ShroudLevel *levels);
	void crc(Xfer *xfer) const;
	void forgetStatus(Int player, Int cell);

	// Danger and value of an area, for the computer players
	void addDisc(bool danger, Int x, Int y, Int radius, UnsignedInt amount, UnsignedInt players, Int sign);
	UnsignedInt worthOf(bool danger, UnsignedInt players, Int cell) const; // players: one bit for each
	Int mostWorth(bool danger, UnsignedInt players) const;
	Int nearestWorth(bool danger, UnsignedInt players, const Coord3D &from, UnsignedInt amount, bool more, bool &edge) const;
	Int worth(bool danger, Int player, Int cell) const { return (danger ? m_danger : m_value)[at(player, cell)]; }

	std::vector<Heights> heights; // of the ground, for every cell
	bool heightsAlong(const Coord3D &from, const Coord3D &to, Real *low, Real *high, Coord2D *lowAt, Coord2D *highAt) const;

private:
	struct Row { Int y, half; const Real *share; };          // share: how much of the amount each cell gets
	struct Disc { std::vector<Row> rows; std::vector<Real> shares; };
	struct Found { uint64_t order; Real sqr; PartitionData *who; };

	size_t at(Int player, Int cell) const { return (size_t)player * m_first.size() + cell; }
	void touch(PartitionData *who, Int cell);
	void touchOnce(PartitionData *who, Int x, Int y);
	const Disc &disc(Int radius);

	Int m_width = 0, m_height = 0, m_words = 0, m_maxRing = 0;
	Real m_cellSize = 0, m_inverse = 0, m_left = 0, m_top = 0;
	std::vector<Touch *> m_first;
	std::vector<uint64_t> m_used;         // one bit for every cell with units, by row
	std::vector<UnsignedShort> m_ring;    // for a cell this far down and right: how many cell sizes away units in it may be at least
	std::vector<Short> m_level, m_hide;   // by player, then cell
	std::vector<Int> m_danger, m_value;   // by player, then cell
	std::vector<Disc> m_discs;            // by radius
	std::vector<std::vector<ICoord2D>> m_circles; // the cells a round unit touches, by radius
	std::vector<Found> m_found;
	UnsignedInt m_pairRound = 0;          // goes up with every update
	UnsignedInt m_search = 0;
};

// A free place around a centre; first: the angle to begin with.
bool findPlace(const Coord3D &center, Real first, const FindPositionOptions &options, Coord3D &result);

Bool allows(PartitionFilter **filters, Object *object); // asks the filters, or during a comparison what they said the first time
struct Tape
{
	struct Answer { Object *object; Bool yes, searched; std::vector<PartitionData *> seen; }; // searched: the filter did search too, and what that came across
	std::vector<Answer> said;
	size_t next = 0;
	bool replay = false;
};
extern Tape *tape;
extern Int searching; // how many searches are under way, more than 1: a filter searches
}
