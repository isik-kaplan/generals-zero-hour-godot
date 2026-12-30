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

// Coldwake: lines in the world. Derived from EA's line3d.cpp and segline.cpp.
#include "models/line.h"
#include "WW3D2/texture.h"

namespace models
{
Thread::Thread(const Vector3 &from, const Vector3 &to, float width, const Vector4 &color) : color(color), width(width) { put(from, to); }

void Thread::put(const Vector3 &from, const Vector3 &to)
{
	m_length = (to - from).Length();
	Matrix3D place(true);
	place.Obj_Look_At(from, to, 0.0f);
	Set_Transform(place);
}

Beam::Beam(TextureClass *texture) { REF_PTR_SET(m_texture, texture); }
Beam::Beam(const Beam &from) : RenderObjClass(from), points(from.points), color(from.color), width(from.width), repeats(from.repeats), speed(from.speed) { REF_PTR_SET(m_texture, from.m_texture); }
Beam::~Beam() { REF_PTR_RELEASE(m_texture); }
}
