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

// Coldwake: things that stand in the world. Derived from EA's rendobj.cpp.
#include "rendobj.h"
#include "scene.h"

RenderObjClass::RenderObjClass(const RenderObjClass &from) : RefCountClass(), Transform(from.Transform), CachedBoundingSphere(from.CachedBoundingSphere), m_bounded(from.m_bounded),
	m_moved(from.m_moved), m_kinds(from.m_kinds), m_hidden(from.m_hidden), m_hiddenNow(from.m_hiddenNow), m_seen(from.m_seen) {}

bool RenderObjClass::Remove()
{
	if (m_whole) m_whole->Remove_Sub_Object(this);
	else if (m_scene) m_scene->Remove_Render_Object(this);
	else return false;
	return true;
}

void RenderObjClass::Validate_Transform() const
{
	RenderObjClass *whole = m_whole;
	if (!whole) return;
	bool moved = whole->m_moved;
	for (; whole->m_whole; whole = whole->m_whole) moved |= whole->m_moved;
	if (moved) whole->Update_Sub_Object_Transforms();
}

RenderObjClass *RenderObjClass::Get_Sub_Object_By_Name(const char *name, int *index) const
{
	for (const bool whole : {true, false}) for (int i = 0; i < Get_Num_Sub_Objects(); ++i)
	{
		RenderObjClass *part = Get_Sub_Object(i);
		const char *own = part->Get_Name(), *dot = whole ? nullptr : strchr(own, '.');
		if (stricmp(dot ? dot + 1 : own, name) == 0) { if (index) *index = i; return part; }
		part->Release_Ref();
	}
	return nullptr;
}

void RenderObjClass::Update_Sub_Object_Bits()
{
	if (Get_Num_Sub_Objects() == 0) return;
	int kinds = 0;
	for (int i = 0; i < Get_Num_Sub_Objects(); ++i) { RenderObjClass *part = Get_Sub_Object(i); kinds |= part->Get_Collision_Type(); part->Release_Ref(); }
	Set_Collision_Type(kinds);
	if (m_whole) m_whole->Update_Sub_Object_Bits();
}

void RenderObjClass::Update_Cached_Bounding_Volumes() const
{
	Get_Obj_Space_Bounding_Sphere(CachedBoundingSphere);
	Get_Transform().mulVector3(CachedBoundingSphere.Center);
	CachedBoundingSphere.Radius = m_scale * CachedBoundingSphere.Radius;
	m_bounded = true;
}

// ---- the scene

void SceneClass::Add_Render_Object(RenderObjClass *object)
{
	if (object->m_scene == this) return;
	object->Add_Ref();
	object->m_scene = this;
	object->m_last = nullptr; object->m_next = m_first;
	if (m_first) m_first->m_last = object;
	m_first = object;
}

void SceneClass::Remove_Render_Object(RenderObjClass *object)
{
	if (object->m_scene != this) return;
	(object->m_last ? object->m_last->m_next : m_first) = object->m_next;
	if (object->m_next) object->m_next->m_last = object->m_last;
	object->m_last = object->m_next = nullptr;
	object->m_scene = nullptr;
	object->Release_Ref();
}
