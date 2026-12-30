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

// Coldwake: things that stand in the world: models, their parts, lines. Cut down from EA's rendobj.h. Godot's side draws them.
#pragma once

#include "WWLib/always.h"
#include "WWLib/refcount.h"
#include "WWMath/aabox.h"
#include "WWMath/matrix3d.h"
#include "WWMath/sphere.h"
#include "WWMath/vector2.h"
#include "WWMath/vector3.h"
#include "coltype.h"
#include <atomic>
#include <cstdint>

class HTreeClass;
class LineSegClass;
class MaterialInfoClass;
class SceneClass;
class TextureClass;
struct CastResultStruct;
namespace models { class Clip; }
typedef models::Clip HAnimClass;

class RenderObjClass : public RefCountClass
{
public:
	enum { USER_DATA_MATERIAL_OVERRIDE = 0x01234567 }; // the user data begins with it when it is a place for the texture, not what the thing belongs to
	struct Material_Override
	{
		int Struct_ID = USER_DATA_MATERIAL_OVERRIDE;
		Vector2 customUVOffset{0, 0};
	};

	enum { CLASSID_MESH, CLASSID_HLOD, CLASSID_AABOX, CLASSID_OBBOX, CLASSID_LINE3D, CLASSID_SEGLINE, CLASSID_NULL };

	RenderObjClass() = default;
	RenderObjClass(const RenderObjClass &); // stands nowhere yet and belongs to nothing
	RenderObjClass &operator=(const RenderObjClass &) = delete;
	virtual RenderObjClass *Clone() const = 0;
	virtual int Class_ID() const = 0;
	virtual const char *Get_Name() const { return "UNNAMED"; }
	virtual void Set_Name(const char *) {}
	uint32_t Get_Serial() const { return m_serial; } // no other thing ever gets it; the address of a deleted one is used again

	// the scene, or the model that it is a part of
	SceneClass *Peek_Scene() const { return m_scene; }
	bool Is_In_Scene() const { return m_scene != nullptr; }
	RenderObjClass *nextInScene() const { return m_next; }
	bool Remove(); // from its model, else from the scene
	RenderObjClass *Get_Container() const { return m_whole; }
	void Set_Container(RenderObjClass *whole) { m_whole = whole; }

	// place
	virtual void Set_Transform(const Matrix3D &m) { Transform = m; m_bounded = false; }
	virtual void Set_Position(const Vector3 &v) { Transform.Set_Translation(v); m_bounded = false; }
	const Matrix3D &Get_Transform() const { Validate_Transform(); return Transform; }
	Vector3 Get_Position() const { Validate_Transform(); return Transform.Get_Translation(); }
	virtual void Scale(float) {}
	void Set_ObjectScale(float scale) { m_scale = scale; } // how much of it is in the transform
	float Get_ObjectScale() const { return m_scale; }

	// parts
	virtual int Get_Num_Sub_Objects() const { return 0; }
	virtual RenderObjClass *Get_Sub_Object(int) const { return nullptr; }
	virtual int Remove_Sub_Object(RenderObjClass *) { return 0; }
	RenderObjClass *Get_Sub_Object_By_Name(const char *name, int *index = nullptr) const; // with or without the name of the model before a dot
	virtual RenderObjClass *Get_Sub_Object_On_Bone(int, int) const { return nullptr; }
	virtual int Get_Sub_Object_Bone_Index(RenderObjClass *) const { return 0; }
	virtual int Get_Sub_Object_Bone_Index(int, int) const { return 0; }
	virtual int Add_Sub_Object_To_Bone(RenderObjClass *, int) { return 0; }
	int Add_Sub_Object_To_Bone(RenderObjClass *object, const char *bone) { return Add_Sub_Object_To_Bone(object, Get_Bone_Index(bone)); } // an unknown name: the root
	virtual void Update_Sub_Object_Transforms() {}
	virtual void Update_Obj_Space_Bounding_Volumes() {}
	void Set_Sub_Object_Transforms_Dirty(bool on) { m_moved = on; }

