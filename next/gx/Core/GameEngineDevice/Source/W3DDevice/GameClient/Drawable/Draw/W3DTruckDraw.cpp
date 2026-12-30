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

// Coldwake: a vehicle on wheels.
#include "Common/GlobalData.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "W3DDevice/GameClient/Module/W3DTruckDraw.h"
#include "WW3D2/ww3d.h"
#include <algorithm>

void W3DTruckDrawModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	W3DModelDrawModuleData::buildFieldParse(p);
	p.add(models::WheelSettings::fields(), offsetof(W3DTruckDrawModuleData, m_wheels));
	static const FieldParse table[] =
	{
		{ "CabBone", INI::parseAsciiString, nullptr, offsetof(W3DTruckDrawModuleData, m_cabBoneName) },
		{ "TrailerBone", INI::parseAsciiString, nullptr, offsetof(W3DTruckDrawModuleData, m_trailerBoneName) },
		{ "CabRotationMultiplier", INI::parseReal, nullptr, offsetof(W3DTruckDrawModuleData, m_cabRotationFactor) },
		{ "TrailerRotationMultiplier", INI::parseReal, nullptr, offsetof(W3DTruckDrawModuleData, m_trailerRotationFactor) },
		{ "RotationDamping", INI::parseReal, nullptr, offsetof(W3DTruckDrawModuleData, m_rotationDampingFactor) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(table);
}

W3DTruckDraw::W3DTruckDraw(Thing *thing, const ModuleData *moduleData) : W3DModelDraw(thing, moduleData), m_wheels(thing) {}
W3DTruckDraw::~W3DTruckDraw() {}

void W3DTruckDraw::setHidden(Bool hidden)
{
	W3DModelDraw::setHidden(hidden);
	if (!hidden) return;
	m_wheels.startEffects(FALSE);
}

void W3DTruckDraw::setFullyObscuredByShroud(Bool obscured)
{
	if (obscured && !getFullyObscuredByShroud())
	{
		m_wheels.tossEffects();
	}
	else if (!obscured && getFullyObscuredByShroud()) m_wheels.makeEffects(getW3DTruckDrawModuleData()->m_wheels, getDrawable());
	W3DModelDraw::setFullyObscuredByShroud(obscured);
}

void W3DTruckDraw::onRenderObjRecreated()
{
	const W3DTruckDrawModuleData *data = getW3DTruckDrawModuleData();
	m_known = getRenderObject();
	m_wheels.find(m_known, data->m_wheels, FALSE);
	const Bool segmented = m_known && !data->m_cabBoneName.isEmpty();
	m_cab = segmented ? m_known->Get_Bone_Index(data->m_cabBoneName.str()) : 0;
	m_trailer = segmented ? m_known->Get_Bone_Index(data->m_trailerBoneName.str()) : 0;
}

// The cab turns into the curve, but not beyond where the vehicle is going; the trailer the other way.
void W3DTruckDraw::turnCab(const Object *object)
{
	const TWheelInfo *info = getDrawable()->getWheelInfo();
	if (!m_cab || !info) return;
	const W3DTruckDrawModuleData *data = getW3DTruckDrawModuleData();
	Real wanted = info->m_wheelAngle * data->m_cabRotationFactor;
	AIUpdateInterface *ai = const_cast<Object *>(object)->getAI();
	if (ai && ai->getPath())
	{
		Coord3D next;
		ai->getPath()->peekCachedPointOnPath(next);
		const Real goal = ThePartitionManager->getRelativeAngle2D(object, &next);
		wanted = goal < 0 ? std::min(std::max(wanted, goal), 0.0f) : std::max(std::min(wanted, goal), 0.0f);
	}
	const Real nearer = 1.0f - powf(1.0f - data->m_rotationDampingFactor, logicRateFromBaseRate(1.0f) * WW3D::Get_Sync_Steps());
	m_cabAngle += (wanted - m_cabAngle) * nearer;
	Matrix3D turned(1);
	turned.Rotate_Z(m_cabAngle);
	getRenderObject()->Capture_Bone(m_cab);
	getRenderObject()->Control_Bone(m_cab, turned);
	if (!m_trailer) return;
	m_trailerAngle += (-info->m_wheelAngle * data->m_trailerRotationFactor - m_trailerAngle) * nearer;
	turned.Make_Identity();
	turned.Rotate_Z(m_trailerAngle);
	getRenderObject()->Capture_Bone(m_trailer);
	getRenderObject()->Control_Bone(m_trailer, turned);
}

void W3DTruckDraw::doDrawModule(const Matrix3D *transform)
{
	W3DModelDraw::doDrawModule(transform);
	if (!TheGlobalData->m_showClientPhysics) return;
	if (WW3D::Get_Sync_Frame_Time() == 0) return; // the numbers are meant for each step of the game
	Object *object = getDrawable()->getObject();
	if (!object || !getRenderObject()) return;
	if (getRenderObject() != m_known) onRenderObjRecreated();
	PhysicsBehavior *physics = object->getPhysics();
	if (!physics) return;
	turnCab(object);
	m_wheels.draw(getW3DTruckDrawModuleData()->m_wheels, getRenderObject(), getDrawable(), object, physics);
}

void W3DTruckDraw::crc(Xfer *xfer) { W3DModelDraw::crc(xfer); }

void W3DTruckDraw::xfer(Xfer *xfer)
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	W3DModelDraw::xfer(xfer);
}

void W3DTruckDraw::loadPostProcess()
{
	W3DModelDraw::loadPostProcess();
	m_wheels.tossEffects();
}
