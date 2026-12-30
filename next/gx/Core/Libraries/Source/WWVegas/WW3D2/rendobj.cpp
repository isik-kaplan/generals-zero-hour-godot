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

/* $Header: /Commando/Code/ww3d2/rendobj.cpp 16    12/17/01 8:06p Byon_g $ */
/***********************************************************************************************
 ***                            Confidential - Westwood Studios                              ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Commando / G 3D Engine                                       *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/rendobj.cpp                            $*
 *                                                                                             *
 *                   Org Author:: Greg_h                                                       *
 *                                                                                             *
 *                       Author : Kenny Mitchell                                               *
 *                                                                                             *
 *                     $Modtime:: 07/01/02 12:45p                                              $*
 *                                                                                             *
 *                    $Revision:: 17                                                          $*
 *                                                                                             *
 * 07/01/02 KM Coltype enum change to avoid MAX conflicts									   *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */


#include "rendobj.h"
#include "models/store.h"
#include "WWLib/win.h"
#include "scene.h"
#include "WWMath/colmath.h"
#include "coltest.h"
#include "WWDebug/wwdebug.h"
#include "models/mesh_model.h"
#include "models/skeleton.h"
#include "camera.h"
#include "ww3d.h"
#include "WWLib/chunkio.h"
#include <Utility/bit_adapter.h>
#include <Utility/algorithm_adapter.h>



static inline bool Check_Is_Transform_Identity(const Matrix3D& m)
{
	const float zero=0.0f;
	const float one=1.0f;

	unsigned d=
		(std::bit_cast<unsigned>(m[0][0])^std::bit_cast<unsigned>(one)) |
		(std::bit_cast<unsigned>(m[0][1])^std::bit_cast<unsigned>(zero)) |
		(std::bit_cast<unsigned>(m[0][2])^std::bit_cast<unsigned>(zero)) |
		(std::bit_cast<unsigned>(m[0][3])^std::bit_cast<unsigned>(zero)) |
		(std::bit_cast<unsigned>(m[1][0])^std::bit_cast<unsigned>(zero)) |
		(std::bit_cast<unsigned>(m[1][1])^std::bit_cast<unsigned>(one)) |
		(std::bit_cast<unsigned>(m[1][2])^std::bit_cast<unsigned>(zero)) |
		(std::bit_cast<unsigned>(m[1][3])^std::bit_cast<unsigned>(zero)) |
		(std::bit_cast<unsigned>(m[2][0])^std::bit_cast<unsigned>(zero)) |
		(std::bit_cast<unsigned>(m[2][1])^std::bit_cast<unsigned>(zero)) |
		(std::bit_cast<unsigned>(m[2][2])^std::bit_cast<unsigned>(one)) |
		(std::bit_cast<unsigned>(m[2][3])^std::bit_cast<unsigned>(zero));
	return !d;
}


RenderObjClass::RenderObjClass() :
	Bits(DEFAULT_BITS),
	Transform(1),
	NativeScreenSize(1.0f),
	Scene(nullptr),
	Container(nullptr),
	User_Data(nullptr),
	RenderHook(nullptr),
	ObjectScale(1.0),
	ObjectColor(0),
	CachedBoundingSphere(Vector3(0,0,0),1.0f),
	CachedBoundingBox(Vector3(0,0,0),Vector3(1,1,1)),
	IsTransformIdentity(false)
{
}

RenderObjClass::RenderObjClass(const RenderObjClass & src) :
	Bits(src.Bits),
	Transform(src.Transform),
	NativeScreenSize(src.NativeScreenSize),
	Scene(nullptr),
	Container(nullptr),
	User_Data(nullptr),
	RenderHook(nullptr),
	ObjectScale(1.0),
	ObjectColor(0),
	CachedBoundingSphere(src.CachedBoundingSphere),
	CachedBoundingBox(src.CachedBoundingBox),
	IsTransformIdentity(src.IsTransformIdentity)
{
	// Even though we're copying an object which might be in a scene
	// this copy won't be so I'm clearing the scene pointer, same logic
	// follows for things like the Container pointer.
}


