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
// Coldwake: a box in a model. Nobody sees it; rays hit it, and one with the name BOUNDINGBOX says how large its model is. Replaces EA's boxrobj.
#pragma once

#include "models/models.h"
#include "WW3D2/rendobj.h"
#include "WW3D2/w3d_file.h"
#include "WWMath/aabox.h"

class BoxPart : public RenderObjClass
{
	char m_name[2 * W3D_NAME_LEN + 1];
	bool m_turns; // with its model; otherwise only its middle moves
public:
	Vector3 center, extent;

	explicit BoxPart(const W3dBoxStruct &file);
	virtual RenderObjClass *Clone() const override { return new BoxPart(*this); }
	virtual int Class_ID() const override { return m_turns ? CLASSID_OBBOX : CLASSID_AABOX; }
	virtual const char *Get_Name() const override { return m_name; }
	virtual bool Cast_Ray(const LineSegClass &ray, CastResultStruct &result) override;
	virtual void Get_Obj_Space_Bounding_Sphere(SphereClass &sphere) const override;
	virtual void Get_Obj_Space_Bounding_Box(AABoxClass &box) const override { box.Init(center, extent); }
};
