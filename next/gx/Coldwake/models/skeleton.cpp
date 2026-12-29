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
// Coldwake: the bones of a model. Derived from EA's htree.cpp and pivot.cpp.
#include "models/skeleton.h"
#include "models/clip.h"
#include "models/old_reader.h"
#include "htree.h"
#include "w3d_file.h"
#include "WWMath/quat.h"

static std::shared_ptr<OldHTreeClass> oldDefault()
{
	if (models::mode == models::OURS) return nullptr;
	std::shared_ptr<OldHTreeClass> old(new OldHTreeClass);
	old->Init_Default();
	return old;
}

HTreeClass::HTreeClass()
{
	std::shared_ptr<Rest> rest(new Rest);
	rest->bones.push_back({"RootTransform", -1, Matrix3D(true)});
	rest->old = oldDefault();
	m_rest = rest;
	m_now.assign(1, {Matrix3D(true), true});
}

bool HTreeClass::load(const models::Piece &file)
{
	std::shared_ptr<OldHTreeClass> old;
	if (models::mode != models::OURS)
	{
		models::OldReader reader(file);
		old.reset(new OldHTreeClass);
		if (old->Load_W3D(reader.load) != OldHTreeClass::OK) old = nullptr;
	}
	std::shared_ptr<Rest> rest(new Rest);
	const auto read = [&]
	{
		models::Pieces p = file.inside();
		W3dHierarchyStruct head;
		if (!p.next() || p.id != W3D_CHUNK_HIERARCHY_HEADER || !p.read(head)) return false;
		const bool addRoot = head.Version < W3D_MAKE_VERSION(3, 0); // old files leave it out
		rest->name.assign(head.Name, strnlen(head.Name, W3D_NAME_LEN));
		const int count = (int)head.NumPivots + addRoot;
		if (count < 1) return false;
		while (p.next()) if (p.id == W3D_CHUNK_PIVOTS)
		{
			rest->bones.clear();
			if (addRoot) rest->bones.push_back({"RootTransform", -1, Matrix3D(true)});
			for (uint32 i = 0; (int)rest->bones.size() < count; ++i)
			{
				W3dPivotStruct from; if (!p.read(from, i * sizeof from)) return false;
				Bone b = {"", (int)from.ParentIdx + addRoot, Matrix3D(true)};
				memcpy(b.name, from.Name, W3D_NAME_LEN);
				b.place.Translate(Vector3(from.Translation.X, from.Translation.Y, from.Translation.Z));
				Matrix3D turn;
				b.place.postMul(Build_Matrix3D(Quaternion(from.Rotation.Q[0], from.Rotation.Q[1], from.Rotation.Q[2], from.Rotation.Q[3]), turn));
				if (b.parent >= count || (b.parent < 0 && i + addRoot > 0)) return false;
				rest->bones.push_back(b);
			}
		}
		return !rest->bones.empty();
	};
	const bool ok = read();
	if (models::mode != models::OURS && ok != (old != nullptr)) models::differs("a skeleton is read: %d, before %d", ok, old != nullptr);
	if (!ok) return false;
	rest->old = old;
	m_rest = rest;
	m_now.assign(rest->bones.size(), {Matrix3D(true), true});
	if (old) { if (models::mode == models::OLD) take(*old); else { sameAs(*old, "when it is read"); ++models::compared[models::TREES]; } }
	return true;
}

int HTreeClass::Get_Bone_Index(const char *name) const
{
	const std::vector<Bone> &bones = m_rest->bones;
	for (size_t i = 0; i < bones.size(); ++i) if (stricmp(bones[i].name, name) == 0) return (int)i;
	return 0;
}

void HTreeClass::hold(int bone)
{
	for (const Held &h : m_held) if (h.bone == bone)
	{
		Matrix3D &place = m_now[bone].place;
		if (!h.worldTranslation) { place.postMul(h.by); return; }
		Matrix3D turn = h.by;
		turn.Set_Translation(Vector3(0, 0, 0));
		place.postMul(turn);
		place.Adjust_Translation(h.by.Get_Translation());
	}
}

void HTreeClass::Base_Update(const Matrix3D &root)
{
	const Bone *bones = m_rest->bones.data();
	m_now[0] = {root, true};
	for (size_t i = 1; i < m_now.size(); ++i)
	{
		Matrix3D::Multiply(m_now[bones[i].parent].place, bones[i].place, &m_now[i].place);
		m_now[i].visible = true;
		if (!m_held.empty()) hold((int)i);
	}
}

