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
 *                     $Archive:: /VSS_Sync/ww3d2/scene.cpp                                   $*
 *                                                                                             *
 *                   Org Author:: Greg_h                                                       *
 *                                                                                             *
 *                       Author : Kenny Mitchell                                               *
 *                                                                                             *
 *                     $Modtime:: 07/01/02 12:55p                                              $*
 *                                                                                             *
 *                    $Revision:: 24                                                          $*
 *                                                                                             *
 * 06/27/02 KM Shader system light environment updates                                       *
 * 07/01/02 KM Coltype enum change to avoid MAX conflicts									   *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */


#include "scene.h"
#include "WWMath/plane.h"
#include "camera.h"
#include "ww3d.h"
#include "coltest.h"


/*
** SimpleSceneIterator
** This iterator is used by the SimpleSceneClass to allow
** the user to iterate through its render objects.
*/
class SimpleSceneIterator : public SceneIterator
{
public:
	virtual void					First() override;
	virtual void					Next() override;
	virtual bool					Is_Done() override;
	virtual RenderObjClass *	Current_Item() override;

protected:

	SimpleSceneIterator(RefRenderObjListClass * renderlist,bool onlyvis);

	RefRenderObjListIterator	RobjIterator;
	SimpleSceneClass *			Scene;
	bool								OnlyVis;

	friend class SimpleSceneClass;
};


SceneClass::SceneClass() :
	AmbientLight(0.5f,0.5f,0.5f),
	PolyRenderMode(FILL),
	ExtraPassPolyRenderMode(EXTRA_PASS_DISABLE),
	FogEnabled(false),
	FogColor(0,0,0),
	FogStart(0.0f),
	FogEnd(1000.0f)	// Arbitrary default value
{
}


SceneClass::~SceneClass()
{
}

// This function only sets the render object's scene pointer and calls the notify method. Derived
// classes must add the functionality of actually storing a pointer to the object and doing
// something with it :).
void SceneClass::Add_Render_Object(RenderObjClass * obj)
{
	obj->Notify_Added(this);
}


// Similar to the add function; concrete derived classes must override and actually remove the
// object...
void SceneClass::Remove_Render_Object(RenderObjClass * obj)
{
	obj->Notify_Removed(this);
}


SimpleSceneClass::SimpleSceneClass() :
   Visibility_Checked(false)
{

}

SimpleSceneClass::~SimpleSceneClass()
{
	Remove_All_Render_Objects();
}

void SimpleSceneClass::Remove_All_Render_Objects()
{
	RenderObjClass * obj;
	while ( ( obj = RenderList.Remove_Head() ) != nullptr ) {
		SceneClass::Remove_Render_Object(obj);
		obj->Release_Ref();							// remove head gets a ref
	}
}

void SimpleSceneClass::Add_Render_Object(RenderObjClass * obj)
{
	SceneClass::Add_Render_Object(obj);
	RenderList.Add(obj);
}


void SimpleSceneClass::Remove_Render_Object(RenderObjClass * obj)
{
	SceneClass::Remove_Render_Object(obj);
	// HY
	// this line must come last because otherwise it might cause
	// a premature release ref and cause a crash
	RenderList.Remove(obj);
}

void SimpleSceneClass::Register(RenderObjClass * obj,RegType for_what)
{
	switch (for_what) {
		case ON_FRAME_UPDATE:
			UpdateList.Add(obj);
			break;
		case LIGHT:
			LightList.Add_Tail(obj);
			break;
		case RELEASE:
			ReleaseList.Add(obj);
			break;
	};
}

void SimpleSceneClass::Unregister(RenderObjClass * obj,RegType for_what)
{
	switch (for_what) {
		case ON_FRAME_UPDATE:
			UpdateList.Remove(obj);
			break;
		case LIGHT:
			LightList.Remove(obj);
			break;
		case RELEASE:
			ReleaseList.Remove(obj);
			break;
	}
}


// Checks the bounding sphere of each render object against the frustum.
void SimpleSceneClass::Visibility_Check(CameraClass * camera)
{
	RefRenderObjListIterator it(&RenderList);

	// Loop over all top-level RenderObjects in this scene. If the bounding sphere is not in front
	// of all the frustum planes, it is invisible.
	for (it.First(); !it.Is_Done(); it.Next()) {

		RenderObjClass * robj = it.Peek_Obj();

		if (robj->Is_Force_Visible()) {
			robj->Set_Visible(true);
		} else {
			robj->Set_Visible(!camera->Cull_Sphere(robj->Get_Bounding_Sphere()));
		}

		// Prepare visible objects for LOD:
		if(robj->Is_Really_Visible() && !robj->Is_Ignoring_LOD_Cost()) {
			robj->Prepare_LOD(*camera);
		}
	}

   Visibility_Checked = true;
}


SceneIterator * SimpleSceneClass::Create_Iterator(bool onlyvisible)
{
	SimpleSceneIterator * it = W3DNEW SimpleSceneIterator(&RenderList,onlyvisible);
	return it;
}


void SimpleSceneClass::Destroy_Iterator(SceneIterator * it)
{
	delete it;
}


SimpleSceneIterator::SimpleSceneIterator(RefRenderObjListClass * list,bool onlyvis) :
	RobjIterator(list)
{
	// TODO: make SimpleSceneIterator able to iterate through only the visible nodes.
	OnlyVis = onlyvis;
}

void SimpleSceneIterator::First()
{
	RobjIterator.First();
}

void SimpleSceneIterator::Next()
{
	RobjIterator.Next();
}

bool SimpleSceneIterator::Is_Done()
{
	return RobjIterator.Is_Done();
}

RenderObjClass * SimpleSceneIterator::Current_Item()
{
	return RobjIterator.Peek_Obj();
}
