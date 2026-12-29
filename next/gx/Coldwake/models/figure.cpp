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
#include "models/clip.h"
#include "models/old_reader.h"
#include "assetmgr.h"
#include "boxrobj.h"
#include "hlod.h"
#include "predlod.h"
#include "w3d_file.h"
#include "ww3d.h"
#include <algorithm>

using models::Figure;
using models::Piece;
using models::Pieces;

// ---- the file

Figure::~Figure() { delete old; }
RenderObjClass *Figure::Create() { return new HLodClass(*this); }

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
	const bool ok = read();
	if (mode != OURS)
	{
		OldReader reader(file);
		old = new OldHLodDefClass;
		const bool was = old->Load_W3D(reader.load) == WW3D_ERROR_OK;
		if (was != ok) differs("model %s is read: %d, before %d", name.c_str(), ok, was);
	}
	return ok;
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
		m_levels.push_back({(int)m_parts.size(), level.size, 0, 0, 0});
	}
	for (const Figure::Part &part : figure.added) if (RenderObjClass *object = WW3DAssetManager::Get_Instance()->Create_Render_Obj(part.name.c_str()))
	{
		if (part.bone >= 0 && part.bone < m_tree.Num_Pivots()) { object->Set_LOD_Bias(m_bias); hang((int)m_parts.size(), object, part.bone); }
		else object->Release_Ref();
	}
	if (figure.old) m_old = new OldHLodClass(*figure.old);
	begun();
}

HLodClass::HLodClass(const HLodClass &from) : RenderObjClass(), m_name(from.m_name), m_tree(from.m_tree), m_levels(from.m_levels), m_bias(from.m_bias), m_boxPart(from.m_boxPart)
{
	m_parts.reserve(from.m_parts.size());
	for (const Part &part : from.m_parts)
	{
		RenderObjClass *object = part.object->Clone();
		object->Set_Container(this);
		m_parts.push_back({object, part.bone});
	}
	if (from.m_old) { from.hideTwin(); m_old = new OldHLodClass(*from.m_old); }
	begun();
}

void HLodClass::begun()
{
	Recalculate_Static_LOD_Factors();
	chooseLevel(1.0f);
	Set_Sub_Object_Transforms_Dirty(true);
	Update_Sub_Object_Bits();
	Update_Obj_Space_Bounding_Volumes();
	if (models::mode == models::COMPARE)
	{
		const int n = Get_Lod_Count();
		if (n != m_old->Get_Lod_Count() || Get_Num_Sub_Objects() != m_old->Get_Num_Sub_Objects() || Get_Num_Polys() != m_old->Get_Num_Polys() || m_level != m_old->CurLod || Bits != m_old->Bits) models::differs("%s: levels %d %d, parts %d %d, triangles %d %d, shown level %d %d or kind %x %x", Get_Name(), n, m_old->Get_Lod_Count(), Get_Num_Sub_Objects(), m_old->Get_Num_Sub_Objects(), Get_Num_Polys(), m_old->Get_Num_Polys(), m_level, m_old->CurLod, (unsigned)Bits, (unsigned)m_old->Bits);
		std::vector<float> value(n + 1), cost(n), oldValue(n + 1), oldCost(n);
		for (float area : {0.0f, 0.001f, 0.1f, 1.0f, 3.0f})
			if (Calculate_Cost_Value_Arrays(area, value.data(), cost.data()) != m_old->Calculate_Cost_Value_Arrays(area, oldValue.data(), oldCost.data()) || cost != oldCost || value != oldValue) models::differs("%s: what its levels cost", Get_Name());
		for (int i = 0; i < Get_Num_Sub_Objects(); ++i)
		{
			RenderObjClass *was = m_old->Get_Sub_Object(i);
			if (strcmp(was->Get_Name(), m_parts[i].object->Get_Name()) || m_parts[i].bone != m_old->Get_Sub_Object_Bone_Index(was)) models::differs("%s: part %d is %s, before %s", Get_Name(), i, m_parts[i].object->Get_Name(), was->Get_Name());
			was->Release_Ref();
		}
		++models::compared[models::FIGURES];
	}
}

// The game hides parts without asking the model, so the twin does not hear of it.
void HLodClass::hideTwin() const
{
	for (int i = 0; i < Get_Num_Sub_Objects(); ++i)
	{
		RenderObjClass *twin = m_old->Get_Sub_Object(i);
		twin->Set_Hidden(m_parts[i].object->Is_Hidden());
		twin->Release_Ref();
	}
}

