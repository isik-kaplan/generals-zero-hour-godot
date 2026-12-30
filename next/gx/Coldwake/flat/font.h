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

// Coldwake: a font of one size. It draws each letter once, with GDI on Windows and FreeType elsewhere, and keeps it. Replaces EA's FontCharsClass.
#pragma once

#include "WWLib/always.h"
#include "WWLib/bittype.h"
#include "WWLib/refcount.h"
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace flat
{
class Font : public RefCountClass
{
public:
	Font *others = nullptr; // has the letters from 256 on, if this one should not draw them itself
	Font *brands = nullptr; // has the signs of companies; the font library holds both

	Font();
	virtual ~Font() override;
	bool open(const char *name, int size, bool bold);
	bool is(const char *name, int size, bool bold) const;

	int height() const { return m_height; }
	int overlap() const { return m_overlap; } // so many columns of a letter reach into the next one
	int width(unsigned letter) { return find(letter).letter->width; }
	int advance(unsigned letter); // to the start of the next letter
	void draw(unsigned letter, uint8 *to, int pitch); // as TextureClass::INK, as many rows as this font is high
	bool has(unsigned letter) const;
	void forget(); // all letters drawn so far

private:
	struct Face; // what the computer has
	struct Letter { int at = 0, width = -1; };
	struct Found { Font *font; const Letter *letter; };
	Found find(unsigned letter);

	std::unique_ptr<Face> m_face;
	std::string m_name;
	int m_size = 0, m_height = 0, m_overlap = 0, m_overhang = 0;
	bool m_bold = false;
	Letter m_latin[256];
	std::unordered_map<unsigned, Letter> m_rest;
	std::vector<uint8> m_ink;
};
}
