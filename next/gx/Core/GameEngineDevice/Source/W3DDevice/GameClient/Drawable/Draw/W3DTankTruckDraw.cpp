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

// Coldwake: a vehicle on wheels and chains.
#include "Common/GlobalData.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "W3DDevice/GameClient/Module/W3DTankTruckDraw.h"
#include "WW3D2/ww3d.h"

void W3DTankTruckDrawModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	W3DModelDrawModuleData::buildFieldParse(p);
	p.add(models::WheelSettings::fields(), offsetof(W3DTankTruckDrawModuleData, m_wheels));
	p.add(models::TreadSettings::fields(), offsetof(W3DTankTruckDrawModuleData, m_treads));
}

W3DTankTruckDraw::W3DTankTruckDraw(Thing *thing, const ModuleData *moduleData) : W3DModelDraw(thing, moduleData), m_wheels(thing) {}
W3DTankTruckDraw::~W3DTankTruckDraw() {}

void W3DTankTruckDraw::setHidden(Bool hidden)
{
	W3DModelDraw::setHidden(hidden);
	if (!hidden) return;
	m_wheels.startEffects(FALSE);
	m_treads.stop();
}

void W3DTankTruckDraw::setFullyObscuredByShroud(Bool obscured)
{
	if (obscured && !getFullyObscuredByShroud())
	{
		m_wheels.tossEffects();
		m_treads.stop();
	}
	else if (!obscured && getFullyObscuredByShroud()) m_wheels.makeEffects(getW3DTankTruckDrawModuleData()->m_wheels, getDrawable());
	W3DModelDraw::setFullyObscuredByShroud(obscured);
}

void W3DTankTruckDraw::onRenderObjRecreated()
{
	m_known = getRenderObject();
	m_wheels.find(m_known, getW3DTankTruckDrawModuleData()->m_wheels, TRUE);
	m_treads.find(m_known, getW3DTankTruckDrawModuleData()->m_treads);
}

void W3DTankTruckDraw::doDrawModule(const Matrix3D *transform)
{
	W3DModelDraw::doDrawModule(transform);
	if (!TheGlobalData->m_showClientPhysics) return;
	if (WW3D::Get_Sync_Frame_Time() == 0) return; // the numbers are meant for each step of the game
	Object *object = getDrawable()->getObject();
	if (!object || !getRenderObject()) return;
	if (getRenderObject() != m_known) onRenderObjRecreated();
	PhysicsBehavior *physics = object->getPhysics();
	if (!physics) return;
	const W3DTankTruckDrawModuleData *data = getW3DTankTruckDrawModuleData();
	m_wheels.draw(data->m_wheels, getRenderObject(), getDrawable(), object, physics);
	m_treads.draw(data->m_treads, getDrawable(), object, physics, getDrawable()->isDrawableEffectivelyHidden() || getFullyObscuredByShroud(), FALSE); // the wheels steer
}

void W3DTankTruckDraw::crc(Xfer *xfer) { W3DModelDraw::crc(xfer); }

void W3DTankTruckDraw::xfer(Xfer *xfer)
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	W3DModelDraw::xfer(xfer);
}

void W3DTankTruckDraw::loadPostProcess()
{
	W3DModelDraw::loadPostProcess();
	m_wheels.tossEffects();
}
