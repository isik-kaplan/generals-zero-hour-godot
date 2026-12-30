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

// Coldwake: the bridges of a map, each bent from the parts of one model. Derived from EA's W3DBridgeBuffer.
#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Module/BodyModule.h"
#include "WWLib/ref_ptr.h"
#include "WWMath/matrix3d.h"
#include "WWMath/vector3.h"
#include "models/mesh.h"
#include <vector>

class BridgeInfo;
class TerrainLogic;
struct BridgePoint { float x, y, z, u, v; unsigned light; };

namespace models
{

class Bridge
{
public:
	Bridge(const Vector3 &from, const Vector3 &to, const AsciiString &kind) : m_from(from), m_to(to), m_kind(kind) {}
	bool load(BodyDamageType damage); // false: there is no such model
	void describe(BridgeInfo &info) const; // the rules know a bridge only by this
	void build(std::vector<BridgePoint> &points, std::vector<unsigned short> &corners) const;
	const AsciiString &texture() const { return m_texture; } // in small letters

	BodyDamageType damage = BODY_PRISTINE; // as it is shown

private:
	enum { LEFT, SPAN, RIGHT, PARTS };
	struct Part
	{
		RefCountPtr<MeshClass> mesh;
		Matrix3D place{true};
		float first = 0, last = 0; // its extent along the bridge
	};
	struct Way { Vector3 along, across, up; };
	bool add(const Part &part, float offset, const Way &way, std::vector<BridgePoint> &points, std::vector<unsigned short> &corners) const;

	Vector3 m_from, m_to;
	AsciiString m_kind, m_texture;
	Part m_parts[PARTS];
	bool m_stretched = true; // one piece, not as many spans as fit
	float m_low = 0, m_high = 0; // its extent to the sides
	float m_length = 1, m_scale = 1;
};

class Bridges
{
public:
	void load(TerrainLogic *logic); // from the objects of the map; tells the rules about each
	void clear() { m_bridges.clear(); }
	std::vector<Bridge> &all() { return m_bridges; }

private:
	std::vector<Bridge> m_bridges;
};
extern Bridges theBridges;

}