HLodClass::~HLodClass()
{
	for (const Part &part : m_parts) { part.object->Set_Container(nullptr); part.object->Release_Ref(); }
	REF_PTR_RELEASE(m_motion);
	REF_PTR_RELEASE(m_old);
}

int HLodClass::Get_Num_Polys() const
{
	int count = 0;
	for (int i = 0; i < (int)m_parts.size(); ++i) if (shown(i) && m_parts[i].object->Is_Not_Hidden_At_All()) count += m_parts[i].object->Get_Num_Polys();
	return count;
}

int HLodClass::Remove_Sub_Object(RenderObjClass *object)
{
	int i = 0;
	while (i < (int)m_parts.size() && m_parts[i].object != object) ++i;
	if (!object || i == (int)m_parts.size()) return 0;
	const bool seen = shown(i);
	if (m_old) { RenderObjClass *was = m_old->Get_Sub_Object(i); m_old->Remove_Sub_Object(was); was->Release_Ref(); }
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
	if (m_old) { RenderObjClass *twin = object->Clone(); m_old->Add_Sub_Object_To_Bone(twin, bone); twin->Release_Ref(); }
	object->Set_LOD_Bias(m_bias);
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
	if (m_old) m_old->Set_Transform(m);
}

void HLodClass::Set_Position(const Vector3 &v)
{
	RenderObjClass::Set_Position(v);
	m_posed = false;
	Set_Sub_Object_Transforms_Dirty(true);
	if (m_old) m_old->Set_Position(v);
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
	if (models::mode == models::OLD) { m_old->Get_Obj_Space_Bounding_Box(box); return; }
	const int last = Get_Lod_Count() - 1;
	if (m_boxPart < 0 || m_boxPart >= Get_Lod_Model_Count(last)) box = m_box;
	else
	{
		const Part &part = m_parts[begin(last) + m_boxPart];
		OBBoxRenderObjClass *from = (OBBoxRenderObjClass *)part.object;
		const Matrix3D place = m_tree.one(part.bone, Get_Transform(), m_motion, m_motion ? frameNow(nullptr) : 0);
		Matrix3D back, here;
		Get_Transform().Get_Orthogonal_Inverse(back);
		Matrix3D::Multiply(back, place, &here);
		here.Transform_Center_Extent_AABox(from->Get_Local_Center(), from->Get_Local_Extent(), &box.Center, &box.Extent);
	}
	if (!m_old) return;
	AABoxClass was; m_old->Get_Obj_Space_Bounding_Box(was);
	if (!models::sameBits(&was.Center, &box.Center, 12) || !models::sameBits(&was.Extent, &box.Extent, 12)) models::differs("the box around %s", Get_Name());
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
	if (m_old) m_old->Scale(by);
	for (const Part &part : m_parts) part.object->Scale(by);
	m_tree.Scale(by);
	m_posed = false;
	if (RenderObjClass *whole = Get_Container()) whole->Update_Obj_Space_Bounding_Volumes();
}

void HLodClass::Set_Hidden(int hidden)
{
	for (int i = firstAdded(); i < (int)m_parts.size(); ++i) if (m_parts[i].object->Class_ID() == CLASSID_PARTICLEEMITTER) m_parts[i].object->Set_Hidden(hidden);
	RenderObjClass::Set_Hidden(hidden);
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
	if (m_old) m_old->Capture_Bone(bone);
}

void HLodClass::Control_Bone(int bone, const Matrix3D &by, bool worldTranslation)
{
	m_tree.Control_Bone(bone, by, worldTranslation);
	m_posed = false;
	if (m_old) m_old->Control_Bone(bone, by, worldTranslation);
}

void HLodClass::Friend_Set_Hierarchy_Valid(bool valid)
{
	m_posed = valid;
	if (m_old) m_old->Friend_Set_Hierarchy_Valid(valid);
}

void HLodClass::Set_Animation(HAnimClass *motion, float frame, int mode)
{
	if (m_old) m_old->Set_Animation(motion ? static_cast<models::Clip *>(motion)->old() : nullptr, frame, mode);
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
	if (m_old) m_old->Set_Animation_Frame_Rate_Multiplier(speed);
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
	if (m_old)
	{
		m_old->Update_Sub_Object_Transforms();
		if (models::mode == models::OLD) { m_tree.take(*m_old->HTree); if (m_motion) m_frame = m_old->ModeAnim.Frame; }
	}
	m_posed = true;
	for (const Part &part : m_parts)
	{
		part.object->Set_Transform(m_tree.Get_Transform(part.bone));
		part.object->Set_Animation_Hidden(!m_tree.Get_Visibility(part.bone));
		part.object->Update_Sub_Object_Transforms();
	}
	Set_Sub_Object_Transforms_Dirty(false);
	if (models::mode == models::COMPARE) sameAs(m_motion ? m_motion->Get_Name() : "at rest");
}