RenderObjClass & RenderObjClass::operator = (const RenderObjClass & that)
{
	// don't do anything if we're assigning this to this
	if (this != &that) {
		Set_Hidden(that.Is_Hidden());
		Set_Animation_Hidden(that.Is_Animation_Hidden());
		Set_Force_Visible(that.Is_Force_Visible());
		Set_Collision_Type(that.Get_Collision_Type());
		Set_Native_Screen_Size(that.Get_Native_Screen_Size());
		IsTransformIdentity=false;
	}
	return *this;
}


void RenderObjClass::Set_Container(RenderObjClass * con)
{
	// Either we arent currently in a container or we are clearing our container, otherwise
	// Houston, there is a problem!
	WWASSERT((con == nullptr) || (Container == nullptr));
	Container = con;
}

void RenderObjClass::Set_Transform(const Matrix3D &m)
{
	Transform = m;
	IsTransformIdentity=Check_Is_Transform_Identity(m);
	Invalidate_Cached_Bounding_Volumes();
}


void RenderObjClass::Set_Position(const Vector3 &v)
{
	Transform.Set_Translation(v);
	IsTransformIdentity=Check_Is_Transform_Identity(Transform);
	Invalidate_Cached_Bounding_Volumes();
}


void RenderObjClass::Validate_Transform() const
{
	/*
	** Recurse up the tree to see if any of my parents are saying that their sub-object
	** transforms are dirty
	*/
	RenderObjClass * con = Get_Container();
	bool dirty = false;
	if (con != nullptr)
	{
		dirty = con->Are_Sub_Object_Transforms_Dirty();

		while (con->Get_Container() != nullptr)
		{
			dirty |= con->Are_Sub_Object_Transforms_Dirty();
			con = con->Get_Container();
		}

		/*
		** If the transforms are dirty, update them
		*/
		if (dirty)
		{
			con->Update_Sub_Object_Transforms();
		}
	}
	if (dirty)
		IsTransformIdentity = Check_Is_Transform_Identity(Transform);
}

Vector3 RenderObjClass::Get_Position() const
{
	Validate_Transform();
	return Transform.Get_Translation();
}


// Returns the first sub-object with the given name.
RenderObjClass * RenderObjClass::Get_Sub_Object_By_Name(const char * name, int *index) const
{
	int i;

	// first try the un-altered name
	for (i=0; i<Get_Num_Sub_Objects(); i++) {
		RenderObjClass * robj = Get_Sub_Object(i);
		if (robj) {
			if (stricmp(robj->Get_Name(),name) == 0) {
				if (index) *index=i;
				return robj;
			} else {
				robj->Release_Ref();
			}
		}
	}

	// check the given name against the "suffix" names of each sub-object
	for (i=0; i<Get_Num_Sub_Objects(); i++) {
		RenderObjClass * robj = Get_Sub_Object(i);
		if (robj) {
			const char * subobjname = strchr(robj->Get_Name(),'.');
			if (subobjname == nullptr) {
				subobjname = robj->Get_Name();
			} else {
				// skip past the period.
				subobjname = subobjname+1;
			}

			if (stricmp(subobjname,name) == 0) {
				if (index) *index=i;
				return robj;
			} else {
				robj->Release_Ref();
			}
		}
	}

	return nullptr;
}


// WARNING: If the bone name is unknown then this function will add the object to the root
// transform rather than failing. This is due to the fact that GetBoneIndex returns the root
// transform for unknown bones.
int RenderObjClass::Add_Sub_Object_To_Bone(RenderObjClass * subobj,const char * bname)
{
	int bindex = Get_Bone_Index(bname);
	return Add_Sub_Object_To_Bone(subobj,bindex);
}


