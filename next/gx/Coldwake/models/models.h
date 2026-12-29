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

// Coldwake: 3D models. Replaces the inside of EA's W3D loader, skeletons, animations and models with detail levels, and gives exactly the same
// answers: the rules of the game ask models where a gun barrel is, so every place must be equal to the last bit on every computer. That is why
// the arithmetic keeps EA's order everywhere (derived from their WW3D2 library).
//
// A file is read into memory once and its pieces are looked at there. What never changes (points, bones' names and rest places, animations) exists once
// and is shared; a model on the map holds only its pose, what is hidden and what its owner sets.
//
// ZHE_OLD=models uses EA's code instead. ZHE_COMPARE=models lets both answer and ends the program at the first difference.
#pragma once

#include "WWLib/always.h"
#include <cstring>

namespace models
{
enum Mode { OURS, OLD, COMPARE };
extern const Mode mode;
[[noreturn]] void differs(const char *what, ...); // ZHE_COMPARE found a difference
void report();
enum { MESHES, RAYS, TREES, POSES, BONES, CLIPS, FRAMES, FIGURES, STATES, KINDS };
extern unsigned compared[KINDS]; // how many answers were compared, by kind: a comparison that never ran proves nothing

// One piece of a file: a number that says what it is, its length, and its content, which can be pieces again.
struct Piece
{
	uint32 id = 0, size = 0;
	const char *data = nullptr;
	// Too short: the rest stays as it is, and the answer is no.
	template<class T> bool read(T &out, uint32 at = 0) const { if (size < at || size - at < sizeof(T)) return false; memcpy(&out, data + at, sizeof(T)); return true; }
	uint32 count(uint32 each) const { return size / each; }
	class Pieces inside() const;
};

// Goes through the pieces: for (Pieces p = file.inside(); p.next();) use p.id ...
class Pieces : public Piece
{
	const char *m_next, *m_end;
public:
	Pieces(const char *from, uint32 bytes) : m_next(from), m_end(from + bytes) {}
	Pieces(const Pieces &) = delete;
	bool next()
	{
		if (m_end - m_next < 8) return false;
		memcpy(&id, m_next, 4); memcpy(&size, m_next + 4, 4);
		size &= 0x7fffffff; // the highest bit says that there are pieces in it
		data = m_next + 8;
		// Five files of the game (UISabotr_*) end in the middle of a piece.
		if (size > (uint32)(m_end - data)) size = (uint32)(m_end - data);
		m_next = data + size;
		return true;
	}
};

inline Pieces Piece::inside() const { return Pieces(data, size); }

inline bool sameBits(const void *a, const void *b, size_t bytes) { return memcmp(a, b, bytes) == 0; }
}
