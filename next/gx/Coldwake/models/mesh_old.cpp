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
// Coldwake: EA's parts of models, for ZHE_OLD=models (ours is made from theirs) and ZHE_COMPARE=models (both are read and compared). Goes away with their code.
#include "models/mesh_model.h"
#include "mapper.h"
#include "matinfo.h"
#include "meshmdl.h"
#include "texture.h"
#include "vertmaterial.h"
#include "models/mesh_reading.h"
#include "models/old_reader.h"
#include "WWMath/aabox.h"
#include "WWMath/sphere.h"
#include <map>

using models::differs;
enum { THEIRS = 0xe7 }; // flags about planes and bounds that only their code needs

OldMeshModelClass *MeshModelClass::before(const models::Piece &file)
{
	models::OldReader reader(file);
	OldMeshModelClass *old = NEW_REF(OldMeshModelClass, ());
	if (old->Load_W3D(reader.load) == WW3D_ERROR_OK) return old;
	old->Release_Ref();
	return nullptr;
}

void MeshModelClass::take(OldMeshModelClass &old)
{
	OldMeshMatDescClass &d = *old.CurMatDesc;
	static const char some[8] = {};
	const auto wanted = [](bool want) { models::Piece p; if (want) { p.data = some; p.size = 8; } return p; };
	Reading r;
	memset((void *)&r.head, 0, sizeof r.head);
	m_polygons = old.Get_Polygon_Count(); m_vertices = old.Get_Vertex_Count(); m_passCount = (signed char)old.Get_Pass_Count();
	m_attributes = old.W3dAttributes; m_sortLevel = old.SortLevel; m_flags = old.Flags & ~THEIRS;
	m_low = old.BoundBoxMin; m_high = old.BoundBoxMax; m_middle = old.BoundSphereCenter; m_radius = old.BoundSphereRadius;
	r.colors = wanted(d.Has_Color_Array(0)); r.bones = wanted(old.VertexBoneLink != nullptr);
	while (m_uvSets < MeshMatDescClass::MAX_UV_ARRAYS && d.Get_UV_Array_By_Index(m_uvSets, false)) ++m_uvSets;

	std::vector<VertexMaterialClass *> looks;
	std::vector<ShaderClass> shaders;
	for (int i = 0; i < old.MatInfo->Vertex_Material_Count(); ++i) looks.push_back(old.MatInfo->Peek_Vertex_Material(i));
	const auto lookOf = [&looks](VertexMaterialClass *m) { if (!m) return (uint16)NONE; size_t i = 0; while (i < looks.size() && looks[i] != m) ++i; if (i == looks.size()) looks.push_back(m); return (uint16)i; };
	const auto shaderOf = [&shaders](ShaderClass s) { size_t i = 0; while (i < shaders.size() && shaders[i].Get_Bits() != s.Get_Bits()) ++i; if (i == shaders.size()) shaders.push_back(s); return (uint16)i; };
	const auto textureOf = [&old](TextureClass *t) { if (t) for (int i = 0; i < old.MatInfo->Texture_Count(); ++i) if (old.MatInfo->Peek_Texture(i) == t) return (uint16)i; return (uint16)NONE; };
	for (int k = 0; k < m_passCount; ++k)
	{
		r.of[k].material = wanted(d.Has_Material_Array(k)); r.of[k].shader = wanted(d.Has_Shader_Array(k));
		if (!d.Has_Material_Array(k)) r.passes[k].material = lookOf(d.Peek_Single_Material(k)); else for (int i = 0; i < m_vertices; ++i) lookOf(d.Peek_Material(i, k));
		if (!d.Has_Shader_Array(k)) r.passes[k].shader = shaderOf(d.Get_Single_Shader(k)); else for (int i = 0; i < m_polygons; ++i) shaderOf(d.Get_Shader(i, k));
		r.passes[k].colored = d.Get_DCG_Source(k) != VertexMaterialClass::MATERIAL;
		for (int stage = 0; stage < 2; ++stage)
		{
			r.of[k].texture[stage] = wanted(d.Has_Texture_Array(k, stage));
			if (!d.Has_Texture_Array(k, stage)) r.passes[k].texture[stage] = textureOf(d.Peek_Single_Texture(k, stage));
			r.passes[k].uvs[stage] = (signed char)d.UVSource[k][stage];
		}
	}
	m_materialCount = (uint16)looks.size(); m_textureCount = (uint16)old.MatInfo->Texture_Count(); m_shaderCount = (uint16)shaders.size();
	room(r);
	Set_Name(old.Get_Name());
	memcpy((void *)m_places, (void *)old.Get_Vertex_Array(), m_vertices * sizeof(Vector3)); memcpy((void *)m_normals, (void *)old.Get_Vertex_Normal_Array(), m_vertices * sizeof(Vector3));
	memcpy((void *)m_triangles, (void *)old.Get_Polygon_Array(), m_polygons * sizeof(TriIndex));
	if (m_bones) memcpy(m_bones, old.Get_Vertex_Bone_Links(), m_vertices * 2);
	if (m_colors) memcpy(m_colors, old.Get_Color_Array(0, false), m_vertices * 4);
	for (int i = 0; i < m_uvSets; ++i) memcpy((void *)(m_uvs + (size_t)i * m_vertices), (void *)d.Get_UV_Array_By_Index(i, false), m_vertices * sizeof(Vector2));
	for (int k = 0; k < m_passCount; ++k)
	{
		Pass &p = r.passes[k];
		if (p.materialOf) for (int i = 0; i < m_vertices; ++i) p.materialOf[i] = lookOf(d.Peek_Material(i, k));
		if (p.shaderOf) for (int i = 0; i < m_polygons; ++i) p.shaderOf[i] = shaderOf(d.Get_Shader(i, k));
		for (int stage = 0; stage < 2; ++stage) if (p.textureOf[stage]) for (int i = 0; i < m_polygons; ++i) p.textureOf[stage][i] = textureOf(d.Peek_Texture(i, k, stage));
	}
	std::copy(shaders.begin(), shaders.end(), m_shaders);
	for (int i = 0; i < m_materialCount; ++i) { m_materials[i] = looks[i]; looks[i]->Add_Ref(); }
	for (int i = 0; i < m_textureCount; ++i) if ((m_textures[i] = old.MatInfo->Peek_Texture(i))) m_textures[i]->Add_Ref();
	if (m_passCount) memcpy((void *)m_passes, (void *)r.passes, m_passCount * sizeof(Pass));
}

