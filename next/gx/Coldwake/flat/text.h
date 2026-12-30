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

// Coldwake: a text of one or more lines on the screen. Its letters are painted once, next to each other in one or more pictures.
// Replaces EA's Render2DSentenceClass and puts every letter where that did.
#pragma once

#include "Lib/BaseType.h"
#include "WWLib/always.h"
#include "WWLib/bittype.h"
#include "WWMath/rect.h"
#include <vector>

class TextureClass;

namespace flat
{
class Font;

class Text
{
public:
	float wrap = 0.0f;     // a line gets no wider; 0: only the text itself begins new lines
	bool centered = false; // each line, when there can be several
	bool cutWords = false; // a word that is too long for a line goes on in the next one
	bool hotKeys = false;  // the letter after a & is left out, somebody else draws it

	~Text();
	Font *font() const { return m_font; }
	void setFont(Font *font);
	ICoord2D measure(const WideChar *text) { return flow(text, false, nullptr); }
	void build(const WideChar *text, ICoord2D *hotKey = nullptr); // says where the letter that was left out belongs
	void clear();
	bool empty() const { return m_parts.empty(); }
	struct Shadow { int x, y; uint32 color; };
	void draw(int x, int y, uint32 color, const RectClass *window = nullptr, const Shadow *shadow = nullptr) const;

private:
	struct Part { TextureClass *page; int x, y, u, v, width; }; // letters in one row of a picture, and where they go
	ICoord2D flow(const WideChar *text, bool paint, ICoord2D *hotKey);
	void center(const WideChar *text, ICoord2D *hotKey);
	bool isHotKey(const WideChar *text) const { return hotKeys && text[0] == L'&' && text[1] > L' '; }
	void startPage(const WideChar *rest);
	void nextRow(const WideChar *rest, int from);
	void paint(WideChar letter);
	void keep(int x, int y);

	Font *m_font = nullptr;
	std::vector<TextureClass *> m_pages;
	std::vector<Part> m_parts;
	int m_size = 0;                      // of the last page
	int m_pen = 0, m_start = 0, m_row = 0; // in it: where the next letter goes, where the part begins, the top of the row
};
}
