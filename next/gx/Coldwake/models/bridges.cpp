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

// Coldwake: the bridges of a map. Derived from EA's W3DBridgeBuffer.cpp; the arithmetic is the same, as the rules use the width and the corners.
#include "models/bridges.h"
#include "Common/GlobalData.h"
#include "Common/MapObject.h"
#include "GameClient/TerrainRoads.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "models/mesh_model.h"
#include "models/store.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string>

namespace models
{

Bridges theBridges;

enum { MOST_BRIDGES = 200, MOST_POINTS = 12000, MOST_CORNERS = 2 * MOST_POINTS }; // the rules get no bridge beyond the first number

bool Bridge::load(BodyDamageType state)
{
	for (Part &part : m_parts) part = Part();
	m_texture.clear();
	TerrainRoadType *kind = TheTerrainRoads->findBridge(m_kind);
	if (!kind) return false;
	AsciiString model;
	switch (state)
	{
		case BODY_PRISTINE: m_texture = kind->getTexture(); model = kind->getBridgeModel(); break;
		case BODY_DAMAGED: m_texture = kind->getTextureDamaged(); model = kind->getBridgeModelNameDamaged(); break;
		case BODY_REALLYDAMAGED: m_texture = kind->getTextureReallyDamaged(); model = kind->getBridgeModelNameReallyDamaged(); break;
		case BODY_RUBBLE: m_texture = kind->getTextureBroken(); model = kind->getBridgeModelNameBroken(); break;
		default: return false;
	}
	m_texture.toLower();

	WW3DAssetManager *store = WW3DAssetManager::Get_Instance();
	const auto whole = RefCountPtr<RenderObjClass>::Create_No_Add_Ref(store->Create_Render_Obj(model.str()));
	if (!whole) return false;
	std::string names[PARTS] = {".BRIDGE_LEFT", ".BRIDGE_SPAN", ".BRIDGE_RIGHT"};
	for (std::string &name : names) name = model.str() + name;
	for (int i = 0; i < whole->Get_Num_Sub_Objects(); ++i)
	{
		const auto one = RefCountPtr<RenderObjClass>::Create_No_Add_Ref(whole->Get_Sub_Object(i));
		for (int k = 0; k < PARTS; ++k)
			if (strnicmp(names[k].c_str(), one->Get_Name(), names[k].size()) == 0) { m_parts[k].place = one->Get_Transform(); names[k] = one->Get_Name(); }
	}
	for (int k = 0; k < PARTS; ++k)
	{
		const auto one = RefCountPtr<RenderObjClass>::Create_No_Add_Ref(store->Create_Render_Obj(names[k].c_str()));
		if (one && one->Class_ID() == RenderObjClass::CLASSID_MESH) m_parts[k].mesh = static_cast<MeshClass *>(one.Peek());
	}
	Part &left = m_parts[LEFT], &span = m_parts[SPAN], &right = m_parts[RIGHT];
	if (!left.mesh) return false;

	m_scale = kind->getBridgeScale();
	m_stretched = !span.mesh || !right.mesh;
	m_low = FLT_MAX; m_high = -FLT_MAX;
	for (Part &part : m_parts)
	{
		if (m_stretched && &part != &left) { part.first = part.last = left.last; continue; }
		part.first = FLT_MAX; part.last = -FLT_MAX;
		MeshModelClass *mesh = part.mesh->Peek_Model();
		for (int i = 0; i < mesh->Get_Vertex_Count(); ++i)
		{
			Vector3 at;
			Matrix3D::Transform_Vector(part.place, mesh->Get_Vertex_Array()[i], &at);
			if (part.first > at.X) part.first = at.X;
			if (at.X > part.last) part.last = at.X;
			if (&part != &left) continue; // all parts are equally wide
			if (m_low > at.Y) m_low = at.Y;
			if (at.Y > m_high) m_high = at.Y;
		}
	}
	m_length = std::max(right.last - left.first, 1.0f);
	const float error = 0.05f * m_length;
	if (left.last > span.first + error || right.first < span.last - error) m_stretched = true; // the parts do not meet
	return true;
}

void Bridge::describe(BridgeInfo &info) const
{
	info.from.set(m_from.X, m_from.Y, m_from.Z);
	info.to.set(m_to.X, m_to.Y, m_to.Z);
	info.bridgeWidth = (m_high - m_low) * m_scale;
	const Vector3 along = m_to - m_from;
	Vector3 across(-along.Y, along.X, 0);
	across.Normalize();
	const auto corner = [&](Coord3D &out, const Vector3 &end, float side)
	{
		out.x = end.X + across.X * side * m_scale;
		out.y = end.Y + across.Y * side * m_scale;
		out.z = end.Z + across.Z * side * m_scale;
	};
	corner(info.fromLeft, m_from, m_high); corner(info.fromRight, m_from, m_low);
	corner(info.toLeft, m_to, m_high); corner(info.toRight, m_to, m_low);
}

// False: nothing was added, and nothing more is to be.
bool Bridge::add(const Part &part, float offset, const Way &way, std::vector<BridgePoint> &points, std::vector<unsigned short> &corners) const
{
	if (!part.mesh) return false;
	MeshModelClass *mesh = part.mesh->Peek_Model();
	const int count = mesh->Get_Vertex_Count(), triangles = mesh->Get_Polygon_Count(), first = (int)points.size();
	const Vector3 *at = mesh->Get_Vertex_Array(), *normals = mesh->Get_Vertex_Normal_Array();
	const Vector2 *uvs = mesh->Get_UV_Array_By_Index(0);
	if (!count || !triangles || !normals || !uvs || first + count + 2 >= MOST_POINTS || (int)corners.size() + 3 * triangles + 6 >= MOST_CORNERS) return false;

	Vector3 light[MAX_GLOBAL_LIGHTS];
	for (int i = 0; i < TheGlobalData->m_numGlobalLights; ++i)
	{
		const Coord3D &from = TheGlobalData->m_terrainLightPos[i];
		light[i].Set(-from.x, -from.y, -from.z);
		light[i].Normalize();
	}
	for (int i = 0; i < count; ++i)
	{
		Vector3 own, normal;
		Matrix3D::Transform_Vector(part.place, at[i], &own);
		const Vector3 place = (own.X + offset) * way.along + own.Y * way.across + own.Z * way.up + m_from;
		Matrix3D::Rotate_Vector(part.place, normals[i], &normal);
		normal = normal.X * way.along + normal.Y * way.across + normal.Z * way.up;
		normal.Normalize();
		points.push_back({place.X, place.Y, place.Z, uvs[i].U, uvs[i].V, TheTerrainRenderObject->lightAt(place.Z, light, normal)});
	}
	for (int i = 0; i < triangles; ++i)
	{
		const TriIndex &t = mesh->Get_Polygon_Array()[i];
		for (int k : {(int)t.I, (int)t.J, (int)t.K}) corners.push_back((unsigned short)(first + k));
	}
	return true;
}

void Bridge::build(std::vector<BridgePoint> &points, std::vector<unsigned short> &corners) const
{
	Way way;
	way.along = m_to - m_from;
	if (way.along.Length2() < 1.0f) way.along.Normalize();
	way.across.Set(-way.along.Y, way.along.X, 0);
	way.across.Normalize();
	way.across *= m_scale;
	const float wanted = way.along.Length(), rise = (m_to.Z - m_from.Z) / wanted;
	way.up.Set(-rise, 0, (float)std::sqrt(1.0 - rise * rise)); // leans back as the bridge climbs
	way.up *= m_scale;

	const Part &left = m_parts[LEFT], &span = m_parts[SPAN], &right = m_parts[RIGHT];
	const float each = right.first - left.last;
	int spans = 1;
	if (!m_stretched && each > 0) spans = std::max<int>(REAL_TO_INT_FLOOR((wanted - (m_length - each) + each / 2) / each), 0);
	way.along /= m_length + (spans - 1) * each;
	const float offset = -left.first;
	if (!add(left, offset, way, points, corners) || !span.mesh) return;
	for (int i = 0; i < spans; ++i) if (!add(span, offset + i * each, way, points, corners)) return;
	add(right, offset + (spans - 1) * each, way, points, corners);
}

void Bridges::load(TerrainLogic *logic)
{
	clear();
	for (MapObject *one = MapObject::getFirstMapObject(); one; one = one->getNext())
	{
		if (!one->getFlag(FLAG_BRIDGE_POINT1)) continue;
		MapObject *other = one->getNext();
		if (!other) break;
		if (!other->getFlag(FLAG_BRIDGE_POINT2)) continue;
		Vector3 ends[2];
		for (int i = 0; i < 2; ++i)
		{
			const Coord3D &at = *(i ? other : one)->getLocation();
			ends[i].Set(at.x, at.y, 0);
			ends[i].Z = TheTerrainRenderObject->getHeightMapHeight(at.x, at.y, nullptr) + 0.25f;
		}
		Bridge bridge(ends[0], ends[1], one->getName());
		if (m_bridges.size() < MOST_BRIDGES && bridge.load(BODY_PRISTINE))
		{
			if (logic)
			{
				BridgeInfo info;
				bridge.describe(info);
				info.bridgeIndex = (Int)m_bridges.size();
				logic->addBridgeToLogic(&info, one->getProperties(), one->getName());
			}
			m_bridges.push_back(bridge);
		}
		one = other;
	}
	if (logic) logic->updateBridgeDamageStates();
}

}
