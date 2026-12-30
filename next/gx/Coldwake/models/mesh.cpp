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
// Coldwake: a part of a model where it stands. Derived from EA's mesh.cpp.
#include "models/mesh.h"
#include "w3d_file.h"
#include "WWMath/castres.h"
#include "WWMath/lineseg.h"
#include "WWMath/aabox.h"
#include "WWMath/sphere.h"

MeshClass::MeshClass(MeshModelClass *model) : m_model(model)
{
	Set_Collision_Type((model->attributes() & W3D_MESH_FLAG_COLLISION_TYPE_MASK) >> W3D_MESH_FLAG_COLLISION_TYPE_SHIFT << 1);
	Set_Hidden(model->attributes() & W3D_MESH_FLAG_HIDDEN);
	const int shaders = model->Has_Shader_Array(0) ? model->Get_Polygon_Count() : 1;
	for (int i = 0; i < shaders; ++i)
	{
		const models::Shade s = model->Has_Shader_Array(0) ? model->Get_Shader(i, 0) : model->Get_Single_Shader(0);
		m_clear |= (s.under != models::Shade::COVERS || s.source != models::Shade::SOURCE) && !s.alphaTest;
	}
}

MeshClass::MeshClass(const MeshClass &from) : RenderObjClass(from), m_model(from.m_model), m_clear(from.m_clear) { m_model->Add_Ref(); }
MeshClass::~MeshClass() { m_model->Release_Ref(); }
RenderObjClass *MeshClass::Clone() const { return NEW_REF(MeshClass, (*this)); }

void MeshClass::Make_Unique()
{
	if (m_model->Num_Refs() == 1) return;
	MeshModelClass *own = NEW_REF(MeshModelClass, (*m_model));
	m_model->Release_Ref();
	m_model = own;
}

void MeshClass::Scale(float by)
{
	if (by == 1.0f) return;
	Make_Unique();
	m_model->scale(by);
	m_bounded = false;
	if (RenderObjClass *whole = Get_Container()) whole->Update_Obj_Space_Bounding_Volumes();
}

bool MeshClass::Cast_Ray(const LineSegClass &ray, CastResultStruct &result)
{
	if (m_clear || !Is_Not_Hidden_At_All() || result.StartBad) return false;
	Matrix3D world = Get_Transform(), back;
	Vector3 at;
	if (m_model->Get_Flag(MeshModelClass::ALIGNED)) { world.Get_Translation(&at); world.Obj_Look_At(at, at - ray.Get_Dir(), 0.0f); }
	else if (m_model->Get_Flag(MeshModelClass::ORIENTED)) { world.Get_Translation(&at); world.Obj_Look_At(at, ray.Get_P0(), 0.0f); }
	world.Get_Inverse(back);
	return m_model->Cast_Ray(LineSegClass(ray, back), result);
}

void MeshClass::Update_Cached_Bounding_Volumes() const
{
	Get_Obj_Space_Bounding_Sphere(CachedBoundingSphere);
	Get_Transform().mulVector3(CachedBoundingSphere.Center);
	m_bounded = true;
}
