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
 *                     $Archive:: /Commando/Code/ww3d2/light.h                                $*
 *                                                                                             *
 *                      $Author:: Jani_p                                                      $*
 *                                                                                             *
 *                     $Modtime:: 5/05/01 6:10p                                               $*
 *                                                                                             *
 *                    $Revision:: 7                                                           $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "WW3D2/rendobj.h"
#include "WW3D2/w3derr.h"

class ChunkLoadClass;
class ChunkSaveClass;


/**
** LightClass
** This "render object" is a light source.
*/
class LightClass : public RenderObjClass
{
public:

	enum LightType
	{
		POINT = 0,
		DIRECTIONAL,
		SPOT
	};

	enum FlagsType
	{
		NEAR_ATTENUATION				= 0,
		FAR_ATTENUATION,
	};

	LightClass(LightType type = POINT);
	LightClass(const LightClass & src);
	LightClass & operator = (const LightClass &);
	virtual ~LightClass() override;
	virtual RenderObjClass *		Clone() const override;
	virtual int				Class_ID() const override { return CLASSID_LIGHT; }


	/////////////////////////////////////////////////////////////////////////////
	// Render Object Interface - "Scene Graph"
	// Lights register themselves with the scene as VertexProcessors.
	/////////////////////////////////////////////////////////////////////////////
	virtual void			Notify_Added(SceneClass * scene) override;
	virtual void			Notify_Removed(SceneClass * scene) override;

	/////////////////////////////////////////////////////////////////////////////
	// Render Object Interface - Bounding Volumes
	// Bounding volume of a light extends to its attenuation radius
	/////////////////////////////////////////////////////////////////////////////
	virtual void			Get_Obj_Space_Bounding_Sphere(SphereClass & sphere) const override;
   virtual void			Get_Obj_Space_Bounding_Box(AABoxClass & box) const override;

	/////////////////////////////////////////////////////////////////////////////
	// LightClass Interface
	/////////////////////////////////////////////////////////////////////////////
	LightType				Get_Type() {return (Type);}

	void						Set_Ambient(const Vector3 & color) { Ambient = color; }
	void						Get_Ambient(Vector3 * set_c) const { if (set_c) { *set_c = Ambient; } }

	void						Set_Diffuse(const Vector3 & color) { Diffuse = color; }
	void						Get_Diffuse(Vector3 * set_c) const { if (set_c) { *set_c = Diffuse; } }

	void						Set_Far_Attenuation_Range(double fStart, double fEnd)				{ FarAttenStart = fStart; FarAttenEnd = fEnd; }
	void						Get_Far_Attenuation_Range(double& fStart, double& fEnd) const	{ fStart = FarAttenStart; fEnd = FarAttenEnd; }
	void						Get_Far_Attenuation_Range(float & fStart, float & fEnd) const	{ fStart = FarAttenStart; fEnd = FarAttenEnd; }
	float						Get_Attenuation_Range() const										{ return FarAttenEnd; }

	/////////////////////////////////////////////////////////////////////////////
	// Control over the light flags
	/////////////////////////////////////////////////////////////////////////////
	void						Set_Flag(FlagsType flag,bool onoff) { if (onoff) { Flags |= flag; } else { Flags &= ~flag; } }
	int						Get_Flag(FlagsType flag) const		{ return ((Flags & flag) != 0); }
	LightType				Get_Type () const					{ return Type; }



	//bool isDonut() {return Donut; };
	//void setDonut(bool donut) { Donut = donut; };

protected:

	LightType				Type;
	unsigned int			Flags;
	bool						CastShadows;

	float						Intensity;
	Vector3					Ambient;
	Vector3					Diffuse;
	Vector3					Specular;

	float						NearAttenStart;
	float						NearAttenEnd;
	float						FarAttenStart;
	float						FarAttenEnd;

	float						SpotAngle;
	float						SpotAngleCos;
	float						SpotExponent;
	Vector3					SpotDirection;
	//bool						Donut; ///does this light only apply at edges
};
