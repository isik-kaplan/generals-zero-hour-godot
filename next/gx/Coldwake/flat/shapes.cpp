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

// Coldwake: shapes on the screen. Derived from EA's render2d.cpp.
#include "flat/shapes.h"
#include <algorithm>
#include <utility>

namespace flat
{
int screenWidth = 640, screenHeight = 480;
void (*draw)(const Paint &, const Point *, int, const int *, int);

static const int CORNERS[] = {0, 1, 2, 2, 1, 3};

void quad(const Paint &paint, const RectClass &at, const RectClass &uv, uint32 color, bool turned)
{
	Point points[] = {{at.Left, at.Top, uv.Left, uv.Top, color}, {at.Left, at.Bottom, uv.Left, uv.Bottom, color},
		{at.Right, at.Top, uv.Right, uv.Top, color}, {at.Right, at.Bottom, uv.Right, uv.Bottom, color}};
	if (turned) for (Point &p : points) std::swap(p.u, p.v);
	if (draw) draw(paint, points, 4, CORNERS, 6);
}

void triangle(const Paint &paint, const Point (&points)[3]) { if (draw) draw(paint, points, 3, CORNERS, 3); }

void triangle(const Vector2 &a, const Vector2 &b, const Vector2 &c, uint32 color)
{
	const Point points[] = {{a.X, a.Y, 0, 0, color}, {b.X, b.Y, 0, 0, color}, {c.X, c.Y, 0, 0, color}};
	triangle(Paint(), points);
}

void rectangle(const RectClass &at, uint32 color) { quad(Paint(), at, RectClass(0, 0, 1, 1), color); }

void line(const Vector2 &from, const Vector2 &to, float width, uint32 color, uint32 endColor)
{
	Vector2 side(from.Y - to.Y, to.X - from.X);
	side.Normalize();
	side *= width / 2;
	const Vector2 a = from - side, b = from + side, c = to - side, d = to + side;
	const Point points[] = {{a.X, a.Y, 0, 0, color}, {b.X, b.Y, 0, 1, color}, {c.X, c.Y, 1, 0, endColor}, {d.X, d.Y, 1, 1, endColor}};
	if (draw) draw(Paint(), points, 4, CORNERS, 6);
}

void outline(const RectClass &at, float width, uint32 color) // one pixel off here and there, so that the corners close
{
	line(Vector2(at.Left + 1, at.Bottom), Vector2(at.Left + 1, at.Top + 1), width, color, color);
	line(Vector2(at.Left, at.Top + 1), Vector2(at.Right - 1, at.Top + 1), width, color, color);
	line(Vector2(at.Right, at.Top), Vector2(at.Right, at.Bottom - 1), width, color, color);
	line(Vector2(at.Right, at.Bottom), Vector2(at.Left + 1, at.Bottom), width, color, color);
}

RectClass cut(const RectClass &at, const RectClass &window, RectClass &uv)
{
	if (at.Left >= window.Left && at.Right <= window.Right && at.Top >= window.Top && at.Bottom <= window.Bottom) return at;
	const RectClass in(std::max(window.Left, at.Left), std::max(window.Top, at.Top), std::min(window.Right, at.Right), std::min(window.Bottom, at.Bottom));
	const RectClass all = uv;
	uv.Left = all.Left + all.Width() * ((in.Left - at.Left) / at.Width());
	uv.Right = all.Left + all.Width() * ((in.Right - at.Left) / at.Width());
	uv.Top = all.Top + all.Height() * ((in.Top - at.Top) / at.Height());
	uv.Bottom = all.Top + all.Height() * ((in.Bottom - at.Top) / at.Height());
	return in;
}
}