void HTreeClass::Anim_Update(const Matrix3D &root, HAnimClass *motion, float frame)
{
	const models::Clip &clip = *static_cast<models::Clip *>(motion);
	const Bone *bones = m_rest->bones.data();
	const size_t moving = std::max(clip.Get_Num_Pivots(), 0); // the rest of the bones follow their parents
	m_now[0] = {root, true};
	for (size_t i = 1; i < m_now.size(); ++i)
	{
		Now &now = m_now[i];
		Matrix3D::Multiply(m_now[bones[i].parent].place, bones[i].place, &now.place);
		if (i < moving)
		{
			Vector3 move; Quaternion q; Matrix3D turn;
			clip.Get_Translation(move, (int)i, frame);
			now.place.Translate(move * m_rest->scale);
			clip.Get_Orientation(q, (int)i, frame);
			Build_Matrix3D(q, turn);
			now.place.postMul(turn);
			now.visible = clip.visible((int)i, frame);
		}
		if (m_held.empty()) continue;
		hold((int)i);
		for (const Held &h : m_held) if (h.bone == (int)i) now.visible = true;
	}
}

Matrix3D HTreeClass::one(int bone, const Matrix3D &root, HAnimClass *motion, float frame) const
{
	Matrix3D place(true);
	if (bone < 0 || bone >= Num_Pivots()) return place;
	const Bone *bones = m_rest->bones.data();
	for (int i = bone; bones[i].parent >= 0; i = bones[i].parent)
	{
		Matrix3D moved(true), here;
		if (motion)
		{
			motion->Get_Transform(moved, i, frame);
			Vector3 move; moved.Get_Translation(&move);
			moved.Set_Translation(move * m_rest->scale);
		}
		Matrix3D::Multiply(bones[i].place, moved, &here);
		place.preMul(here);
	}
	place.preMul(root);
	return place;
}

void HTreeClass::Scale(float by)
{
	if (by == 1.0f) return;
	std::shared_ptr<Rest> rest(new Rest(*m_rest)); // the others keep their size
	for (Bone &b : rest->bones)
	{
		Vector3 at; b.place.Get_Translation(&at);
		at *= by;
		b.place.Set_Translation(at);
	}
	rest->scale *= by;
	m_rest = rest;
}

void HTreeClass::Capture_Bone(int bone)
{
	for (const Held &h : m_held) if (h.bone == bone) return;
	m_held.push_back({bone, false, Matrix3D(true)});
}

void HTreeClass::Control_Bone(int bone, const Matrix3D &by, bool worldTranslation)
{
	for (Held &h : m_held) if (h.bone == bone) { h.by = by; h.worldTranslation = worldTranslation; }
}

void HTreeClass::take(const OldHTreeClass &old)
{
	for (int i = 0; i < Num_Pivots(); ++i) m_now[i] = {old.Get_Transform(i), old.Get_Visibility(i)};
}

void HTreeClass::sameAs(const OldHTreeClass &old, const char *when) const
{
	if (Num_Pivots() != old.Num_Pivots() || strcmp(Get_Name(), old.Get_Name())) models::differs("skeleton %s with %d bones, before %s with %d", Get_Name(), Num_Pivots(), old.Get_Name(), old.Num_Pivots());
	for (int i = 0; i < Num_Pivots(); ++i)
	{
		if (!models::sameBits(&m_now[i].place, &old.Get_Transform(i), sizeof(Matrix3D))) models::differs("where bone %d (%s) of %s is %s", i, Get_Bone_Name(i), Get_Name(), when);
		if (m_now[i].visible != old.Get_Visibility(i)) models::differs("bone %d (%s) of %s is seen %s: %d, before %d", i, Get_Bone_Name(i), Get_Name(), when, m_now[i].visible, old.Get_Visibility(i));
		if (Get_Parent_Index(i) != old.Get_Parent_Index(i) || strcmp(Get_Bone_Name(i), old.Get_Bone_Name(i))) models::differs("name or parent of bone %d of %s", i, Get_Name());
	}
	models::compared[models::BONES] += Num_Pivots();
}
