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
// Coldwake: a part of a model where it stands, and what it answers to a ray. Replaces EA's mesh.cpp.
#pragma once

#include "models/mesh_model.h"
#include "WW3D2/rendobj.h"

class MeshClass : public RenderObjClass
{
	MeshModelClass *m_model;
public:
	explicit MeshClass(MeshModelClass *model); // takes over the reference
	MeshClass(const MeshClass &);
	virtual ~MeshClass() override;

	virtual RenderObjClass *Clone() const override;
	virtual int Class_ID() const override { return CLASSID_MESH; }
	virtual const char *Get_Name() const override { return m_model->Get_Name(); }
	virtual void Set_Name(const char *name) override { m_model->Set_Name(name); }
	virtual int Get_Num_Polys() const override { return m_model->Get_Pass_Count() * m_model->Get_Polygon_Count(); }
	virtual bool Cast_Ray(RayCollisionTestClass &ray) override;
	virtual void Get_Obj_Space_Bounding_Sphere(SphereClass &sphere) const override { m_model->Get_Bounding_Sphere(&sphere); }
	virtual void Get_Obj_Space_Bounding_Box(AABoxClass &box) const override { m_model->Get_Bounding_Box(&box); }
	virtual void Scale(float by) override;
	virtual MaterialInfoClass *Get_Material_Info() override { return new MaterialInfoClass(m_model); }
	virtual void Set_Sort_Level(int level) override { m_model->Set_Sort_Level(level); }

	MeshModelClass *Get_Model() { m_model->Add_Ref(); return m_model; }
	MeshModelClass *Peek_Model() { return m_model; }
	void Make_Unique(); // a copy of the points and materials when others use them too

protected:
	virtual void Update_Cached_Bounding_Volumes() const override;
};
