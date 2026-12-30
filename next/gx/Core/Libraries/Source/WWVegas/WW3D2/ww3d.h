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

/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : WW3D                                                         *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/ww3d.h                                 $*
 *                                                                                             *
 *                      $Author:: Steve_t                                                     $*
 *                                                                                             *
 *                     $Modtime:: 1/02/02 4:17p                                               $*
 *                                                                                             *
 *                    $Revision:: 42                                                          $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "WWMath/vector3.h"
#include "WW3D2/robjlist.h"

/**
** WW3D
**
** The clock of the WW3D library: it drives texture movement and object animations. Drawing is done by Godot.
*/
class WW3D
{
public:

	enum MultiSampleModeEnum {
		MULTISAMPLE_MODE_NONE = 0,
		MULTISAMPLE_MODE_2X = 2,
		MULTISAMPLE_MODE_4X = 4,
		MULTISAMPLE_MODE_8X = 8
	};

	// TheSuperHackers @info Add amount of milliseconds that the simulation has advanced in this render frame.
	// This can be a fraction of a logic step.
	static void Update_Logic_Frame_Time(float milliseconds);
	/*
	** Timing
	** By calling the Sync function, the application can move the ww3d library time forward.  This
	** will control things like animated uv-offset mappers and render object animations.
	*/
	static void						Sync(int steps); // Coldwake: how many game steps have passed since the last picture
	static int						Get_Sync_Steps() { return SyncSteps; }

	// Total sync time in milliseconds. Advances in full logic time steps only.
	static unsigned int		Get_Sync_Time() { return SyncTime; }

	static unsigned int		Get_Previous_Sync_Time() { return PreviousSyncTime; }

	// Current sync frame time in milliseconds. Can be zero when the logic has not stepped forward in the current render update.
	static unsigned int		Get_Sync_Frame_Time() { return SyncTime - PreviousSyncTime; }

	// Total logic time in milliseconds. Can include fractions of a logic step. Is rounded to integer.
	static unsigned int		Get_Logic_Time_Milliseconds() { return SyncTime + (unsigned int)FractionalSyncMs; }

	// Logic time step in seconds. Can be a fraction of a logic step.
	static float					Get_Logic_Frame_Time_Seconds() { return LogicFrameTimeMs * 0.001f; }

	// The texture detail setting of the player (0 is the best)
	static void					Set_Texture_Reduction( int value );
	static int					Get_Texture_Reduction();

private:

	// Logic frame time, in milliseconds
	static float LogicFrameTimeMs;

	// Accumulated synchronized frame time in milliseconds
	static float FractionalSyncMs;

	// Timing info:
	// The absolute synchronized frame time (in milliseconds) supplied by the
	// application at the start of every frame. Note that wraparound cases
	// etc. need to be considered.
	static int SyncSteps;
	static unsigned int SyncTime;

	// The previously set absolute sync time - this is used to get the interval between
	// the most recently set sync time and the previous one. Assuming the
	// application sets sync time at the start of every frame, this represents
	// the frame interval.
	static unsigned int PreviousSyncTime;
};
