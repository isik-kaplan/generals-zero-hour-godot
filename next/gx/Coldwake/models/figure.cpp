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
// Coldwake: models. Derived from EA's hlod.cpp, animobj.cpp and composite.cpp.
#include "models/figure.h"
#include "models/box.h"
#include "models/clip.h"
#include "w3d_file.h"
#include "ww3d.h"
#include <algorithm>

using models::Figure;
using models::Piece;
using models::Pieces;

// ---- the file

RenderObjClass *Figure::make() { return new HLodClass(*this); }

static bool readParts(const Piece &from, float &size, std::vector<Figure::Part> &parts)
{
	Pieces p = from.inside();
	W3dHLodArrayHeaderStruct head;
	if (!p.next() || p.id != W3D_CHUNK_HLOD_SUB_OBJECT_ARRAY_HEADER || !p.read(head)) return false;
	size = head.MaxScreenSize;
	parts.clear();
	for (uint32 i = 0; i < head.ModelCount; ++i)
	{
		W3dHLodSubObjectStruct part;
		if (!p.next() || p.id != W3D_CHUNK_HLOD_SUB_OBJECT || !p.read(part)) return false;
		parts.push_back({std::string(part.Name, strnlen(part.Name, sizeof part.Name)), (int)part.BoneIndex});
	}
	return true;
}

bool Figure::load(const Piece &file)
{
	const auto read = [&]
	{
		Pieces p = file.inside();
		W3dHLodHeaderStruct head;
		if (!p.next() || p.id != W3D_CHUNK_HLOD_HEADER || !p.read(head) || !head.LodCount) return false;
		name.assign(head.Name, strnlen(head.Name, W3D_NAME_LEN)); skeleton.assign(head.HierarchyName, strnlen(head.HierarchyName, W3D_NAME_LEN));
		for (uint32 i = 0; i < head.LodCount; ++i)
		{
			if (!p.next() || p.id != W3D_CHUNK_HLOD_LOD_ARRAY) return false;
			levels.push_back({NO_MAX_SCREEN_SIZE, {}});
			readParts(p, levels.back().size, levels.back().parts);
		}
		float size;
		while (p.next()) if (p.id == W3D_CHUNK_HLOD_AGGREGATE_ARRAY) readParts(p, size, added);
		return true;
	};
	return read();
}

// ---- parts

void HLodClass::hang(int at, RenderObjClass *object, int bone)
{
	if ((unsigned)bone >= (unsigned)m_tree.Num_Pivots()) bone = 0;
	object->Set_Container(this);
	m_parts.insert(m_parts.begin() + at, {object, bone});
}

HLodClass::HLodClass(const Figure &figure) : m_name(figure.name)
{
	if (!figure.skeleton.empty()) if (const HTreeClass *tree = WW3DAssetManager::Get_Instance()->Get_HTree(figure.skeleton.c_str())) m_tree = *tree;
	for (const Figure::Level &level : figure.levels)
	{
		for (const Figure::Part &part : level.parts) if (RenderObjClass *object = WW3DAssetManager::Get_Instance()->Create_Render_Obj(part.name.c_str()))
		{
			hang((int)m_parts.size(), object, part.bone);
			object->Set_Transform(m_tree.Get_Transform(m_parts.back().bone));
		}
		m_levels.push_back({(int)m_parts.size(), level.size});
	}
	for (const Figure::Part &part : figure.added) if (RenderObjClass *object = WW3DAssetManager::Get_Instance()->Create_Render_Obj(part.name.c_str()))
	{
		if (part.bone >= 0 && part.bone < m_tree.Num_Pivots()) hang((int)m_parts.size(), object, part.bone);
		else object->Release_Ref();
	}
	begun();
}

