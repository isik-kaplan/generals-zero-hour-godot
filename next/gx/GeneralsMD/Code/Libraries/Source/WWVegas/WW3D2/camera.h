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
 *                     $Archive:: /Commando/Code/ww3d2/camera.h                               $*
 *                                                                                             *
 *                    Org Author:: Greg_h                                                       *
 *                                                                                             *
 *                       $Author:: Kenny Mitchell                                               *
 *                                                                                             *
 *                     $Modtime:: 06/26/02 4:04p                                             $*
 *                                                                                             *
 *                    $Revision:: 14                                                          $*
 *                                                                                             *
 * 06/26/02 KM Matrix name change to avoid MAX conflicts                                       *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "WW3D2/rendobj.h"
#include "WWMath/plane.h"
#include "WWMath/frustum.h"
#include "WWMath/obbox.h"
#include "WWMath/vector2.h"
#include "WWMath/matrix4.h"
#include "WWMath/colmath.h"

class RenderInfoClass;

/**
** ViewportClass
** This class is used to define a "normalized" screen space rectangle for the
** camera to render into.  A viewport which filled the entire screen would be
** (0,0) - (1,1) with 0,0 being the upper left and 1,1 being the lower right.
*/
class ViewportClass
{
public:
	ViewportClass() : Min(0,0), Max(1,1)													{ }
	ViewportClass(const Vector2 & min,const Vector2 & max) : Min(min), Max(max)	{ }
	ViewportClass(const ViewportClass & vp) : Min(vp.Min), Max(vp.Max)				{ }

	float	Width()	const																			{ return Max.X - Min.X; }
	float Height() const																		{ return Max.Y - Min.Y; }

	Vector2 Min;
	Vector2 Max;
};


/**
** CameraClass
** This object controls how vertices are transformed from world-space to view
** space, the parameters of the perspective projection, and the viewport
** on screen that the result is mapped into.
**
** Cameras are not "rendered" and do not need to be "added" to a scene.  A
** CameraClass is passed into the WW3D::Render(...) function.  The reason
** they are render objects is so that they can be inserted onto the bone of
** some animation and move with the animation...
**
** For all of the projection functions (Matrix4x4, ProjectorClass (used by
** decals and texture projections), and CameraClass) I followed the OpenGL
** convention of passing positive distances for your clip planes even though
** in a right-handed coordinate system your z values are negative after
** transformation to camera space.  So Set_Clip_Planes expects positive distances
** to your near and far clip planes.
**
** (gth) We should probably separate CameraClass from RenderObjClass... In the
** case where a camera is using a transform from an animation; the programmer
** is usually requesting the transform and plugging it into the camera anyway.
*/
class CameraClass : public RenderObjClass
{
public:

	enum ProjectionType
	{
		PERSPECTIVE = 0,
		ORTHO
	};

	enum ProjectionResType
	{
		INSIDE_FRUSTUM,
		OUTSIDE_FRUSTUM,
		OUTSIDE_NEAR_CLIP,
		OUTSIDE_FAR_CLIP,
	};

	CameraClass();
	CameraClass(const CameraClass & src);
	CameraClass & operator = (const CameraClass &);
	virtual ~CameraClass() override;
	virtual RenderObjClass *	Clone() const override;
	virtual int						Class_ID() const override { return CLASSID_CAMERA; }


	/////////////////////////////////////////////////////////////////////////////
	// Render Object Interface - "Scene Graph"
	// Cameras cache their frustum description, this is invalidated whenever
	// the transform/position is changed
	/////////////////////////////////////////////////////////////////////////////
	virtual void 					Set_Transform(const Matrix3D &m) override;
	virtual void 					Set_Position(const Vector3 &v) override;

	Vector3								Get_Forward_Dir() const;

  	/////////////////////////////////////////////////////////////////////////////
	// Render Object Interface - Bounding Volumes
	/////////////////////////////////////////////////////////////////////////////
	virtual void					Get_Obj_Space_Bounding_Sphere(SphereClass & sphere) const override;
   virtual void					Get_Obj_Space_Bounding_Box(AABoxClass & box) const override;