static void sameMaterial(VertexMaterialClass &a, VertexMaterialClass &b, const char *name)
{
	const auto colors = [](VertexMaterialClass &m) { std::vector<float> v; Vector3 c; m.Get_Ambient(&c); v.insert(v.end(), {c.X, c.Y, c.Z}); m.Get_Diffuse(&c); v.insert(v.end(), {c.X, c.Y, c.Z}); m.Get_Emissive(&c); v.insert(v.end(), {c.X, c.Y, c.Z}); v.push_back(m.Get_Opacity()); return v; };
	const std::vector<float> x = colors(a), y = colors(b);
	if (!models::sameBits(x.data(), y.data(), x.size() * 4)) differs("%s: the colors of a material", name);
	if (a.Get_Lighting() != b.Get_Lighting()) differs("%s: a material uses lamps: %d, before %d", name, a.Get_Lighting(), b.Get_Lighting());
	if (a.Get_Ambient_Color_Source() != b.Get_Ambient_Color_Source() || a.Get_Diffuse_Color_Source() != b.Get_Diffuse_Color_Source()) differs("%s: where a material takes its color from", name);
	for (VertexMaterialClass::FlagsType f : {VertexMaterialClass::DEPTH_CUE, VertexMaterialClass::DEPTH_CUE_TO_ALPHA, VertexMaterialClass::COPY_SPECULAR_TO_DIFFUSE}) if (a.Get_Flag(f) != b.Get_Flag(f)) differs("%s: flag %d of a material", name, f);
	for (int stage = 0; stage < 2; ++stage)
	{
		if (a.Get_UV_Source(stage) != b.Get_UV_Source(stage)) differs("%s: the picture places of a material", name);
		TextureMapperClass *m = a.Peek_Mapper(stage), *n = b.Peek_Mapper(stage);
		if (!m != !n || (m && m->Mapper_ID() != n->Mapper_ID())) differs("%s: how the texture of a material moves", name);
		if (!m || m->Mapper_ID() == TextureMapperClass::MAPPER_ID_RANDOM) continue;
		Matrix4x4 p, q;
		m->Calculate_Texture_Matrix(p); n->Calculate_Texture_Matrix(q);
		if (!models::sameBits(&p, &q, sizeof p)) differs("%s: where the moving texture of a material is", name);
	}
}

