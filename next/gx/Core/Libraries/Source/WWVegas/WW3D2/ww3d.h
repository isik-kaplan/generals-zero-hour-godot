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

// Coldwake: the clock of the picture; animations and moving textures go by it. Cut down from EA's ww3d.h and ww3d.cpp.
#pragma once

#include "WWLib/WWCommon.h"

class WW3D
{
public:
	enum MultiSampleModeEnum { MULTISAMPLE_MODE_NONE = 0, MULTISAMPLE_MODE_2X = 2, MULTISAMPLE_MODE_4X = 4, MULTISAMPLE_MODE_8X = 8 };

	static void Update_Logic_Frame_Time(float milliseconds) { s_step = milliseconds; s_part += milliseconds; } // the game went on by this, perhaps less than a full step
	static void Sync(int steps) // a new picture; steps: how many the game has done since the last one
	{
		s_steps = steps;
		s_before = s_now;
		if (!steps) return;
		const unsigned int whole = (unsigned int)s_part;
		s_part -= whole;
		s_now += whole;
	}
	static int Get_Sync_Steps() { return s_steps; }
	// in milliseconds
	static unsigned int Get_Sync_Time() { return s_now; }
	static unsigned int Get_Previous_Sync_Time() { return s_before; }
	static unsigned int Get_Sync_Frame_Time() { return s_now - s_before; } // 0 between two steps
	static unsigned int Get_Logic_Time_Milliseconds() { return s_now + (unsigned int)s_part; }
	static float Get_Logic_Frame_Time_Seconds() { return s_step * 0.001f; }

	// The texture detail that the player chose, 0 is the best.
	static void Set_Texture_Reduction(int value) { s_reduction = value; }
	static int Get_Texture_Reduction() { return s_reduction; }

private:
	static inline float s_step = 1000.0f / WWSyncPerSecond, s_part = 0.0f;
	static inline unsigned int s_now = 0, s_before = 0;
	static inline int s_reduction = 0, s_steps = 0;
};
