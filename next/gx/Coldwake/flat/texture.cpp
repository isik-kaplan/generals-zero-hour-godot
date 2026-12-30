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

// Coldwake: a picture for models or the screen.
#include "flat/texture.h"
#include <algorithm>

TextureClass::TextureClass(int width, int height, Format format) : m_format(format), m_width(width), m_height(height)
{
	static unsigned s_last;
	m_id = ++s_last;
	m_pixels.resize((size_t)pitch() * height);
}

void TextureClass::clear()
{
	std::fill(m_pixels.begin(), m_pixels.end(), (uint8)0);
	changed();
}
