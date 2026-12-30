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
 *                     $Archive:: /Commando/Code/ww3d2/ww3d.cpp                               $*
 *                                                                                             *
 *                   Org Author:: Greg_h                                                       *
 *                                                                                             *
 *                       Author : Kenny Mitchell                                               *
 *                                                                                             *
 *								$Modtime:: 08/05/02 10:03a                                             $*
 *                                                                                             *
 *                    $Revision:: 98                                                          $*
 *                                                                                             *
 * 07/01/02 KM Scalable shader library integration				                               *
 * 08/05/02 KM Texture class redesign
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */


#include "ww3d.h"

float				WW3D::LogicFrameTimeMs = 1000.0f / WWSyncPerSecond; // initialized to something to avoid division by zero on first use
float				WW3D::FractionalSyncMs = 0.0f;
int						WW3D::SyncSteps = 0;
unsigned int	WW3D::SyncTime = 0;
unsigned int	WW3D::PreviousSyncTime = 0;

static int		_TextureReduction = 0;

void WW3D::Update_Logic_Frame_Time(float milliseconds)
{
	LogicFrameTimeMs = milliseconds;
	FractionalSyncMs += milliseconds;
}


// Time synchronization.
void WW3D::Sync(int steps)
{
	SyncSteps = steps;
	PreviousSyncTime = SyncTime;

	if (steps)
	{
		unsigned int integralSyncMs = (unsigned int)FractionalSyncMs;
		FractionalSyncMs -= integralSyncMs;
		SyncTime += integralSyncMs;
	}
}


void WW3D::Set_Texture_Reduction( int value )
{
	_TextureReduction=value;
}


int WW3D::Get_Texture_Reduction()
{
	return _TextureReduction;
}