HLodClass::HLodClass(const HLodClass &from) : RenderObjClass(), m_name(from.m_name), m_tree(from.m_tree), m_levels(from.m_levels), m_boxPart(from.m_boxPart)
{
	m_parts.reserve(from.m_parts.size());
	for (const Part &part : from.m_parts)
	{
		RenderObjClass *object = part.object->Clone();
		object->Set_Container(this);
		m_parts.push_back({object, part.bone});
	}
	begun();
}

void HLodClass::begun()
{
	while (m_level + 1 < Get_Lod_Count() && m_levels[m_level].size < 1.0f) ++m_level; // the first for a model that fills the screen
	Set_Sub_Object_Transforms_Dirty(true);
	Update_Sub_Object_Bits();
	Update_Obj_Space_Bounding_Volumes();
}

HLodClass::~HLodClass()
{
	for (const Part &part : m_parts) { part.object->Set_Container(nullptr); part.object->Release_Ref(); }
	REF_PTR_RELEASE(m_motion);
}

int HLodClass::Remove_Sub_Object(RenderObjClass *object)
{
	int i = 0;
	while (i < (int)m_parts.size() && m_parts[i].object != object) ++i;
	if (!object || i == (int)m_parts.size()) return 0;
	const bool seen = shown(i);
	m_parts.erase(m_parts.begin() + i);
	for (Level &level : m_levels) if (level.end > i) --level.end;
	object->Set_Container(nullptr);
	if (seen && Is_In_Scene()) object->Notify_Removed(Scene);
	object->Release_Ref();
	Update_Sub_Object_Bits();
	Update_Obj_Space_Bounding_Volumes();
	return 1;
}

int HLodClass::Get_Num_Sub_Objects_On_Bone(int bone) const
{
	return (int)std::count_if(m_parts.begin(), m_parts.end(), [bone](const Part &p) { return p.bone == bone; });
}

RenderObjClass *HLodClass::Get_Sub_Object_On_Bone(int i, int bone) const
{
	for (const Part &part : m_parts) if (part.bone == bone && i-- == 0) { part.object->Add_Ref(); return part.object; }
	return nullptr;
}

int HLodClass::Get_Sub_Object_Bone_Index(RenderObjClass *object) const
{
	for (const Part &part : m_parts) if (part.object == object) return part.bone;
	return 0;
}

int HLodClass::Add_Sub_Object_To_Bone(RenderObjClass *object, int bone)
{
	if (bone < 0 || bone >= m_tree.Num_Pivots()) return 0;
	object->Add_Ref();
	object->Set_Animation_Hidden(!m_tree.Get_Visibility(bone));
	hang((int)m_parts.size(), object, bone);
	Update_Sub_Object_Bits();
	Update_Obj_Space_Bounding_Volumes();
	m_posed = false;
	Set_Sub_Object_Transforms_Dirty(true);
	if (Is_In_Scene()) object->Notify_Added(Scene);
	return 1;
}

// ---- places

void HLodClass::Set_Transform(const Matrix3D &m)
{
	RenderObjClass::Set_Transform(m);
	m_posed = false;
	Set_Sub_Object_Transforms_Dirty(true);
}

void HLodClass::Set_Position(const Vector3 &v)
{
	RenderObjClass::Set_Position(v);
	m_posed = false;
	Set_Sub_Object_Transforms_Dirty(true);
}

void HLodClass::Notify_Added(SceneClass *scene)
{
	RenderObjClass::Notify_Added(scene);
	for (int i = 0; i < (int)m_parts.size(); ++i) if (shown(i)) m_parts[i].object->Notify_Added(scene);
}

void HLodClass::Notify_Removed(SceneClass *scene)
{
	for (int i = 0; i < (int)m_parts.size(); ++i) if (shown(i)) m_parts[i].object->Notify_Removed(scene);
	RenderObjClass::Notify_Removed(scene);
}

bool HLodClass::Cast_Ray(RayCollisionTestClass &ray)
{
	if (Are_Sub_Object_Transforms_Dirty()) Update_Sub_Object_Transforms();
	bool hit = false;
	for (int i = begin(Get_Lod_Count() - 1); i < (int)m_parts.size(); ++i) hit |= m_parts[i].object->Cast_Ray(ray); // the finest level
	return hit;
}

