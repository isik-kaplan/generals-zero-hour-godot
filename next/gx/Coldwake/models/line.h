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

// Coldwake: lines in the world. A Thread goes straight from one place to another and has one color: ropes, tracers. A Beam goes through
// several places, with a texture that adds light: lasers, streams of water and acid. Godot's side draws them. Derived from EA's line3d and segline.
#pragma once

#include "WW3D2/rendobj.h"
#include "WWMath/vector3.h"
#include "WWMath/vector4.h"
#include <vector>

namespace models
{
class Thread : public RenderObjClass
{
public:
	Vector4 color; // the last is how solid it is
	float width;

	Thread(const Vector3 &from, const Vector3 &to, float width, const Vector4 &color);
	void put(const Vector3 &from, const Vector3 &to);
	float length() const { return m_length; }

	virtual RenderObjClass *Clone() const override { return new Thread(*this); }
	virtual int Class_ID() const override { return CLASSID_LINE3D; }

private:
	float m_length = 0.0f; // along the x axis of its transform
};

class Beam : public RenderObjClass
{
public:
	std::vector<Vector3> points;
	Vector3 color{1.0f, 1.0f, 1.0f};
	float width = 0.0f;
	float repeats = 0.0f; // of the texture between two points; 0: the same row of it everywhere
	float speed = 0.0f;   // of the texture along the line, in a second

	explicit Beam(TextureClass *texture);
	Beam(const Beam &from);
	Beam &operator=(const Beam &) = delete;
	virtual ~Beam() override;
	TextureClass *texture() const { return m_texture; }

	virtual RenderObjClass *Clone() const override { return new Beam(*this); }
	virtual int Class_ID() const override { return CLASSID_SEGLINE; }

private:
	TextureClass *m_texture = nullptr;
};
}
