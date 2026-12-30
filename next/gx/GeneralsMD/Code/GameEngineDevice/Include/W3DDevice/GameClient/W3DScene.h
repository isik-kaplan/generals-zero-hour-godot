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

// Coldwake: what is shown of a battle: things, and lights that are there for a while. Derived from EA's W3DScene.
#pragma once

#include "W3DDevice/GameClient/W3DDynamicLight.h"
#include "WW3D2/scene.h"
#include <list>

class CameraClass;
class LineSegClass;

class RTS3DScene : public SceneClass
{
public:
	RenderObjClass *castRay(const LineSegClass &ray, int kinds) const; // the first thing of these kinds that the ray meets, among those the camera sees
	void Visibility_Check(const CameraClass *camera); // which things it sees, which could cover others and which could be covered

	W3DDynamicLight *getADynamicLight(); // one that is out, or a new one; it stays as long as the scene
	std::list<W3DDynamicLight> &getDynamicLights() { return m_lights; }

private:
	std::list<W3DDynamicLight> m_lights;
};