void HLodClass::Get_Obj_Space_Bounding_Box(AABoxClass &box) const
{
	const int last = Get_Lod_Count() - 1;
	if (m_boxPart < 0 || m_boxPart >= Get_Lod_Model_Count(last)) box = m_box;
	else
	{
		const Part &part = m_parts[begin(last) + m_boxPart];
		const BoxPart *from = (const BoxPart *)part.object;
		const Matrix3D place = m_tree.one(part.bone, Get_Transform(), m_motion, m_motion ? frameNow(nullptr) : 0);
		Matrix3D back, here;
		Get_Transform().Get_Orthogonal_Inverse(back);
		Matrix3D::Multiply(back, place, &here);
		here.Transform_Center_Extent_AABox(from->center, from->extent, &box.Center, &box.Extent);
	}
}

void HLodClass::Get_Obj_Space_Bounding_Sphere(SphereClass &sphere) const
{
	AABoxClass box; Get_Obj_Space_Bounding_Box(box);
	sphere.Center = box.Center;
	sphere.Radius = box.Extent.Length();
}

const SphereClass &HLodClass::Get_Bounding_Sphere() const
{
	if (m_boxPart < 0) return RenderObjClass::Get_Bounding_Sphere();
	SphereClass sphere; Get_Obj_Space_Bounding_Sphere(sphere);
	Get_Transform().mulVector3(sphere.Center, CachedBoundingSphere.Center);
	CachedBoundingSphere.Radius = sphere.Radius;
	return CachedBoundingSphere;
}

void HLodClass::Update_Obj_Space_Bounding_Volumes()
{
	const int last = Get_Lod_Count() - 1, first = begin(last), count = Get_Lod_Model_Count(last);
	if (m_boxPart >= count || (m_boxPart >= 0 && m_parts[first + m_boxPart].object->Class_ID() != CLASSID_OBBOX)) m_boxPart = -1;
	for (int i = count; i-- > 0 && m_boxPart < 0;) if (m_parts[first + i].object->Class_ID() == CLASSID_OBBOX)
	{
		const char *name = m_parts[first + i].object->Get_Name(), *dot = strchr(name, '.');
		if (stricmp(dot ? dot + 1 : name, "BOUNDINGBOX") == 0) m_boxPart = i;
	}
	if (m_parts.empty())
	{
		m_box.Center.Set(0, 0, 0); m_box.Extent.Set(0, 0, 0);
		return;
	}
	m_tree.Base_Update(Matrix3D(true));
	AABoxClass box;
	MinMaxAABoxClass around;
	for (size_t i = 0; i < m_parts.size(); ++i)
	{
		const Matrix3D &place = m_tree.Get_Transform(m_parts[i].bone);
		m_parts[i].object->Get_Obj_Space_Bounding_Box(box);
		if (i == 0) { around.Init(box); around.Transform(place); continue; }
		box.Transform(place);
		around.Add_Box(box);
	}
	m_box = around;
	Invalidate_Cached_Bounding_Volumes();
	m_posed = false;
	if (RenderObjClass *whole = Get_Container()) whole->Update_Obj_Space_Bounding_Volumes();
}

void HLodClass::Scale(float by)
{
	if (by == 1.0f) return;
	for (const Part &part : m_parts) part.object->Scale(by);
	m_tree.Scale(by);
	m_posed = false;
	if (RenderObjClass *whole = Get_Container()) whole->Update_Obj_Space_Bounding_Volumes();
}

void HLodClass::Set_User_Data(void *data, bool all)
{
	RenderObjClass::Set_User_Data(data);
	if (all) for (const Part &part : m_parts) part.object->Set_User_Data(data, all);
}

// ---- bones and animation

const Matrix3D &HLodClass::Get_Bone_Transform(int bone)
{
	Validate_Transform();
	if (!m_posed) Update_Sub_Object_Transforms();
	return m_tree.Get_Transform(bone);
}

