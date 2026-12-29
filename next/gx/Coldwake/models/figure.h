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
// Coldwake: a model: bones, the parts that hang on them for each detail level, things added later, and the animation that plays.
// Replaces EA's CompositeRenderObjClass, Animatable3DObjClass and HLodClass.
#pragma once

#include "models/skeleton.h"
#include "WW3D2/hanim.h"
#include "WW3D2/proto.h"
#include "WW3D2/rendobj.h"
#include "WWMath/aabox.h"
#include "WWMath/sphere.h"
#include <string>
#include <vector>

class OldHLodClass;
class OldHLodDefClass;

namespace models
{
// What a file says about a model. Each Create makes one from it.
class Figure : public PrototypeClass
{
public:
	bool load(const Piece &file);
	virtual const char *Get_Name() const override { return name.c_str(); }
	virtual RenderObjClass *Create() override;
	virtual void DeleteSelf() override { delete this; }

	struct Part { std::string name; int bone; };
	struct Level { float size; std::vector<Part> parts; }; // the largest size on the screen for which it is meant
	std::string name, skeleton;
	std::vector<Level> levels; // from coarse to fine
	std::vector<Part> added;   // seen at every level
	OldHLodDefClass *old = nullptr;
protected:
	virtual ~Figure() override;
};
}

class HLodClass : public RenderObjClass
{
public:
	explicit HLodClass(const models::Figure &figure);
	HLodClass(const HLodClass &);
	virtual ~HLodClass() override;
	HLodClass &operator=(const HLodClass &) = delete;

	virtual RenderObjClass *Clone() const override { return new HLodClass(*this); }
	virtual int Class_ID() const override { return CLASSID_HLOD; }
	virtual const char *Get_Name() const override { return m_name.c_str(); }
	virtual void Set_Name(const char *name) override { m_name = name; }
	virtual int Get_Num_Polys() const override;

	// parts
	int Get_Lod_Count() const { return (int)m_levels.size(); }
	int Get_Lod_Model_Count(int level) const { return m_levels[level].end - begin(level); }
	virtual int Get_Num_Sub_Objects() const override { return (int)m_parts.size(); }
	virtual RenderObjClass *Get_Sub_Object(int i) const override { m_parts[i].object->Add_Ref(); return m_parts[i].object; }
	virtual int Remove_Sub_Object(RenderObjClass *object) override;
	virtual int Get_Num_Sub_Objects_On_Bone(int bone) const override;
	virtual RenderObjClass *Get_Sub_Object_On_Bone(int i, int bone) const override;
	virtual int Get_Sub_Object_Bone_Index(RenderObjClass *object) const override;
	virtual int Get_Sub_Object_Bone_Index(int level, int i) const override { return m_parts[begin(level) + i].bone; }
	virtual int Add_Sub_Object_To_Bone(RenderObjClass *object, int bone) override;
	using RenderObjClass::Add_Sub_Object_To_Bone;

	// places
	virtual void Set_Transform(const Matrix3D &m) override;
	virtual void Set_Position(const Vector3 &v) override;
	virtual void Notify_Added(SceneClass *scene) override;
	virtual void Notify_Removed(SceneClass *scene) override;
	virtual bool Cast_Ray(RayCollisionTestClass &ray) override;
	virtual const SphereClass &Get_Bounding_Sphere() const override;
	virtual void Get_Obj_Space_Bounding_Sphere(SphereClass &sphere) const override;
	virtual void Get_Obj_Space_Bounding_Box(AABoxClass &box) const override;
	virtual void Scale(float by) override;
	virtual void Set_Hidden(int hidden) override;
	virtual void Set_User_Data(void *data, bool all = false) override;

	// bones and animation
	virtual int Get_Num_Bones() override { return m_tree.Num_Pivots(); }
	virtual const char *Get_Bone_Name(int bone) override { return m_tree.Get_Bone_Name(bone); }
	virtual int Get_Bone_Index(const char *name) override { return m_tree.Get_Bone_Index(name); }
	virtual const Matrix3D &Get_Bone_Transform(int bone) override;
	virtual void Capture_Bone(int bone) override;
	virtual void Control_Bone(int bone, const Matrix3D &by, bool worldTranslation = false) override;
	virtual const HTreeClass *Get_HTree() const override { return &m_tree; }
	virtual void Set_Animation(HAnimClass *motion, float frame, int mode = ANIM_MODE_MANUAL) override; // no motion: at rest
	virtual HAnimClass *Peek_Animation() override { return m_motion; }
	HAnimClass *Peek_Animation_And_Info(float &frame, int &frames, int &mode, float &speed);
	void Set_Animation_Frame_Rate_Multiplier(float speed);
	bool Is_Animation_Complete() const;
	void Friend_Set_Hierarchy_Valid(bool valid);

	// detail levels
	virtual void Prepare_LOD(CameraClass &camera) override;
	virtual void Recalculate_Static_LOD_Factors() override;
	virtual float Get_Cost() const override { return m_levels[m_level].cost; }
	virtual void Set_LOD_Level(int level) override;
	virtual int Get_LOD_Count() const override { return Get_Lod_Count(); }
	virtual void Set_LOD_Bias(float bias) override;
	virtual int Calculate_Cost_Value_Arrays(float area, float *values, float *costs) const override;

protected:
	virtual void Update_Sub_Object_Transforms() override;
	virtual void Update_Obj_Space_Bounding_Volumes() override;

private:
	struct Part { RenderObjClass *object; int bone; };
	struct Level { int end; float size, polygons, benefit, cost; };
	int begin(int level) const { return level ? m_levels[level - 1].end : 0; }
	int firstAdded() const { return m_levels.back().end; }
	bool shown(int part) const { return part >= firstAdded() || (part >= begin(m_level) && part < m_levels[m_level].end); } // at the present level
	void hang(int at, RenderObjClass *object, int bone);
	void begun(); // after all parts are there
	void chooseLevel(float area);
	float frameNow(float *direction) const;
	void hideTwin() const;
	void sameAs(const char *when) const;

	std::string m_name;
	HTreeClass m_tree;
	std::vector<Part> m_parts; // of the levels, then those added
	std::vector<Level> m_levels;
	AABoxClass m_box;
	HAnimClass *m_motion = nullptr;
	float m_frame = 0, m_direction = 1, m_speed = 1, m_bias = 1;
	int m_mode = ANIM_MODE_MANUAL, m_since = 0, m_level = 0;
	int m_boxPart = -1; // the part that gives the box around all, or none
	bool m_posed = false; // the bones are where they should be
	OldHLodClass *m_old = nullptr; // EA's model with its own parts, for ZHE_OLD and ZHE_COMPARE: it gets the same orders
	friend class OldHLodClass;
};
