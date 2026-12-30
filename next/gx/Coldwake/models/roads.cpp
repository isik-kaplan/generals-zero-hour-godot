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

// Coldwake: the roads of a map. Derived from EA's W3DRoadBuffer.cpp; the arithmetic is the same.
#include "models/roads.h"
#include "Common/GlobalData.h"
#include "Common/MapObject.h"
#include "GameClient/TerrainRoads.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "WWMath/lineseg.h"
#include "WWMath/vector3.h"
#include "WWMath/wwmath.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace models
{

Roads theRoads;

namespace
{

const float TIGHT = 0.5f, WIDE = 1.5f; // radius of a curve in widths of the road
const float JUNCTION = 1.03f; // junctions are a little wider than the roads

float cross(const Vector2 &a, const Vector2 &b) { return a.X * b.Y - a.Y * b.X; }
int side(const Vector2 &a, const Vector2 &b) { const float c = cross(a, b); return c < 0 ? -1 : c > 0 ? 1 : 0; } // 1: b is to the left of a
Vector2 left(const Vector2 &v) { return Vector2(-v.Y, v.X); }
Vector2 turned(Vector2 v, float angle) { v.Rotate(angle); return v; }
Vector3 flat(const Vector2 &v) { return Vector3(v.X, v.Y, 0); }
Vector2 flat(const Vector3 &v) { return Vector2(v.X, v.Y); }

bool meet(const LineSegClass &a, const LineSegClass &b, Vector2 &at)
{
	Vector3 first, second; float unused;
	if (!a.Find_Intersection(b, &first, &unused, &second, &unused)) return false;
	at = flat(first);
	return true;
}

void spread(RoadEnd &end, const Vector2 &by, bool topThere)
{
	end.top = topThere ? end.at + by : end.at - by;
	end.bottom = topThere ? end.at - by : end.at + by;
}

Vector2 halfWidth(const Road &r) // from the middle to its left side
{
	Vector2 across = left(r.b.at - r.a.at);
	across.Normalize();
	across *= r.width * r.part / 2.0f;
	return across;
}

void count(Road &one, Road &other)
{
	if (one.kind != other.kind) return;
	for (RoadEnd *a : {&one.a, &one.b}) for (RoadEnd *b : {&other.a, &other.b}) if (a->at == b->at) { ++a->count; ++b->count; }
}

void miter(Road &one, Road &two) // one.a and two.b meet without a curve
{
	for (Vector2 RoadEnd::*edge : {&RoadEnd::top, &RoadEnd::bottom})
	{
		Vector2 at;
		if (meet(LineSegClass(flat(one.a.*edge), flat(one.b.*edge)), LineSegClass(flat(two.a.*edge), flat(two.b.*edge)), at)) two.b.*edge = one.a.*edge = at;
	}
}

// ---- points

enum { BOTTOM_LEFT, BOTTOM_RIGHT, TOP_LEFT, TOP_RIGHT };

// The ground under the four corners. The texture has u, v at the place "at", and runs along the road.
void cover(Road &road, const Vector2 &at, Vector2 across, Vector2 along, const Vector2 *corner, float u, float v, float vWidth)
{
	const float length = along.Length(), half = across.Length();
	across.Normalize(); along.Normalize();
	const int steps = std::max((int)(length / MAP_XY_FACTOR + 1), 2), rows = std::min(std::max((int)(2 * half / MAP_XY_FACTOR + 1), 2), 100);
	const Vector2 start = corner[BOTTOM_LEFT], up1 = corner[TOP_LEFT] - start, up2 = corner[TOP_RIGHT] - corner[BOTTOM_RIGHT], along1 = corner[BOTTOM_RIGHT] - start;
	const Vector2 along2 = corner[TOP_RIGHT] - corner[TOP_LEFT] + (up1 - up2);
	struct Step { Vector2 right, left; float z, i; };
	const auto step = [&](int i)
	{
		Step s;
		const float f = (float)i / (steps - 1), rest = 1.0f - f;
		s.z = WorldHeightMap::getMinHeightValue() * MAP_HEIGHT_SCALE; s.i = (float)i;
		for (int j = 0; j < rows; ++j)
		{
			const float g = (float)j / (rows - 1), restG = 1.0f - g;
			const Vector2 p = start + (along1 * restG * f) + (along2 * g * f) + (up1 * rest * g) + (up2 * f * g);
			s.z = std::max(s.z, (float)TheTerrainRenderObject->getMaxCellHeight(p.X, p.Y));
			if (j == 0) s.right = p;
			s.left = p;
		}
		return s;
	};
	const auto put = [&](const Step &s)
	{
		for (const Vector2 &p : {s.right, s.left})
		{
			const Vector2 from = p - at;
			road.points.push_back({p.X, p.Y, s.z + MAP_HEIGHT_SCALE / 8, u + Vector2::Dot_Product(along, from) / (road.width * 4), v - Vector2::Dot_Product(across, from) / (vWidth * 4)});
		}
	};
	road.points.clear();
	Step last = step(0), now = step(1);
	put(last);
	for (int i = 2; i < steps; ++i)
	{
		const Step next = step(i);
		float straight = last.z * (now.i - last.i) + next.z * (next.i - now.i);
		straight /= next.i - last.i;
		if (!(straight >= now.z && straight < now.z + MAP_HEIGHT_SCALE * 1.1f)) { put(now); last = now; } // else it can be left out
		now = next;
	}
	put(now);
}

void cover(Road &r)
{
	const Vector2 at = r.a.at;
	Vector2 along = r.b.at - at, across = left(along), corner[4];
	const auto around = [&](const Vector2 &from, const Vector2 &by) // a rectangle from its lower left
	{
		corner[BOTTOM_LEFT] = from; corner[BOTTOM_RIGHT] = from + by;
		corner[TOP_RIGHT] = corner[BOTTOM_RIGHT] + 2 * across; corner[TOP_LEFT] = from + 2 * across;
	};
	if (r.shape == Road::STRIP)
	{
		across = halfWidth(r);
		corner[BOTTOM_LEFT] = r.a.bottom; corner[TOP_LEFT] = r.a.top; corner[BOTTOM_RIGHT] = r.b.bottom; corner[TOP_RIGHT] = r.b.top;
		cover(r, at, across, along, corner, 0.0f, 85.0f / 512.0f, r.width);
		return;
	}
	if (r.shape == Road::TEE || r.shape == Road::FOUR_WAY)
	{
		const float half = r.width * JUNCTION / 2.0f;
		along.Normalize(); along *= half;
		across.Normalize(); across *= half;
		Vector2 back = along;
		back.Normalize(); back *= r.part * r.width / 2.0f;
		along += back;
		around(at - back - across, along);
		cover(r, at, across, along, corner, 425.0f / 512.0f, (r.shape == Road::TEE ? 255.0f : 425.0f) / 512.0f, r.width);
		return;
	}
	if (r.shape == Road::CURVE)
	{
		const bool tight = r.radius == TIGHT;
		along.Normalize(); along *= r.width;
		across.Normalize(); across *= fabsf(r.part * r.width / 2.0f);
		around(at - across, tight ? along * 0.5f : along);
		corner[BOTTOM_RIGHT] += along * 0.1f; corner[BOTTOM_RIGHT] += across * (tight ? 0.2f : 0.4f);
		corner[BOTTOM_LEFT] -= across * (tight ? 0.1f : 0.2f); corner[BOTTOM_LEFT] -= along * 0.02f;
		corner[TOP_LEFT] -= along * 0.02f;
		corner[TOP_RIGHT] -= along * 0.4f; corner[TOP_RIGHT] += across * (tight ? 0.2f : 0.4f);
		cover(r, at, across, along, corner, 4.0f / 512.0f, (tight ? 425.0f : 255.0f) / 512.0f, r.width);
		return;
	}
	if (fabsf(along.X) < 0.25f && fabsf(along.Y) < 0.25f) { along.Set(1, 0); across.Set(0, 1); }
	else { along.Normalize(); across.Normalize(); }
	const auto box = [&](const Vector2 &from, const Vector2 &by, const Vector2 &over) { corner[BOTTOM_LEFT] = from; corner[BOTTOM_RIGHT] = from + by; corner[TOP_RIGHT] = corner[BOTTOM_RIGHT] + over; corner[TOP_LEFT] = from + over; };
	if (r.shape == Road::FADE)
	{
		along *= r.width * 48 / 128; // 48 points of the texture
		across *= r.part * (1 + 8.0f / 128); // and 8 more than the road
		corner[TOP_LEFT] = at + across * 0.5f - along * 0.65f;
		corner[BOTTOM_LEFT] = corner[TOP_LEFT] - across;
		corner[BOTTOM_RIGHT] = corner[BOTTOM_LEFT] + along;
		corner[TOP_RIGHT] = corner[TOP_LEFT] + along;
		cover(r, at, across, along, corner, 106.0f / 512.0f, 425.0f / 512.0f, r.part);
	}
	else if (r.shape == Road::Y)
	{
		along *= r.width; across *= r.width;
		along *= 1.59f;
		corner[TOP_LEFT] = at + across * 0.29f - along * 0.5f;
		corner[BOTTOM_LEFT] = corner[TOP_LEFT] - across * 1.08f;
		corner[BOTTOM_RIGHT] = corner[BOTTOM_LEFT] + along;
		corner[TOP_RIGHT] = corner[TOP_LEFT] + along;
		cover(r, at, across, along, corner, 255.0f / 512.0f, 226.0f / 512.0f, r.width);
	}
	else
	{
		const bool flipped = r.shape == Road::H_FLIPPED;
		along *= r.width; across *= r.width;
		across *= 1.35f;
		const Vector2 half = along * r.part / 2;
		box(at - across * (flipped ? 0.20f : 0.8f) - half, half + along * 1.2f, across);
		cover(r, at, flipped ? -across : across, along, corner, 202.0f / 512.0f, 364.0f / 512.0f, r.width);
	}
}

}

// ---- roads of the map, those that go on from each other one after the other

void Roads::load()
{
	clear();
	m_most = TheGlobalData->m_maxRoadSegments;
	m_roads.reserve(m_most); // so they stay in their places
	readMap();
	for (Road &r : m_roads) r.a.count = r.b.count = 0;
	for (size_t j = 1; j < m_roads.size(); ++j) for (size_t i = 0; i < j; ++i) count(m_roads[i], m_roads[j]);
	for (int i = 0, n = (int)m_roads.size(); i < n; ++i)
	{
		Road &r = m_roads[i];
		for (RoadEnd *end : {&r.a, &r.b}) if (end->count == 2) addTee(i, Vector2(end->at));
		for (RoadEnd *end : {&r.a, &r.b}) if (end->count == 3) addFourWay(i, Vector2(end->at));
	}
	addCurves();
	addFades();
	if (TheTerrainRenderObject && TheTerrainRenderObject->getMap()) for (Road &r : m_roads) cover(r);
}

void Roads::readMap()
{
	for (MapObject *one = MapObject::getFirstMapObject(); one && m_roads.size() < m_most; one = one->getNext())
	{
		if (!one->getFlag(FLAG_ROAD_POINT1)) continue;
		MapObject *two = one->getNext();
		if (!two) break;
		if (!two->getFlag(FLAG_ROAD_POINT2)) continue;
		Road r;
		r.a.at.Set(one->getLocation()->x, one->getLocation()->y);
		r.b.at.Set(two->getLocation()->x, two->getLocation()->y);
		if (r.a.at == r.b.at) r.b.at.X += 0.25f;
		if (TerrainRoadType *type = TheTerrainRoads->findRoad(one->getName())) { r.part = type->getRoadWidthInTexture(); r.width = type->getRoadWidth(); r.kind = type->getID(); r.texture = type->getTexture(); }
		else for (type = TheTerrainRoads->firstRoad(); type; type = TheTerrainRoads->nextRoad(type)) if (type->getID() == r.kind) r.texture = type->getTexture();
		r.a.angled = one->getFlag(FLAG_ROAD_CORNER_ANGLED); r.a.join = one->getFlag(FLAG_ROAD_JOIN);
		r.b.angled = two->getFlag(FLAG_ROAD_CORNER_ANGLED); r.b.join = two->getFlag(FLAG_ROAD_JOIN);
		r.radius = one->getFlag(FLAG_ROAD_CORNER_TIGHT) ? TIGHT : WIDE;
		insert(r, true);
		one = two;
	}
	std::vector<Road> first; // once more, now that all are counted
	first.reserve(m_most);
	first.swap(m_roads);
	for (const Road &r : first) insert(r, false);
}

void Roads::insert(Road r, bool counts)
{
	const Vector2 across = halfWidth(r);
	spread(r.a, across, true); spread(r.b, across, true);
	if (counts) { r.a.count = r.b.count = 0; for (Road &other : m_roads) count(other, r); }
	if (m_roads.size() >= m_most) return;
	bool flip = false, before = false, after = false;
	size_t i = 0;
	for (; i < m_roads.size() && !before && !after; ++i)
	{
		const Road &o = m_roads[i];
		if ((o.a.at == r.a.at && o.b.at == r.b.at) || (o.a.at == r.b.at && o.b.at == r.a.at)) return; // it is there already
		if (r.a.count == 1)
		{
			if (o.a.at == r.a.at) flip = after = true;
			if (o.b.at == r.a.at) { flip = false; before = true; }
		}
		if (r.b.count == 1)
		{
			if (o.a.at == r.b.at) { flip = false; after = true; }
			if (o.b.at == r.b.at) flip = before = true;
		}
	}
	if (before && !after) --i; // the loop has gone one on
	if (flip) std::swap(r.a, r.b);
	m_roads.insert(m_roads.begin() + i, r);
	if (before) linkBefore((int)i);
	else if (after) linkAfter((int)i);
}

void Roads::move(int from, int to)
{
	const auto at = m_roads.begin();
	if (from < to) std::rotate(at + from, at + from + 1, at + to + 1);
	else if (from > to) std::rotate(at + to, at + from, at + from + 1);
}

void Roads::linkBefore(int i) // puts what goes on from its end b in front of it
{
	const int n = (int)m_roads.size();
	int end = i + 1;
	while (end < n - 1 && m_roads[end].a.at == m_roads[end + 1].b.at) ++end;
	for (int k = end + 1; k < n && m_roads[i].b.count == 1;)
	{
		const Vector2 at = m_roads[i].b.at;
		Road &r = m_roads[k];
		if (r.a.at != at && r.b.at == at) std::swap(r.a, r.b);
		if (r.a.at == at) { move(k, i); ++end; k = std::max(k, end + 1); }
		else ++k;
	}
}

void Roads::linkAfter(int i) // puts what goes on from its end a behind it
{
	const int n = (int)m_roads.size();
	for (int k = i + 1; k < n && i < n - 1 && m_roads[i].a.count == 1;)
	{
		const Vector2 at = m_roads[i].a.at;
		Road &r = m_roads[k];
		if (r.b.at != at && r.a.at == at) std::swap(r.a, r.b);
		if (r.b.at == at) move(k, ++i);
		else ++k;
	}
}

// ---- junctions

bool Roads::addPiece(const Road &like, Road::Shape shape, const Vector2 &from, const Vector2 &to)
{
	if (m_roads.size() >= m_most) return false;
	Road r;
	r.a.at = from; r.b.at = to;
	r.shape = shape;
	r.radius = like.radius; r.width = like.width; r.part = like.part; r.kind = like.kind; r.texture = like.texture;
	m_roads.push_back(r);
	return true;
}

bool Roads::arms(const Vector2 &at, int first, Arm *arms, int wanted)
{
	Road &r = m_roads[first];
	arms[0] = r.a.at == at ? Arm{&r.a, &r.b} : Arm{&r.b, &r.a};
	int found = 1;
	for (size_t i = first + 1; i < m_roads.size(); ++i)
	{
		Road &o = m_roads[i];
		for (const Arm &arm : {Arm{&o.a, &o.b}, Arm{&o.b, &o.a}}) if (arm.here->at == at)
		{
			arm.here->count = -2;
			if (found < wanted) ++found;
			arms[found - 1] = arm; // the last one if there are more
		}
	}
	return found == wanted;
}

static const int TRIPLES[3][3] = {{0, 1, 2}, {0, 2, 1}, {2, 1, 0}}; // two that belong together, and the third
static int least(const float *value) { return value[0] < value[1] ? (value[0] < value[2] ? 0 : 2) : (value[1] < value[2] ? 1 : 2); }

bool Roads::addY(int index, const Vector2 &at)
{
	Arm arm[3];
	if (!arms(at, index, arm, 3)) return false;
	Vector2 v[3];
	for (int i = 0; i < 3; ++i) { v[i] = arm[i].there->at - at; v[i].Normalize(); }
	const float cos30 = 0.866f, cos45 = 0.707f;
	float score[3];
	for (int i = 0; i < 3; ++i)
	{
		const Vector2 &one = v[TRIPLES[i][0]], &two = v[TRIPLES[i][1]], &stem = v[TRIPLES[i][2]], over = left(stem);
		if (Vector2::Dot_Product(one, two) < -cos30) return false; // nearly straight
		score[i] = 2.0f;
		if (side(stem, one) * side(stem, two) == -1 && side(over, one) == 1 && side(over, two) == 1)
			score[i] = fabsf(Vector2::Dot_Product(stem, one) + cos45) + fabsf(Vector2::Dot_Product(stem, two) + cos45);
	}
	const int best = least(score);
	if (score[best] >= 2.0f || m_roads.size() >= m_most) return false;
	const int *t = TRIPLES[best];
	const Road &like = m_roads[index];
	Vector2 up = v[t[2]];
	up.Normalize();
	up *= 0.5f * like.width;

	RoadEnd &stem = *arm[t[2]].here;
	stem.at += up * 0.55f; stem.top += up * 0.55f; stem.bottom += up * 0.55f;
	const bool swapped = side(v[t[2]], v[t[0]]) != -1;
	for (int i = 0; i < 2; ++i)
	{
		RoadEnd &leg = *arm[t[i]].here;
		const Vector2 out = turned(up, (i == 0) != swapped ? -3 * PI / 4 : 3 * PI / 4);
		leg.at += out * 1.1f;
		spread(leg, left(out) * like.part, side(out, leg.top - at) == 1);
	}
	for (const Arm &a : arm) a.here->count = 0;
	addPiece(like, Road::Y, at, at + turned(up, -(PI / 2)));
	m_roads.back().a.count = -3;
	return true;
}

void Roads::addTee(int index, const Vector2 &at)
{
	Arm arm[3];
	if (addY(index, at) || !arms(at, index, arm, 3)) return;
	Vector2 v[3];
	for (int i = 0; i < 3; ++i) { v[i] = arm[i].there->at - at; v[i].Normalize(); }
	float dot[3];
	for (int i = 0; i < 3; ++i) dot[i] = Vector2::Dot_Product(v[TRIPLES[i][0]], v[TRIPLES[i][1]]);
	const int *t = TRIPLES[least(dot)]; // the two that are the most opposite each other
	const Road &like = m_roads[index];
	RoadEnd &one = *arm[t[0]].here, &two = *arm[t[1]].here, &third = *arm[t[2]].here;
	const Vector2 &out = v[t[2]];
	Vector2 up = v[t[1]] - v[t[0]];
	up.Normalize();
	const bool slanted = fabsf(Vector2::Dot_Product(up, out)) > 0.5f, mirror = cross(up, out) < 0;
	up.Normalize();
	up *= 0.5f * like.width;
	const Vector2 tee = turned(up, mirror ? -(PI / 2) : PI / 2);
	const bool flip = slanted && side(tee, out) == 1;

	one.at = at - (slanted ? up * (flip != mirror ? 2.05f : .46f) : up);
	two.at = at + (slanted ? up * (flip != mirror ? .46f : 2.05f) : up);
	const Vector2 right = (cross(up, tee) < 0 ? -tee : tee) * like.part;
	for (RoadEnd *end : {&one, &two}) spread(*end, right, cross(up, end->top - end->at) > 0);
	if (slanted)
	{
		const Vector2 slant = turned(tee, flip ? PI / 4 : -PI / 4);
		third.at += slant * 2.10f;
		spread(third, left(slant) * like.part, side(slant, third.top - at) == 1);
	}
	else
	{
		third.at = at + tee;
		spread(third, up * like.part, cross(right, third.top - third.at) < 0);
	}
	for (const Arm &a : arm) a.here->count = 0;
	if (addPiece(like, !slanted ? Road::TEE : flip ? Road::H_FLIPPED : Road::H, at, at + tee)) m_roads.back().a.count = -3;
}

void Roads::addFourWay(int index, const Vector2 &at)
{
	Arm arm[4];
	if (!arms(at, index, arm, 4)) return;
	Vector2 v[4];
	for (int i = 0; i < 4; ++i) { v[i] = arm[i].there->at - at; v[i].Normalize(); }
	static const int pairs[6][4] = {{0, 1, 2, 3}, {0, 2, 1, 3}, {0, 3, 2, 1}, {1, 2, 0, 3}, {1, 3, 0, 2}, {2, 3, 0, 1}}; // two opposite each other, then the others
	const int *p = pairs[0];
	for (const auto &pair : pairs) if (Vector2::Dot_Product(v[pair[0]], v[pair[1]]) < Vector2::Dot_Product(v[p[0]], v[p[1]])) p = pair;
	const Road &like = m_roads[index];
	Vector2 up = v[p[1]] - v[p[0]];
	up.Normalize();
	up *= 0.5f * like.width;
	RoadEnd *end[4];
	for (int i = 0; i < 4; ++i) end[i] = arm[p[i]].here;
	const Vector2 tee = turned(up, cross(up, arm[p[2]].there->at - at) < 0 ? -(PI / 2) : PI / 2), across = turned(up, PI / 2) * like.part;
	end[0]->at = at - up; end[1]->at = at + up;
	end[2]->at = at + tee; end[3]->at = at - tee;
	for (int i = 0; i < 2; ++i) spread(*end[i], across, cross(up, end[i]->top - end[i]->at) > 0);
	for (int i = 2; i < 4; ++i) spread(*end[i], up * like.part, cross(across, end[i]->top - end[i]->at) < 0);
	for (RoadEnd *e : end) e->count = 0;
	if (!addPiece(like, Road::FOUR_WAY, at, at + (up.X < 0 ? -up : up))) return; // it is the same on both sides, so it goes to the right
	m_roads.back().part = JUNCTION;
	m_roads.back().a.count = -4;
}

// ---- curves between two roads

void Roads::addCurves()
{
	int start = -1; // of roads that go on from each other
	for (int i = 0, n = (int)m_roads.size(); i < n; ++i)
	{
		if (i < n - 1 && m_roads[i].a.at == m_roads[i + 1].b.at)
		{
			if (m_roads[i + 1].b.count != 1 || m_roads[i].a.count != 1) continue;
			addCurve(i, i + 1);
			if (start < 0) start = i;
		}
		else if (start >= 0)
		{
			if (m_roads[i].a.at == m_roads[start].b.at && m_roads[start].b.count == 1 && m_roads[i].a.count == 1) addCurve(i, start); // a ring
			start = -1;
		}
	}
}

void Roads::addCurve(int first, int second)
{
	Road &one = m_roads[first], &two = m_roads[second];
	if (one.kind != two.kind) return;
	const float radius = one.radius * one.width, turn = -PI / 6.0f; // 30 degrees for each piece
	LineSegClass line1(flat(one.a.at), flat(one.b.at)), line2(flat(two.a.at), flat(two.b.at));
	const float steps = WWMath::Acos(Vector3::Dot_Product(line1.Get_Dir(), line2.Get_Dir())) / (PI / 6.0f);
	Vector2 *p1 = &one.a.at, *p2 = &one.b.at, *p3 = &two.a.at, *p4 = &two.b.at;
	if (!(Vector3::Cross_Product_Z(line1.Get_Dir(), line2.Get_Dir()) > 0)) // it turns the other way
	{
		std::swap(p1, p4); std::swap(p2, p3);
		line1.Set(flat(*p1), flat(*p2)); line2.Set(flat(*p3), flat(*p4));
	}
	if (steps < 0.9 || one.a.angled) { miter(one, two); return; }

	Vector3 in1(radius * line1.Get_Dir()), in2(radius * line2.Get_Dir());
	in1.Rotate_Z(-PI / 2); in2.Rotate_Z(-PI / 2);
	Vector3 middle, other; float unused;
	if (!LineSegClass(flat(*p1) + in1, flat(*p2) + in1).Find_Intersection(LineSegClass(flat(*p3) + in2, flat(*p4) + in2), &middle, &unused, &other, &unused)) return;
	Vector3 end2 = middle, end1;
	LineSegClass(middle, middle - in2).Find_Intersection(line2, &end2, &unused, &other, &unused);
	LineSegClass(middle, middle - in1).Find_Intersection(line1, &end1, &unused, &other, &unused);
	// a road that is shorter than the curve
	if (Vector3::Dot_Product(line2.Get_Dir(), end2 - flat(*p3)) < 0.5f || Vector3::Dot_Product(line1.Get_Dir(), flat(*p2) - end1) < 0.5f) { miter(one, two); return; }

	*p4 = flat(end2);
	Vector2 at = *p4, along = *p3 - at, center = left(along);
	center.Normalize();
	center *= radius;
	center += at;
	const auto next = [&] // one piece on
	{
		const Vector2 from = at - center;
		Vector2 to = turned(from, turn);
		to.Y -= from.Y; to.X -= from.X;
		at += to;
		along.Rotate(turn);
		return addPiece(one, Road::CURVE, at, at + along);
	};
	if (!next()) return;
	for (int i = 2; i < steps; ++i) if (!next()) return;
	*p1 = flat(end1);
	if (steps > 1.0)
	{
		const Vector2 back = *p1 + *p1 - *p2 - *p1;
		if (!addPiece(one, Road::CURVE, *p1, *p1 + back)) return;
	}
	spread(one.a, halfWidth(one), true);
	spread(two.b, halfWidth(two), true);
}

// ---- ends that fade out, on another kind of road or alone

void Roads::addFades()
{
	for (int i = 0, n = (int)m_roads.size(); i < n; ++i)
	{
		Road &r = m_roads[i];
		const bool atB = r.b.count == 0 && r.b.join;
		if (!atB && !(r.a.count == 0 && r.a.join)) continue;
		const Vector2 at = atB ? r.b.at : r.a.at, to = atB ? r.a.at : r.b.at;
		Vector2 along = to - at;
		along.Normalize();
		Vector2 out = along * 100;
		for (const Road &o : m_roads)
		{
			if (o.kind == r.kind || o.shape != Road::STRIP) continue;
			const float half = o.width / 2;
			if (at.X < std::min(o.a.at.X, o.b.at.X) - half || at.Y < std::min(o.a.at.Y, o.b.at.Y) - half || at.X > std::max(o.a.at.X, o.b.at.X) + half || at.Y > std::max(o.a.at.Y, o.b.at.Y) + half) continue;
			if (!(Vector3::Distance(LineSegClass(flat(o.a.at), flat(o.b.at)).Find_Point_Closest_To(flat(at)), flat(at)) < o.width * 0.55f)) continue;
			out = o.b.at - o.a.at;
			out.Rotate(side(out, along) == 1 ? PI / 2 : -PI / 2);
			break;
		}
		// the end of the road is cut along the other one
		const Vector2 across = left(along);
		const LineSegClass cut(flat(at), flat(left(out)) + flat(at));
		RoadEnd &end = atB ? r.b : r.a;
		Vector2 high = r.a.top, low = r.a.bottom, p;
		if (meet(cut, LineSegClass(flat(at + across * r.width * r.part / 2), flat(to + across * r.width * r.part / 2)), p)) high = (atB ? end.bottom : end.top) = p;
		if (meet(cut, LineSegClass(flat(at - across * r.width * r.part / 2), flat(to - across * r.width * r.part / 2)), p)) low = (atB ? end.top : end.bottom) = p;
		const float wider = (low - high).Length() / (r.width * r.part);
		if (!addPiece(r, Road::FADE, at, at + out)) return;
		m_roads.back().part = r.width * wider;
	}
}

}
