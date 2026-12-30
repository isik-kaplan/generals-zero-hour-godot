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
// Coldwake: a box in a model. Derived from EA's boxrobj.cpp.
#include "models/box.h"
#include "WW3D2/coltest.h"
#include "WWMath/obbox.h"
#include "WWMath/sphere.h"

BoxPart::BoxPart(const W3dBoxStruct &file) : m_turns((file.Attributes & W3D_BOX_ATTRIBUTE_ORIENTED) != 0), center(file.Center.X, file.Center.Y, file.Center.Z), extent(file.Extent.X, file.Extent.Y, file.Extent.Z)
{
	memcpy(m_name, file.Name, sizeof file.Name);
	m_name[sizeof file.Name] = 0;
	Set_Collision_Type((file.Attributes & W3D_BOX_ATTRIBUTE_COLLISION_TYPE_MASK) >> W3D_BOX_ATTRIBUTE_COLLISION_TYPE_SHIFT << 1);
}

bool BoxPart::Cast_Ray(RayCollisionTestClass &ray)
{
	if (!(Get_Collision_Type() & ray.CollisionType) || Is_Animation_Hidden() || ray.Result->StartBad) return false;
	bool hit;
	if (m_turns)
	{
		OBBoxClass box;
		Matrix3D::Transform_Vector(Transform, center, &box.Center);
		box.Extent = extent;
		box.Basis.Set(Transform);
		hit = CollisionMath::Collide(ray.Ray, box, ray.Result);
	}
	else hit = CollisionMath::Collide(ray.Ray, AABoxClass(Transform.Get_Translation() + center, extent), ray.Result);
	if (hit) ray.CollidedRenderObj = this;
	return hit;
}

void BoxPart::Get_Obj_Space_Bounding_Sphere(SphereClass &sphere) const { sphere.Init(center, extent.Length()); }