// This should be called by any object that contains other objects whenever a sub object is added or
// removed. It updates the status of the attribute bits which are supposed to be the union of all of
// the sub-objects attributes. (I.e. if one of our sub-objects is translucent, then we should be
// marked as translucent).
void RenderObjClass::Update_Sub_Object_Bits()
{
	// this doesn't do anything for non-composite objects
	if (Get_Num_Sub_Objects() == 0) return;

	// go through all of our sub-objects
	int coltype = 0;
	int istrans = 0;
	int isalpha = 0;
	int isadditive = 0;

	for (int ni = 0; ni < Get_Num_Sub_Objects(); ni++) {
		RenderObjClass * robj = Get_Sub_Object(ni);
		coltype |= robj->Get_Collision_Type();
		istrans |= robj->Is_Translucent();
		isalpha |= robj->Is_Alpha();
		isadditive |= robj->Is_Additive();
		robj->Release_Ref();
	}

	Set_Collision_Type(coltype);
	Set_Translucent(istrans);
	Set_Alpha(isalpha);
	Set_Additive(isadditive);

	// if we are a sub-object, tell our container to do this
	if (Container) {
		Container->Update_Sub_Object_Bits();
	}
}


// The default implementation is empty, derived classes which have sub-objects should implement it
// to update the transforms of their sub-objects.
void RenderObjClass::Update_Sub_Object_Transforms()
{
}


void RenderObjClass::Add(SceneClass * scene)
{
	WWASSERT(scene);
	WWASSERT(Container == nullptr);
	Scene = scene;
	Scene->Add_Render_Object(this);
}

bool RenderObjClass::Remove()
{
	// All render objects have their scene pointers set.  To check if this is a "top level"
	// object, (i.e. directly in the scene) you see if its Container pointer is null.
#if 1
	if (Container == nullptr) {
		if (Scene != nullptr) {
			Scene->Remove_Render_Object(this);
			return true;
		}
		return false;
	} else {
		Container->Remove_Sub_Object(this);
		return true;
	}
#else
	if (!Scene)
		return false;
	Scene->Remove_Render_Object(this);
	Scene = nullptr;
	return true;
#endif
}


// This function will be called whenever an object is directly or indirectly added to a scene. An
// example of "indirect" addition would be if you were added as a sub-object to an HModel that was
// already in a scene. Override this function if you want to register your object for
// per-frame-updating or as a VertexProcessor. (See the Register method of SceneClass,
// ParticleBufferClass, etc). Container objects must forward this notification to their sub objects.
// WARNING: Due to implementation details of some derived scenes, the SceneClass calls this
// function. Please don't move the call to this to RenderObjClass::Add. Derived classes should also
// call the base class to ensure that the scene pointer is set.
void RenderObjClass::Notify_Added(SceneClass * scene)
{
	Scene = scene;
}


// Works similar to the Notify_Added function. You can override and Unregister yourself from any
// scene based special processing. Container objects must recurse to their sub objects.
// WARNING: Derived classes should also call the base class to ensure that the scene pointer is
// cleared.
void RenderObjClass::Notify_Removed(SceneClass * scene)
{
	Scene = nullptr;
}


void RenderObjClass::Update_Cached_Bounding_Volumes() const
{
	Get_Obj_Space_Bounding_Box(CachedBoundingBox);
	Get_Obj_Space_Bounding_Sphere(CachedBoundingSphere);

#ifdef ALLOW_TEMPORARIES
	CachedBoundingSphere.Center = Get_Transform() * CachedBoundingSphere.Center;
#else
	Get_Transform().mulVector3(CachedBoundingSphere.Center);
#endif
 	CachedBoundingSphere.Radius = ObjectScale * CachedBoundingSphere.Radius;
	CachedBoundingBox.Transform(Get_Transform());

	Validate_Cached_Bounding_Volumes();
}


// Default collision sphere.
void RenderObjClass::Get_Obj_Space_Bounding_Sphere(SphereClass & sphere) const
{
	sphere.Center.Set(0,0,0);
	sphere.Radius = 1.0f;
}


void RenderObjClass::Get_Obj_Space_Bounding_Box(AABoxClass & box) const
{
	box.Center.Set(0,0,0);
	box.Extent.Set(0,0,0);
}


