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

// Coldwake: the eye of the player: where it stands, what it sees, and where a place in the world is on the screen. Cut down from EA's camera.h.
#pragma once

#include "WWLib/refcount.h"
#include "WWMath/frustum.h"
#include "WWMath/matrix3d.h"
#include "WWMath/matrix4.h"
#include "WWMath/vector2.h"

class SphereClass;

struct ViewportClass { Vector2 Min{0, 0}, Max{1, 1}; }; // a part of the screen, for View

class CameraClass : public RefCountClass
{
public:
	enum ProjectionResType { INSIDE_FRUSTUM, OUTSIDE_FRUSTUM, OUTSIDE_NEAR_CLIP, OUTSIDE_FAR_CLIP };

	CameraClass();
	void Set_Transform(const Matrix3D &m) { m_place = m; m_known = false; }
	const Matrix3D &Get_Transform() const { return m_place; }
	Vector3 Get_Position() const { return m_place.Get_Translation(); }
	Vector3 Get_Forward_Dir() const { return -m_place.Get_Z_Vector(); }

	void Set_Clip_Planes(float closest, float farthest) { m_closest = closest; m_farthest = farthest; m_known = false; }
	float Get_Depth() const { return m_farthest; }
	void Set_View_Plane(const Vector2 &low, const Vector2 &high) { m_low = low; m_high = high; m_known = false; } // what is seen at a distance of 1
	void Get_View_Plane(Vector2 &low, Vector2 &high) const { low = m_low; high = m_high; }
	void Set_Viewport(const Vector2 &low, const Vector2 &high) { m_screenLow = low; m_screenHigh = high; } // the part of the screen it fills, 0 to 1
	void Get_Viewport(Vector2 &low, Vector2 &high) const { low = m_screenLow; high = m_screenHigh; }

	ProjectionResType Project(Vector3 &to, const Vector3 &place) const; // -1 to 1; 0, 0, 0 for what is behind
	void Un_Project(Vector3 &to, const Vector2 &at) const; // -1 to 1, to a distance of 1
	void Device_To_View_Space(const Vector2 &pixel, Vector3 *to) const;
	bool Cull_Sphere(const SphereClass &sphere) const; // true: not seen

private:
	void know() const;

	Matrix3D m_place{true};
	Vector2 m_low, m_high, m_screenLow{0, 0}, m_screenHigh{1, 1};
	float m_closest = 1.0f, m_farthest = 1000.0f;
	mutable bool m_known = false; // what follows is right
	mutable FrustumClass m_sides;
	mutable Matrix4x4 m_flat;
	mutable Matrix3D m_back;
};
