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

// Coldwake: a picture for models or the screen. Either a file, which Godot's side loads by its name, or pixels that the engine paints.
// Replaces EA's TextureClass, SurfaceClass, the filters and the formats.
#pragma once

#include "WWLib/always.h"
#include "WWLib/bittype.h"
#include "WWLib/refcount.h"
#include "WWLib/wwstring.h"
#include <cstring>
#include <vector>

class TextureClass : public RefCountClass
{
public:
	enum Format { FROM_FILE, ARGB, XRGB, INK }; // blue first; INK: one byte, the upper half how solid, the lower half how bright

	explicit TextureClass(const char *file) : m_name(file) {}
	TextureClass(int width, int height, Format format);

	const StringClass &Get_Texture_Name() const { return m_name; }
	Format format() const { return m_format; }
	int width() const { return m_width; }
	int height() const { return m_height; }
	int pitch() const { return m_width * (m_format == INK ? 1 : 4); }
	unsigned id() const { return m_id; }           // another one for every painted picture, 0 for a file
	unsigned version() const { return m_version; } // goes up with every change

	uint8 *pixels() { return m_pixels.data(); } // whoever paints says so afterwards
	const uint8 *pixels() const { return m_pixels.data(); }
	void changed() { ++m_version; }
	void clear();
	void set(int x, int y, uint32 argb) { if (x >= 0 && y >= 0 && x < m_width && y < m_height) memcpy(&m_pixels[((size_t)y * m_width + x) * 4], &argb, 4); } // not for INK

private:
	StringClass m_name;
	Format m_format = FROM_FILE;
	int m_width = 0, m_height = 0;
	unsigned m_id = 0, m_version = 0;
	std::vector<uint8> m_pixels;
};