	///////////////////////////////////////////////////////////////////////////
	// Camera parameter control
	///////////////////////////////////////////////////////////////////////////
	// Depth of the scene.
	float								Get_Depth() const;

	// Setting the clipping ranges in world space distances
	void								Set_Clip_Planes(float znear,float zfar);
	void								Get_Clip_Planes(float & znear,float & zfar) const;


	// Methods for setting the View Plane.
	// NOTE: View plane is always at a distance of 1.0 from the eye.
	void								Set_View_Plane(const Vector2 & min,const Vector2 & max);
	void								Set_View_Plane(float hfov,float vfov = -1);

	// Methods for querying the View Plane settings.
	void								Get_View_Plane(Vector2 & set_min,Vector2 & set_max) const;


	// Projecting and Un-Projecting a point
	ProjectionResType				Project(Vector3 & dest,const Vector3 & ws_point) const;
	void								Un_Project(Vector3 & dest,const Vector2 & view_point) const;

	// Viewport control
	void								Set_Viewport(const Vector2 & min,const Vector2 & max);
	void								Get_Viewport(Vector2 & set_min,Vector2 & set_max) const;
	const ViewportClass &		Get_Viewport() const;


	// Culling for various bounding volumes.  These functions will return true if the
	// given primitive is culled (i.e. it is *outside* the view frustum)
	bool								Cull_Sphere(const SphereClass & sphere) const;

	// Various properties of the camera's frustum:  These functions return a
	// pointer to the internal storage of the descriptions.  there will be
	// 6 frustum planes, 8 corner points, see the implementations of these
	// functions for definitions on which points/planes are associated with
	// each index.  Better yet, just use the Frustum object.
	const FrustumClass &			Get_Frustum() const;

	// Methods for transforming/projecting points between various coordinate systems
	// associated with this camera.
	// "Device Space" - pixel coordinate
	// "View Space" - 3D space where the view point is at 0,0,0 and the view plane is at z=-1.0
	// "World Space" - 3D world coordinate system.
	void								Device_To_View_Space(const Vector2 & device_coord,Vector3 * view_coord);


protected:

	void								Update_Frustum() const;

	ProjectionType					Projection;		// projection type, orthographic or perspective
	ViewportClass					Viewport;		// pixel viewport to render into
	ViewportClass					ViewPlane;		// corners of a slice through the frustum at z=-1.0
	float								AspectRatio;	// aspect ratio of the camera, width / height
	float								ZNear;			// near clip plane distance
	float								ZFar;				// far clip plane distance
	float								ZBufferMin;		// smallest value we'll write into the z-buffer (usually 0.0)
	float								ZBufferMax;		// largest value we'll write into the z-buffer (usually 1.0)

	mutable bool					FrustumValid;
	mutable FrustumClass			Frustum;							// world-space frustum and clip planes
	mutable FrustumClass			ViewSpaceFrustum;				// view-space frustum and clip planes
	mutable OBBoxClass			NearClipBBox;					// obbox which bounds the near clip plane
	mutable Matrix4x4				ProjectionTransform;
	mutable Matrix3D				CameraInvTransform;

	bool							ObliqueNearPlaneEnabled;
	PlaneClass						ObliqueNearPlane;
};


inline float CameraClass::Get_Depth() const
{
	return ZFar;
}

inline void CameraClass::Set_Viewport(const Vector2 & min,const Vector2 & max)
{
	Viewport.Min = min; Viewport.Max = max;
	FrustumValid = false;
}

inline void	CameraClass::Get_Viewport(Vector2 & set_min,Vector2 & set_max) const
{
	set_min = Viewport.Min;
	set_max = Viewport.Max;
}

inline const ViewportClass & CameraClass::Get_Viewport() const
{
	return Viewport;
}

inline bool CameraClass::Cull_Sphere(const SphereClass & sphere) const
{
	const FrustumClass & frustum = Get_Frustum();
	return CollisionMath::Overlap_Test(frustum,sphere) == CollisionMath::OUTSIDE;
}


inline const FrustumClass &
CameraClass::Get_Frustum() const
{
	Update_Frustum();
	return Frustum;
}


