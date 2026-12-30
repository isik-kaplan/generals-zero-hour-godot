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

// Coldwake: a text of one or more lines on the screen. Derived from EA's render2dsentence.cpp.
#include "flat/text.h"
#include "flat/font.h"
#include "flat/shapes.h"
#include "flat/texture.h"
#include <algorithm>
#include <climits>
#include <cwchar>

namespace flat
{
static const int MARGIN = 2; // left of the letters in a picture

Text::~Text() { clear(); REF_PTR_RELEASE(m_font); }

void Text::setFont(Font *font) { clear(); REF_PTR_SET(m_font, font); }

void Text::clear()
{
	m_parts.clear();
	for (TextureClass *page : m_pages) page->Release_Ref();
	m_pages.clear();
}

void Text::build(const WideChar *text, ICoord2D *hotKey)
{
	clear();
	if (!text || !*text || !m_font) return;
	if (centered && (wrap > 0 || wcschr(text, L'\n'))) center(text, hotKey); else flow(text, true, hotKey);
	for (TextureClass *page : m_pages) page->changed();
}

// The size of a picture that takes the rest of the text with the least memory, 64 to 256, or more when one letter needs it.
void Text::startPage(const WideChar *rest)
{
	const int height = m_font->height();
	int all = 0, widest = 0;
	for (; *rest; ++rest) { all += m_font->advance(*rest); widest = std::max(widest, m_font->width(*rest)); }
	const int least = std::max(widest + MARGIN + 1, height + 1);
	int size = 64;
	while (size < 2048 && size < least) size *= 2;
	m_size = size;
	for (int memory = INT_MAX; size <= 256; size *= 2)
	{
		const int rows = size / (height + 1), needed = rows ? std::max(1, (all / size + 1) / rows) * size * size : INT_MAX;
		if (needed < memory) { memory = needed; m_size = size; }
	}
	m_pages.push_back(NEW_REF(TextureClass, (m_size, m_size, TextureClass::INK)));
	m_pen = m_start = m_row = 0;
}

void Text::nextRow(const WideChar *rest, int from)
{
	m_start = m_pen = from;
	m_row += m_font->height();
	if (m_row + m_font->height() >= m_size) startPage(rest);
}

void Text::paint(WideChar letter)
{
	if (m_pen + m_font->width(letter) >= m_size || m_row + m_font->height() >= m_size) return; // larger than any picture
	m_font->draw(letter, m_pages.back()->pixels() + (size_t)m_row * m_size + m_pen, m_size);
}

void Text::keep(int x, int y) { if (m_pen > m_start) m_parts.push_back({m_pages.back(), x, y, m_start, m_row, m_pen - m_start}); }

// Lines from the left. Only measured when paint is not set.
ICoord2D Text::flow(const WideChar *text, bool painting, ICoord2D *hotKey)
{
	const int height = m_font ? m_font->height() : 0;
	int x = 0, y = 0, widest = 0;
	bool wrapped = false;
	if (hotKey) *hotKey = {0, 0};
	if (!m_font) return {0, 0};
	if (painting) startPage(text);
	m_pen = m_start = MARGIN;
	for (;;)
	{
		const WideChar *rest = text;
		const bool key = isHotKey(text);
		if (key)
		{
			if (hotKey) *hotKey = {wrapped ? 0 : x + m_pen - m_start, y};
			rest = ++text;
		}
		const WideChar c = *text++;
		const int advance = m_font->advance(c);
		const bool rowEnds = painting && m_pen + m_font->width(c) >= m_size;
		const bool tooLong = cutWords && wrap != 0 && x + m_pen - m_start + advance >= wrap;
		if (rowEnds || tooLong || c == L' ' || c == L'\n' || c == 0)
		{
			if (painting) keep(x, y);
			x += m_pen - m_start;
			widest = std::max(widest, x);
			m_start = m_pen;
			bool newLine = c == L'\n' || (tooLong && c != L' ');
			if (c == 0) break;
			if (c == L' ' && wrap > 0) // does the next word fit?
			{
				int word = advance;
				for (const WideChar *w = text; *w > L' '; ++w)
				{
					if (hotKeys && *w == L'&' && w[1]) ++w; // also before a space, as in EA's game
					word += m_font->advance(*w);
				}
				if (x + word >= wrap) newLine = wrapped = true;
			}
			if (newLine) { x = 0; y += height; }
			if (rowEnds) nextRow(rest, MARGIN);
		}
		if (c == L'\n') continue;
		if (painting && !key) paint(c);
		m_pen += advance;
	}
	return {widest + m_font->overlap(), y + height};
}

void Text::center(const WideChar *text, ICoord2D *hotKey)
{
	ICoord2D key = {0, 0}, inFlow;
	const int all = flow(text, false, &inFlow).x;
	int x = 0, y = 0;
	startPage(text);
	for (bool end = false; !end; y += m_font->height())
	{
		// How many letters go into this line, and how wide is it? EA counts a space twice, and so must we.
		const WideChar *next = text;
		int word = 0, line = 0, letters = 0, inWord = 0;
		bool keyHere = false;
		for (;;)
		{
			int last = 0;
			while (*next > L' ')
			{
				if (hotKeys && *next == L'&')
				{
					if (word != 0 && next[-1] == L' ') line -= word;
					keyHere = true;
					if (next[1]) ++next;
				}
				last = m_font->advance(*next++);
				word += last;
				++inWord;
				if (cutWords && wrap > 0 && word >= wrap) break;
			}
			if (wrap > 0 && line + word >= wrap)
			{
				if (letters > 0) { --letters; break; }
				letters = inWord - 1; // one word that is too long
				line += word - last;
				end = *next == 0;
				break;
			}
			line += word;
			letters += inWord;
			if (*next == 0) { end = true; break; }
			++letters;
			if (*next != L' ') break;
			word = m_font->advance(*next++);
			inWord = 0;
			line += word;
		}
		x = std::max((all - line) / 2, 0);
		if (keyHere) key.x = x + inFlow.x;

		for (int i = 0; i <= letters; ++i)
		{
			const WideChar *rest = text;
			const bool isKey = isHotKey(text);
			if (isKey) rest = ++text;
			const WideChar c = *text++;
			int advance = m_font->advance(c);
			const bool rowEnds = m_pen + m_font->width(c) >= m_size;
			if (rowEnds || c == L' ' || c == L'\n' || c == 0)
			{
				keep(x, y);
				x += m_pen - m_start;
				m_start = m_pen;
				if (c == 0) end = true;
				if (c == 0 || c == L'\n') break;
				if (c == L' ') x += advance;
				if (rowEnds) nextRow(rest, 0);
			}
			if (c == L' ') continue;
			if (isKey) advance += m_font->overlap() + (c == L'M' ? 1 : 0); // the letter that comes here is bold
			else paint(c);
			m_pen += advance;
		}
	}
	keep(x, y - m_font->height()); // a last word that was too long; EA lost it
	if (hotKey) *hotKey = key;
}

void Text::draw(int x, int y, uint32 color, const RectClass *window, const Shadow *shadow) const
{
	const auto part = [&](const Part &p, int left, int top, uint32 tint)
	{
		const float scale = 1.0f / p.page->width();
		const int height = m_font->height();
		RectClass at((float)(left + p.x), (float)(top + p.y), (float)(left + p.x + p.width), (float)(top + p.y + height));
		RectClass uv(p.u * scale, p.v * scale, (p.u + p.width) * scale, (p.v + height) * scale);
		if (window) at = cut(at, *window, uv);
		if (at.Right > at.Left && at.Bottom > at.Top) quad({p.page}, at, uv, tint);
	};
	for (const TextureClass *page : m_pages)
	{
		if (shadow) for (const Part &p : m_parts) if (p.page == page) part(p, x + shadow->x, y + shadow->y, shadow->color);
		for (const Part &p : m_parts) if (p.page == page) part(p, x, y, color);
	}
}
}
