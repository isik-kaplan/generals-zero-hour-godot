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

// Coldwake: all things that are shown, the newest first. Cut down from EA's scene.h.
#pragma once

#include "WW3D2/rendobj.h"

class SceneClass
{
public:
	SceneClass() = default;
	SceneClass(const SceneClass &) = delete;
	SceneClass &operator=(const SceneClass &) = delete;
	~SceneClass() { clear(); }
	void Add_Render_Object(RenderObjClass *object);
	void Remove_Render_Object(RenderObjClass *object);
	void clear() { while (m_first) Remove_Render_Object(m_first); }
	RenderObjClass *first() const { return m_first; } // then nextInScene

private:
	RenderObjClass *m_first = nullptr;
};
