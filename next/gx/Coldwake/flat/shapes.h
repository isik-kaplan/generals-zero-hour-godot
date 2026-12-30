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

// Coldwake: shapes on the screen, in pixels from its top left corner. They go to Godot's side at once, which puts together what looks alike.
// Replaces EA's Render2DClass.
#pragma once

#include "WWLib/always.h"
#include "WWLib/bittype.h"
#include "WWMath/rect.h"
#include "WWMath/vector2.h"

class TextureClass;

namespace flat
{
struct Paint
{
	const TextureClass *texture = nullptr;
	bool solid = false; // nothing behind it shows through
	bool gray = false;
};
struct Point { float x, y, u, v; uint32 color; };

extern int screenWidth, screenHeight; // as the program started
extern void (*draw)(const Paint &paint, const Point *points, int count, const int *corners, int cornerCount); // three corners make a triangle; null: there is no screen

void quad(const Paint &paint, const RectClass &at, const RectClass &uv, uint32 color, bool turned = false); // turned: uv has v from left to right and u from top to bottom
void triangle(const Paint &paint, const Point (&points)[3]);
void triangle(const Vector2 &a, const Vector2 &b, const Vector2 &c, uint32 color);
void rectangle(const RectClass &at, uint32 color);
void outline(const RectClass &at, float width, uint32 color);
void line(const Vector2 &from, const Vector2 &to, float width, uint32 color, uint32 endColor);
RectClass cut(const RectClass &at, const RectClass &window, RectClass &uv); // the part of a picture inside a window
}
