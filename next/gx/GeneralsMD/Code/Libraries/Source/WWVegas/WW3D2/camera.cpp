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

// Coldwake: the eye of the player. Derived from EA's camera.cpp.
#include "camera.h"
#include "flat/shapes.h"
#include "WWMath/colmath.h"
#include "WWMath/sphere.h"
#include <cmath>

CameraClass::CameraClass()
{
	const float wide = tan(DEG_TO_RADF(50.0f) / 2.0f), high = (1.0f / (4.0f / 3.0f)) * wide;
	m_low.Set(-wide, -high); m_high.Set(wide, high);
}

void CameraClass::know() const
{
	if (m_known) return;
	m_known = true;
	m_sides.Init(m_place, m_low, m_high, -m_closest, -m_farthest);
	m_place.Get_Inverse(m_back);
	m_flat.Init_Perspective(m_low.X * m_closest, m_high.X * m_closest, m_low.Y * m_closest, m_high.Y * m_closest, m_closest, m_farthest);
}

CameraClass::ProjectionResType CameraClass::Project(Vector3 &to, const Vector3 &place) const
{
	know();
	Vector3 seen;
	Matrix3D::Transform_Vector(m_back, place, &seen);
	if (seen.Z > -m_closest) { to.Set(0, 0, 0); return OUTSIDE_NEAR_CLIP; }
	const Vector4 at = m_flat * seen;
	const float by = 1.0f / at.W;
	to.X = at.X * by; to.Y = at.Y * by; to.Z = at.Z * by;
	if (to.Z > 1.0f) return OUTSIDE_FAR_CLIP;
	return to.X < -1.0f || to.X > 1.0f || to.Y < -1.0f || to.Y > 1.0f ? OUTSIDE_FRUSTUM : INSIDE_FRUSTUM;
}

void CameraClass::Un_Project(Vector3 &to, const Vector2 &at) const
{
	const float wide = m_high.X - m_low.X, high = m_high.Y - m_low.Y;
	const Vector3 point(m_low.X + wide * (at.X + 1.0f) * 0.5f, m_low.Y + high * (at.Y + 1.0f) * 0.5f, -1.0f);
	Matrix3D::Transform_Vector(m_place, point, &to);
}

void CameraClass::Device_To_View_Space(const Vector2 &pixel, Vector3 *to) const
{
	const Vector2 at(pixel.X / (float)flat::screenWidth, pixel.Y / (float)flat::screenHeight);
	to->X = m_low.X + (at.X - m_screenLow.X) * (m_high.X - m_low.X) / (m_screenHigh.X - m_screenLow.X);
	to->Y = m_high.Y - (at.Y - m_screenLow.Y) * (m_high.Y - m_low.Y) / (m_screenHigh.Y - m_screenLow.Y);
	to->Z = -1.0f;
}

bool CameraClass::Cull_Sphere(const SphereClass &sphere) const
{
	know();
	return CollisionMath::Overlap_Test(m_sides, sphere) == CollisionMath::OUTSIDE;
}
