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
// Coldwake: a part of a model on its way from the file into its own memory.
#pragma once

#include "models/mesh_model.h"
#include "vertmaterial.h"
#include "w3d_file.h"
#include "w3d_util.h"
#include <string>

struct MeshLook // a material on its way from the file
{
	W3dVertexMaterialStruct info;
	std::string args[2];
	VertexMaterialClass::ColorSourceType ambient = VertexMaterialClass::MATERIAL, diffuse = VertexMaterialClass::MATERIAL;
	bool lighting = false;
	int uvs[2] = {0, 1};
	Vector3 color(const W3dRGBStruct &c) const { Vector3 v; W3dUtilityClass::Convert_Color(c, &v); return v; }
};

struct MeshModelClass::Reading
{
	W3dMeshHeader3Struct head;
	uint32 baked = 0;                    // the kind of finished light that this part has
	models::Piece places, normals, triangles, bones, colors, light;
	std::vector<MeshLook> looks;
	std::vector<TextureClass *> textures;
	std::vector<ShaderClass> shaders;
	std::vector<models::Piece> uvs;              // different ones
	struct { models::Piece material, shader, texture[2]; } of[MeshMatDescClass::MAX_PASSES];
	Pass passes[MeshMatDescClass::MAX_PASSES];
	int passCount = 1, passesRead = 0;
};