void HLodClass::Capture_Bone(int bone)
{
	m_tree.Capture_Bone(bone);
}

void HLodClass::Control_Bone(int bone, const Matrix3D &by, bool worldTranslation)
{
	m_tree.Control_Bone(bone, by, worldTranslation);
	m_posed = false;
}

void HLodClass::Friend_Set_Hierarchy_Valid(bool valid)
{
	m_posed = valid;
}

void HLodClass::Set_Animation(HAnimClass *motion, float frame, int mode)
{
	REF_PTR_SET(m_motion, motion);
	if (motion)
	{
		m_frame = frame; m_mode = mode; m_speed = 1;
		m_since = WW3D::Get_Logic_Time_Milliseconds();
		m_direction = mode < ANIM_MODE_LOOP_BACKWARDS ? 1.0f : -1.0f;
	}
	m_posed = false;
	Set_Sub_Object_Transforms_Dirty(true);
}

void HLodClass::Set_Animation_Frame_Rate_Multiplier(float speed)
{
	m_speed = speed;
}

float HLodClass::frameNow(float *direction) const
{
	float frame = m_frame;
	if (m_mode == ANIM_MODE_MANUAL) return frame;
	const float passed = (float)(WW3D::Get_Logic_Time_Milliseconds() - m_since);
	const float moved = m_motion->Get_Frame_Rate() * m_speed * m_direction * passed;
	frame += moved * 0.001f;
	const int last = m_motion->Get_Num_Frames() - 1;
	switch (m_mode)
	{
		case ANIM_MODE_ONCE: if (frame >= last) frame = (float)last; break;
		case ANIM_MODE_LOOP: if (frame >= last) { frame -= last; if (frame >= last) frame = 0; } break;
		case ANIM_MODE_ONCE_BACKWARDS: if (frame < 0) frame = 0; break;
		case ANIM_MODE_LOOP_BACKWARDS: if (frame < 0) { frame += last; if (frame < 0) frame = (float)last; } break;
		case ANIM_MODE_LOOP_PINGPONG:
			if (m_direction >= 1.0f ? frame < last : frame >= 0) break;
			if (m_direction >= 1.0f) { frame = last * 2 - frame; if (frame >= last - 1) frame = (float)last; }
			else { frame = -frame; if (frame >= last) frame = 0; }
			if (direction) *direction = m_direction * -1.0f;
			break;
		default: break;
	}
	return frame;
}

void HLodClass::Update_Sub_Object_Transforms()
{
	if (m_motion)
	{
		if (m_mode != ANIM_MODE_MANUAL)
		{
			float direction = m_direction;
			m_frame = frameNow(&direction);
			m_direction = direction;
			m_since = WW3D::Get_Logic_Time_Milliseconds();
		}
		m_tree.Anim_Update(Transform, m_motion, m_frame);
	}
	else m_tree.Base_Update(Transform);
	m_posed = true;
	for (const Part &part : m_parts)
	{
		part.object->Set_Transform(m_tree.Get_Transform(part.bone));
		part.object->Set_Animation_Hidden(!m_tree.Get_Visibility(part.bone));
		part.object->Update_Sub_Object_Transforms();
	}
	Set_Sub_Object_Transforms_Dirty(false);
}

HAnimClass *HLodClass::Peek_Animation_And_Info(float &frame, int &frames, int &mode, float &speed)
{
	if (!m_motion) return nullptr;
	frame = m_frame; frames = m_motion->Get_Num_Frames(); mode = m_mode; speed = m_speed;
	return m_motion;
}

bool HLodClass::Is_Animation_Complete() const
{
	if (!m_motion) return false;
	return (m_mode == ANIM_MODE_ONCE && m_frame == m_motion->Get_Num_Frames() - 1) || (m_mode == ANIM_MODE_ONCE_BACKWARDS && m_frame == 0);
}
