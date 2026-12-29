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
// Coldwake: the bones of a model. Replaces the inside of EA's HTreeClass and PivotClass.
// Names, parents and rest places exist once for all copies; a copy has only where its bones are now.
#pragma once

#include "models/models.h"
#include "WWMath/matrix3d.h"
#include <memory>
#include <string>
#include <vector>

class HAnimClass;
class OldHTreeClass;

class HTreeClass
{
public:
	HTreeClass(); // one bone
	bool load(const models::Piece &file); // no: the file is broken

	const char *Get_Name() const { return m_rest->name.c_str(); }
	int Num_Pivots() const { return (int)m_now.size(); }
	int Get_Bone_Index(const char *name) const; // 0 when there is none
	const char *Get_Bone_Name(int bone) const { return m_rest->bones[bone].name; }
	int Get_Parent_Index(int bone) const { const int p = m_rest->bones[bone].parent; return p < 0 ? 0 : p; }
	const Matrix3D &Get_Transform(int bone) const { return m_now[bone].place; }
	bool Get_Visibility(int bone) const { return m_now[bone].visible; }

	void Base_Update(const Matrix3D &root);                                    // at rest
	void Anim_Update(const Matrix3D &root, HAnimClass *motion, float frame);   // as the animation says
	void Capture_Bone(int bone);                                               // from now on the bone is always seen, and is moved by:
	void Control_Bone(int bone, const Matrix3D &by, bool worldTranslation);
	Matrix3D one(int bone, const Matrix3D &root, HAnimClass *motion, float frame) const; // where a bone would be, without what was captured; no motion: at rest
	void Scale(float by);

	// EA's bones, for ZHE_OLD and ZHE_COMPARE
	const OldHTreeClass *old() const { return m_rest->old.get(); }
	void take(const OldHTreeClass &old);
	void sameAs(const OldHTreeClass &old, const char *when) const;

private:
	struct Bone { char name[17]; int parent; Matrix3D place; };
	struct Rest { std::string name; std::vector<Bone> bones; float scale = 1; std::shared_ptr<OldHTreeClass> old; };
	struct Now { Matrix3D place; bool visible; };
	struct Held { int bone; bool worldTranslation; Matrix3D by; };
	void hold(int bone); // applies what was captured
	std::shared_ptr<const Rest> m_rest;
	std::vector<Now> m_now;
	std::vector<Held> m_held;
};
