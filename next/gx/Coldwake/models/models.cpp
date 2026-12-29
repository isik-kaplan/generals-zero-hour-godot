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
// Coldwake: which code answers for 3D models, and what was compared.
#include "models/models.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace models
{
static bool named(const char *variable) { const char *v = getenv(variable); return v && strstr(v, "models"); }
const Mode mode = named("ZHE_OLD") ? OLD : named("ZHE_COMPARE") ? COMPARE : OURS;
unsigned compared[KINDS];

void report()
{
	fprintf(stderr, "ZHE_COMPARE=models, equal so far: %u meshes, %u rays, %u skeletons, %u poses with %u bones, %u animations, %u frames of a bone, %u models, %u states of units\n",
		compared[MESHES], compared[RAYS], compared[TREES], compared[POSES], compared[BONES], compared[CLIPS], compared[FRAMES], compared[FIGURES], compared[STATES]);
}

void differs(const char *what, ...)
{
	va_list args; va_start(args, what);
	char text[512]; vsnprintf(text, sizeof text, what, args);
	va_end(args);
	for (FILE *f : {stdout, stderr}) { fprintf(f, "ZHE_COMPARE=models: DIFFERENT: %s\n", text); fflush(f); }
	_Exit(9);
}

static struct AtEnd { ~AtEnd() { if (mode == COMPARE) report(); } } s_atEnd;
}
