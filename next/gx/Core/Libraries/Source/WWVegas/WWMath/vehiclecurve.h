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
 *                 Project Name : LevelEdit                                                    *
 *                                                                                             *
 *                     $Archive:: /VSS_Sync/wwmath/vehiclecurve.h              $*
 *                                                                                             *
 *                       Author:: Patrick Smith                                                *
 *                                                                                             *
 *                     $Modtime:: 6/13/01 2:18p                                               $*
 *                                                                                             *
 *                    $Revision:: 6                                                           $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "curve.h"
#include "WWLib/Vector.h"

////////////////////////////////////////////////////////////////////////////////////////////
//
//	VehicleCurveClass
//
//	A vehicle curve represents the path a vehicle would take through a series of points.
// Each point on the curve passes through a turn-arc of the vehicle.  The size of this
// arc is determined by the turn radius which is used to initialize the curve.
//
////////////////////////////////////////////////////////////////////////////////////////////
class VehicleCurveClass : public Curve3DClass
{
public:

	///////////////////////////////////////////////////////////////////////////
	//	Public constructors/destructors
	///////////////////////////////////////////////////////////////////////////
	VehicleCurveClass ()
		:	m_IsDirty (true),
			m_Radius (0),
			m_LastTime (0),
			m_Sharpness (0),
			m_SharpnessPos (0, 0, 0),
			Curve3DClass () { }

	virtual ~VehicleCurveClass () override {}

	///////////////////////////////////////////////////////////////////////////
	//	Public methods
	///////////////////////////////////////////////////////////////////////////

protected:

	///////////////////////////////////////////////////////////////////////////
	//	Protected data types
	///////////////////////////////////////////////////////////////////////////
	typedef struct _ArcInfoStruct
	{
		Vector3	center;
		Vector3	point_in;
		Vector3	point_out;
		float		point_angle;
		float		radius;
		float		angle_in_delta;
		float		angle_out_delta;

		_ArcInfoStruct ()
			:	center (0, 0, 0),
				point_in (0, 0, 0),
				point_out (0, 0, 0),
				point_angle (0),
				radius (0),
				angle_in_delta (0),
				angle_out_delta (0)	{ }

		bool operator== (const _ArcInfoStruct &src)	{ return false; }
		bool operator!= (const _ArcInfoStruct &src)	{ return true; }

	} ArcInfoStruct;

	typedef DynamicVectorClass<ArcInfoStruct>	ARC_LIST;

	///////////////////////////////////////////////////////////////////////////
	//	Protected member data
	///////////////////////////////////////////////////////////////////////////
	bool			m_IsDirty;
	float			m_Radius;
	ARC_LIST		m_ArcList;

	float			m_LastTime;
	float			m_Sharpness;
	Vector3		m_SharpnessPos;
};

