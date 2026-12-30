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

// Coldwake: the roads of a map: strips on the ground with curves, junctions and faded ends. Derived from EA's W3DRoadBuffer.
#pragma once

#include "Common/AsciiString.h"
#include "WWMath/vector2.h"
#include <vector>

struct RoadPoint { float x, y, z, u, v; };

namespace models
{

struct RoadEnd
{
	Vector2 at, top, bottom; // the middle and the two sides
	int count = 0; // how many other roads end here; below 0: a junction
	bool angled = false, join = false; // no curve here; fades out here
};

struct Road
{
	enum Shape { STRIP, CURVE, TEE, FOUR_WAY, Y, H, H_FLIPPED, FADE, SHAPES }; // drawn in this order
	RoadEnd a, b;
	Shape shape = STRIP;
	float radius = 1.5f; // of its curves, in widths
	float width = 8.0f, part = 1.0f; // part of the texture's width that is road
	int kind = 1;
	AsciiString texture;
	std::vector<RoadPoint> points; // two for each step along it: right, left
};

class Roads
{
public:
	void load(); // from the objects of the map
	void clear() { m_roads.clear(); }
	const std::vector<Road> &all() const { return m_roads; }

private:
	struct Arm { RoadEnd *here, *there; };
	void readMap();
	void insert(Road road, bool count);
	void move(int from, int to);
	void linkBefore(int i);
	void linkAfter(int i);
	bool arms(const Vector2 &at, int first, Arm *arms, int wanted);
	bool addPiece(const Road &like, Road::Shape shape, const Vector2 &from, const Vector2 &to); // false: there is no room for more
	bool addY(int i, const Vector2 &at);
	void addTee(int i, const Vector2 &at);
	void addFourWay(int i, const Vector2 &at);
	void addCurves();
	void addCurve(int first, int second);
	void addFades();

	std::vector<Road> m_roads;
	size_t m_most = 0;
};
extern Roads theRoads;

}