void MeshModelClass::sameAs(OldMeshModelClass &old)
{
	const char *name = m_name;
	if (strcmp(name, old.Get_Name())) differs("the name of a part: %s, before %s", name, old.Get_Name());
	if (m_polygons != old.Get_Polygon_Count() || m_vertices != old.Get_Vertex_Count() || m_passCount != old.Get_Pass_Count()) differs("%s: how many triangles, points or layers", name);
	if (m_flags != (old.Flags & ~THEIRS) || (uint32)m_attributes != old.W3dAttributes || m_sortLevel != old.SortLevel) differs("%s: flags %x, before %x", name, m_flags, old.Flags);
	const auto same = [name](const void *a, const void *b, size_t bytes, const char *what) { if (!a != !b || (a && !models::sameBits(a, b, bytes))) differs("%s: %s", name, what); };
	same(&m_low, &old.BoundBoxMin, 12, "box"); same(&m_high, &old.BoundBoxMax, 12, "box"); same(&m_middle, &old.BoundSphereCenter, 12, "sphere"); same(&m_radius, &old.BoundSphereRadius, 4, "sphere");
	same(m_places, old.Get_Vertex_Array(), m_vertices * 12, "points"); same(m_normals, old.Get_Vertex_Normal_Array(), m_vertices * 12, "normals");
	same(m_triangles, old.Get_Polygon_Array(), m_polygons * sizeof(TriIndex), "triangles");
	same(m_bones, old.VertexBoneLink ? old.Get_Vertex_Bone_Links() : nullptr, m_vertices * 2, "bones of the points");
	OldMeshMatDescClass &d = *old.CurMatDesc;
	same(m_colors, old.Get_Color_Array(0, false), m_vertices * 4, "colors of the points");
	for (int i = 0; i < MeshMatDescClass::MAX_UV_ARRAYS; ++i) same(Get_UV_Array_By_Index(i), d.Get_UV_Array_By_Index(i, false), m_vertices * 8, "places in the picture");
	if (m_textureCount != old.MatInfo->Texture_Count()) differs("%s: how many textures", name);
	for (int i = 0; i < m_textureCount; ++i) if (m_textures[i] != old.MatInfo->Peek_Texture(i)) differs("%s: texture %d", name, i);
	std::map<VertexMaterialClass *, VertexMaterialClass *> pairs, back;
	for (int k = 0; k < m_passCount; ++k)
	{
		if (Has_Shader_Array(k) != d.Has_Shader_Array(k)) differs("%s: a list of shaders", name);
		for (int i = 0; i < m_polygons; ++i) if (Get_Shader(i, k).Get_Bits() != d.Get_Shader(i, k).Get_Bits()) differs("%s: the shader of triangle %d in layer %d", name, i, k);
		if (!Has_Shader_Array(k) && Get_Single_Shader(k).Get_Bits() != d.Get_Single_Shader(k).Get_Bits()) differs("%s: the shader of layer %d", name, k);
		for (int i = 0; i < m_vertices; ++i)
		{
			VertexMaterialClass *m = Peek_Material(i, k), *n = d.Peek_Material(i, k);
			if (!m != !n) differs("%s: the material of point %d in layer %d", name, i, k);
			if (!m) continue;
			VertexMaterialClass *&known = pairs[m], *&also = back[n];
			if (!known && !also) { sameMaterial(*m, *n, name); known = n; also = m; }
			else if (known != n || also != m) differs("%s: two materials became one", name);
		}
		for (int stage = 0; stage < 2; ++stage)
		{
			if (Has_Texture_Array(k, stage) != d.Has_Texture_Array(k, stage)) differs("%s: a list of textures", name);
			for (int i = 0; i < m_polygons; ++i) if (Peek_Texture(i, k, stage) != d.Peek_Texture(i, k, stage)) differs("%s: the texture of triangle %d in layer %d", name, i, k);
			if (!Has_Texture_Array(k, stage) && Peek_Single_Texture(k, stage) != d.Peek_Single_Texture(k, stage)) differs("%s: the texture of layer %d", name, k);
			same(Get_UV_Array(k, stage), d.Get_UV_Array(k, stage), m_vertices * 8, "places in the picture of a layer");
		}
	}
	++models::compared[models::MESHES];
}
