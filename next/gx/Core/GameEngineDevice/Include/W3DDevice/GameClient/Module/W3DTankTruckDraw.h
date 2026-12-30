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

// Coldwake: a vehicle on wheels and chains. EA's W3DTankTruckDraw, shortened.
#pragma once

#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "models/wheels.h"

class W3DTankTruckDrawModuleData : public W3DModelDrawModuleData
{
public:
	models::WheelSettings m_wheels;
	models::TreadSettings m_treads;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class W3DTankTruckDraw : public W3DModelDraw
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(W3DTankTruckDraw, "W3DTankTruckDraw")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(W3DTankTruckDraw, W3DTankTruckDrawModuleData)

public:
	W3DTankTruckDraw(Thing *thing, const ModuleData *moduleData);

	virtual void setHidden(Bool hidden) override;
	virtual void setFullyObscuredByShroud(Bool obscured) override;
	virtual void doDrawModule(const Matrix3D *transform) override;
	virtual void reactToGeometryChange() override {}

protected:
	virtual void onRenderObjRecreated() override;

private:
	models::Wheels m_wheels;
	models::Treads m_treads;
	RenderObjClass *m_known = nullptr; // the model whose parts were found
};
