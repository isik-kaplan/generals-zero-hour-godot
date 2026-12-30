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

// Coldwake: a vehicle on chains.
#include "Common/GlobalData.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "W3DDevice/GameClient/Module/W3DTankDraw.h"
#include "WW3D2/ww3d.h"

W3DTankDrawModuleData::W3DTankDrawModuleData()
{
	m_treads.debris[0] = "TrackDebrisDirtLeft"; // where the game's files name none
	m_treads.debris[1] = "TrackDebrisDirtRight";
}

void W3DTankDrawModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	W3DModelDrawModuleData::buildFieldParse(p);
	p.add(models::TreadSettings::fields(), offsetof(W3DTankDrawModuleData, m_treads));
}

W3DTankDraw::W3DTankDraw(Thing *thing, const ModuleData *moduleData) : W3DModelDraw(thing, moduleData) {}
W3DTankDraw::~W3DTankDraw() {}

void W3DTankDraw::setHidden(Bool hidden)
{
	W3DModelDraw::setHidden(hidden);
	if (hidden) m_treads.stop();
}

void W3DTankDraw::setFullyObscuredByShroud(Bool obscured)
{
	if (obscured && !getFullyObscuredByShroud()) m_treads.stop();
	W3DModelDraw::setFullyObscuredByShroud(obscured);
}

void W3DTankDraw::onRenderObjRecreated()
{
	m_known = getRenderObject();
	m_treads.find(m_known, getW3DTankDrawModuleData()->m_treads);
}

void W3DTankDraw::doDrawModule(const Matrix3D *transform)
{
	W3DModelDraw::doDrawModule(transform);
	if (WW3D::Get_Sync_Frame_Time() == 0) return; // the numbers are meant for each step of the game
	Object *object = getDrawable()->getObject();
	if (!object || !getRenderObject()) return;
	if (getRenderObject() != m_known) onRenderObjRecreated();
	PhysicsBehavior *physics = object->getPhysics();
	if (!physics) return;
	m_treads.draw(getW3DTankDrawModuleData()->m_treads, getDrawable(), object, physics, getDrawable()->isDrawableEffectivelyHidden() || getFullyObscuredByShroud(), TRUE);
}

void W3DTankDraw::crc(Xfer *xfer) { W3DModelDraw::crc(xfer); }

void W3DTankDraw::xfer(Xfer *xfer)
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	W3DModelDraw::xfer(xfer);
}

void W3DTankDraw::loadPostProcess()
{
	W3DModelDraw::loadPostProcess();
}
