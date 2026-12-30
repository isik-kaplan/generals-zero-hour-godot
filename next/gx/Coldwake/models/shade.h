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

// Coldwake: how a part of a model is put on the picture. Replaces EA's ShaderClass and keeps its numbers, which are those of the files.
#pragma once

#include "WWLib/always.h"
#include <cstring>

struct W3dShaderStruct;

namespace models
{
struct Shade
{
	enum Source { NO_SOURCE, SOURCE, SOURCE_BY_ALPHA, SOURCE_BY_INVERSE_ALPHA };
	enum Under { COVERS, ADDS, BY_COLOR, BY_INVERSE_COLOR, BY_ALPHA, BY_INVERSE_ALPHA }; // what is left of the picture below
	enum { MASK_ONLY = 1, MASK_TIMES = 2 };                                               // of detailAlpha

	uint8 depthTest = 0, depthWrite = 0, source = 0, under = 0, gradient = 0, secondGradient = 0;
	uint8 textured = 0, alphaTest = 0, twoSided = 1, detailColor = 0, detailAlpha = 0, spare = 0;

	Shade() {}
	explicit Shade(const W3dShaderStruct &file);
	bool operator==(const Shade &s) const { return memcmp(this, &s, sizeof s) == 0; }
};
}
