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

// Coldwake: a vehicle on wheels, also with a cab and a trailer that turn. EA's W3DTruckDraw, shortened.
#pragma once

#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "models/wheels.h"

class W3DTruckDrawModuleData : public W3DModelDrawModuleData
{
public:
	models::WheelSettings m_wheels;
	AsciiString m_cabBoneName, m_trailerBoneName;
	Real m_cabRotationFactor = 0.0f, m_trailerRotationFactor = 0.0f, m_rotationDampingFactor = 0.0f;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class W3DTruckDraw : public W3DModelDraw
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(W3DTruckDraw, "W3DTruckDraw")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(W3DTruckDraw, W3DTruckDrawModuleData)

public:
	W3DTruckDraw(Thing *thing, const ModuleData *moduleData);

	virtual void setHidden(Bool hidden) override;
	virtual void setFullyObscuredByShroud(Bool obscured) override;
	virtual void doDrawModule(const Matrix3D *transform) override;
	virtual void reactToGeometryChange() override {}

protected:
	virtual void onRenderObjRecreated() override;

private:
	void turnCab(const Object *object);

	models::Wheels m_wheels;
	Int m_cab = 0, m_trailer = 0; // bones
	Real m_cabAngle = 0.0f, m_trailerAngle = 0.0f;
	RenderObjClass *m_known = nullptr; // the model whose parts were found
};
