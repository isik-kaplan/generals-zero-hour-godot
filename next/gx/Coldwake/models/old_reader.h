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
// Coldwake: feeds a piece of a file to EA's loaders. They are needed for ZHE_OLD and ZHE_COMPARE, and for boxes, empty things and collections (aggregates).
#pragma once

#include "models/models.h"
#include "WWLib/chunkio.h"
#include "WWLib/RAMFILE.h"

namespace models
{
class OldReader : public RAMFileClass
{
public:
	ChunkLoadClass load;
	explicit OldReader(const Piece &piece) : RAMFileClass((void *)(piece.data - 8), (int)piece.size + 8), load(this) { Open(FileClass::READ); load.Open_Chunk(); }
};
}
