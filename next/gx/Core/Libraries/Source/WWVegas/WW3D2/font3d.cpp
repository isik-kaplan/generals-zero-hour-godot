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
 ***                            Confidential - Westwood Studios                              ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Commando / G 3D Library                                      *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/font3d.cpp                             $*
 *                                                                                             *
 *                  $Org Author:: Jani_p                                  $*
 *                                                                         *
 *                      $Author:: Kenny_m                                  $*
 *                                                                         *
 *                     $Modtime:: 08/05/02 10:44a                          $*
 *                                                                                             *
 *                    $Revision:: 17                                                          $*
 *                                                                                             *
 * 08/05/02 KM Texture class redesign
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "font3d.h"
#include "assetmgr.h"
#include "texture.h"
#include <assert.h>
#include <WWDebug/wwdebug.h>
#include "surfaceclass.h"
#include "texture.h"
#include "WWMath/vector2i.h"


/***********************************************************************************************
 *                                                                                             *
 * Font3DDataClass::~Font3DDataClass -- destructor																	  *
 *                                                                                             *
 ***********************************************************************************************/
Font3DDataClass::~Font3DDataClass()
{
	free(Name);
	Name = nullptr;

	REF_PTR_RELEASE(Texture);
}