	// bones and animation
	enum AnimMode { ANIM_MODE_MANUAL, ANIM_MODE_LOOP, ANIM_MODE_ONCE, ANIM_MODE_LOOP_PINGPONG, ANIM_MODE_LOOP_BACKWARDS, ANIM_MODE_ONCE_BACKWARDS, ANIM_MODE_COUNT }; // backwards ones last
	virtual void Set_Animation(HAnimClass *, float, int = ANIM_MODE_MANUAL) {}
	virtual HAnimClass *Peek_Animation() { return nullptr; }
	virtual int Get_Num_Bones() { return 0; }
	virtual const char *Get_Bone_Name(int) { return nullptr; }
	virtual int Get_Bone_Index(const char *) { return 0; }
	virtual const Matrix3D &Get_Bone_Transform(int) { return Get_Transform(); }
	virtual void Capture_Bone(int) {}
	virtual void Control_Bone(int, const Matrix3D &, bool = false) {}
	virtual const HTreeClass *Get_HTree() const { return nullptr; }

	// size, and what a ray hits
	virtual bool Cast_Ray(const LineSegClass &, CastResultStruct &) { return false; }
	virtual const SphereClass &Get_Bounding_Sphere() const { if (!m_bounded) Update_Cached_Bounding_Volumes(); return CachedBoundingSphere; }
	virtual void Get_Obj_Space_Bounding_Sphere(SphereClass &sphere) const { sphere.Center.Set(0, 0, 0); sphere.Radius = 1.0f; }
	virtual void Get_Obj_Space_Bounding_Box(AABoxClass &box) const { box.Center.Set(0, 0, 0); box.Extent.Set(0, 0, 0); }
	int Get_Collision_Type() const { return m_kinds; } // COLL_TYPE_...
	void Set_Collision_Type(int kinds) { m_kinds = (kinds & 0xFF) | COLL_TYPE_ALL; }

	// seen or not
	bool Is_Hidden() const { return m_hidden; }
	void Set_Hidden(int on) { m_hidden = on != 0; }
	bool Is_Animation_Hidden() const { return m_hiddenNow; }
	void Set_Animation_Hidden(int on) { m_hiddenNow = on != 0; }
	bool Is_Not_Hidden_At_All() const { return !m_hidden && !m_hiddenNow; }
	void Set_Visible(bool on) { m_seen = on; } // by the camera
	bool Is_Really_Visible() const { return m_seen && Is_Not_Hidden_At_All(); }

	// more
	virtual MaterialInfoClass *Get_Material_Info() { return nullptr; }
	void Set_User_Data(void *data) { m_data = data; }
	void *Get_User_Data() const { return m_data; }
	void Set_ObjectColor(unsigned int color) { m_color = color; } // of the player it was made for
	unsigned int Get_ObjectColor() const { return m_color; }

protected:
	void Validate_Transform() const; // when the model it is a part of has moved
	virtual void Update_Cached_Bounding_Volumes() const;
	void Update_Sub_Object_Bits(); // a model is of all the kinds of its parts

	Matrix3D Transform{true};
	mutable SphereClass CachedBoundingSphere{Vector3(0, 0, 0), 1.0f};
	mutable bool m_bounded = false; // the sphere is right
	bool m_moved = false; // the parts are not where they should be

private:
	friend class SceneClass;
	static inline std::atomic<uint32_t> s_made{0};
	const uint32_t m_serial = ++s_made;
	SceneClass *m_scene = nullptr;
	RenderObjClass *m_next = nullptr, *m_last = nullptr; // in the scene
	RenderObjClass *m_whole = nullptr;
	void *m_data = nullptr;
	float m_scale = 1.0f;
	unsigned int m_color = 0;
	int m_kinds = COLL_TYPE_ALL;
	bool m_hidden = false, m_hiddenNow = false, m_seen = false;
};

static const char *const TheAnimModeNames[] = {"MANUAL", "LOOP", "ONCE", "LOOP_PINGPONG", "LOOP_BACKWARDS", "ONCE_BACKWARDS", nullptr};
static_assert(ARRAY_SIZE(TheAnimModeNames) == RenderObjClass::ANIM_MODE_COUNT + 1, "a name for each");