void HLodClass::sameAs(const char *when) const
{
	m_tree.sameAs(*m_old->HTree, when);
	if (m_motion && (!models::sameBits(&m_frame, &m_old->ModeAnim.Frame, 4) || m_direction != m_old->ModeAnim.animDirection)) models::differs("%s, %s: frame %.9g, before %.9g", Get_Name(), when, m_frame, m_old->ModeAnim.Frame);
	for (int i = 0; i < Get_Num_Sub_Objects(); ++i)
	{
		RenderObjClass *was = m_old->Get_Sub_Object(i), *is = m_parts[i].object;
		if (!models::sameBits(&was->Get_Transform(), &m_tree.Get_Transform(m_parts[i].bone), sizeof(Matrix3D)) || !was->Is_Animation_Hidden() != !is->Is_Animation_Hidden()) models::differs("%s, %s: where part %s is", Get_Name(), when, is->Get_Name());
		was->Release_Ref();
	}
	if (++models::compared[models::POSES] % 200000 == 0) models::report(); // the test programs end without the report at the end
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

// ---- detail levels: the more of the screen a model fills, the finer

void HLodClass::Recalculate_Static_LOD_Factors()
{
	for (int l = 0; l < Get_Lod_Count(); ++l)
	{
		int polygons = 0;
		for (int i = begin(l); i < m_levels[l].end; ++i) if (m_parts[i].object->Is_Not_Hidden_At_All()) polygons += m_parts[i].object->Get_Num_Polys();
		m_levels[l].polygons = polygons ? (float)polygons : 0.000001f;
		m_levels[l].benefit = polygons ? 1 - (0.5f / (polygons * polygons)) : 0.0f;
	}
	if (m_old) { hideTwin(); m_old->Recalculate_Static_LOD_Factors(); }
}

int HLodClass::Calculate_Cost_Value_Arrays(float area, float *values, float *costs) const
{
	const int count = Get_Lod_Count();
	for (int l = 0; l < count; ++l) costs[l] = m_levels[l].polygons + 0.0f * area;
	int least = 0;
	for (; least < count && m_levels[least].size < area; ++least) values[least] = AT_MIN_LOD;
	if (least >= count) least = count - 1; else values[least] = AT_MIN_LOD;
	for (int l = least + 1; l < count; ++l) values[l] = (m_levels[l].benefit * area * m_bias) / costs[l];
	values[count] = AT_MAX_LOD;
	return least;
}

void HLodClass::chooseLevel(float area)
{
	std::vector<float> values(m_levels.size() + 1), costs(m_levels.size());
	const int least = Calculate_Cost_Value_Arrays(area, values.data(), costs.data());
	for (size_t l = 0; l < m_levels.size(); ++l) m_levels[l].cost = costs[l];
	if (m_level < least) Set_LOD_Level(least);
}

void HLodClass::Prepare_LOD(CameraClass &camera)
{
	if (!Is_Not_Hidden_At_All()) return;
	if (Get_Lod_Count() > 1)
	{
		chooseLevel(Get_Screen_Size(camera));
		PredictiveLODOptimizerClass::Add_Object(this);
	}
	else PredictiveLODOptimizerClass::Add_Cost(Get_Cost());
	for (int i = firstAdded(); i < (int)m_parts.size(); ++i) if (m_parts[i].object->Is_Not_Hidden_At_All()) m_parts[i].object->Prepare_LOD(camera);
}

void HLodClass::Set_LOD_Level(int level)
{
	level = std::min(Get_Lod_Count() - 1, std::max(level, 0));
	if (level == m_level) return;
	if (Is_In_Scene()) for (int i = begin(m_level); i < m_levels[m_level].end; ++i) m_parts[i].object->Notify_Removed(Scene);
	m_level = level;
	if (Is_In_Scene()) for (int i = begin(m_level); i < m_levels[m_level].end; ++i) m_parts[i].object->Notify_Added(Scene);
	if (m_old) m_old->Set_LOD_Level(level);
}

void HLodClass::Set_LOD_Bias(float bias)
{
	m_bias = std::max(0.0f, bias);
	for (int i = firstAdded(); i < (int)m_parts.size(); ++i) m_parts[i].object->Set_LOD_Bias(m_bias);
	if (m_old) m_old->Set_LOD_Bias(bias);
}
