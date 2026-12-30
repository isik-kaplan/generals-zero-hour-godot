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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// CRCDebug.h ///////////////////////////////////////////////////////////////
// Macros/functions/etc to help logging values for tracking down sync errors
// Author: Matthew D. Campbell, June 2002

#pragma once

#include "Common/Debug.h"

#ifndef NO_DEBUG_CRC
#endif


	#define DUMPVEL
	#define DUMPACCEL
	#define DUMPVECTOR3(x)
	#define DUMPVECTOR3NAMED(x, y)
	#define DUMPCOORD3D(x)
	#define DUMPCOORD3DNAMED(x, y)
	#define DUMPMATRIX3D(x)
	#define DUMPMATRIX3DNAMED(x, y)

	#define DUMPREAL(x)
	#define DUMPREALNAMED(x, y)

	#define CRCDEBUG_LOG(x)
	#define CRCDUMP_LOG(x)
	#define CRCGEN_LOG(x)

	#define VERIFY_CRC


extern Int NET_CRC_INTERVAL;
extern Int REPLAY_CRC_INTERVAL;
extern Bool TheDebugIgnoreSyncErrors;
extern Bool TheDebugIgnoreReplaySyncErrors;
