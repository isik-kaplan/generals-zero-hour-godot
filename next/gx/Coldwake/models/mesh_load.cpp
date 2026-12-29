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
// Coldwake: reads the parts of models from files. Derived from EA's meshmdlio.cpp, meshgeometry.cpp, meshmatdesc.cpp and meshmdl.cpp.
#include "models/mesh_model.h"
#include "models/mesh_reading.h"
#include "assetmgr.h"
#include "colorspace.h"
#include "mapper.h"
#include "texture.h"
#include "vertmaterial.h"
#include "w3d_file.h"
#include "w3d_util.h"
#include "ww3d.h"
#include "WW3D2/coltest.h"
#include "WWLib/INI.h"
#include "WWLib/XSTRAW.h"
#include "WWMath/aabox.h"
#include "WWMath/colmath.h"
#include "WWMath/sphere.h"
#include "WWMath/tri.h"
#include "matinfo.h"
#include "meshmdl.h"
#include <map>
#include <string>

using models::Piece;
using models::Pieces;

namespace
{
typedef MeshLook Look;

// Most parts have a material that a hundred others have too. A second equal one in the same part stays another one, because surfaces are told apart by them.
std::map<std::string, VertexMaterialClass *> s_shared;

template<class T> TextureMapperClass *mapperOf(const std::string &args, unsigned stage)
{
	INIClass ini;
	std::string text = "[Args]\n" + args;
	if (!args.empty()) { BufferStraw straw((void *)text.c_str(), (int)text.size() + 1); ini.Load(straw); }
	return NEW_REF(T, (ini, "Args", stage));
}

TextureMapperClass *mapper(uint32 kind, const std::string &args, unsigned stage)
{
	switch (kind) // the same numbers for both layers
	{
		case W3DVERTMAT_STAGE0_MAPPING_ENVIRONMENT: return NEW_REF(EnvironmentMapperClass, (stage));
		case W3DVERTMAT_STAGE0_MAPPING_CHEAP_ENVIRONMENT: return NEW_REF(ClassicEnvironmentMapperClass, (stage));
		case W3DVERTMAT_STAGE0_MAPPING_SCREEN: return mapperOf<ScreenMapperClass>(args, stage);
		case W3DVERTMAT_STAGE0_MAPPING_LINEAR_OFFSET: return mapperOf<LinearOffsetTextureMapperClass>(args, stage);
		case W3DVERTMAT_STAGE0_MAPPING_SCALE: return mapperOf<ScaleTextureMapperClass>(args, stage);
		case W3DVERTMAT_STAGE0_MAPPING_GRID: return mapperOf<GridTextureMapperClass>(args, stage);
		case W3DVERTMAT_STAGE0_MAPPING_ROTATE: return mapperOf<RotateTextureMapperClass>(args, stage);
		case W3DVERTMAT_STAGE0_MAPPING_SINE_LINEAR_OFFSET: return mapperOf<SineLinearOffsetTextureMapperClass>(args, stage);
		case W3DVERTMAT_STAGE0_MAPPING_STEP_LINEAR_OFFSET: return mapperOf<StepLinearOffsetTextureMapperClass>(args, stage);
		case W3DVERTMAT_STAGE0_MAPPING_ZIGZAG_LINEAR_OFFSET: return mapperOf<ZigZagLinearOffsetTextureMapperClass>(args, stage);
		case W3DVERTMAT_STAGE0_MAPPING_WS_CLASSIC_ENV: return mapperOf<WSClassicEnvironmentMapperClass>(args, stage);
		case W3DVERTMAT_STAGE0_MAPPING_WS_ENVIRONMENT: return mapperOf<WSEnvironmentMapperClass>(args, stage);
		case W3DVERTMAT_STAGE0_MAPPING_GRID_CLASSIC_ENV: return mapperOf<GridClassicEnvironmentMapperClass>(args, stage);
		case W3DVERTMAT_STAGE0_MAPPING_GRID_ENVIRONMENT: return mapperOf<GridEnvironmentMapperClass>(args, stage);
		case W3DVERTMAT_STAGE0_MAPPING_RANDOM: return mapperOf<RandomTextureMapperClass>(args, stage);
		case W3DVERTMAT_STAGE0_MAPPING_EDGE: return mapperOf<EdgeMapperClass>(args, stage);
		case W3DVERTMAT_STAGE0_MAPPING_BUMPENV: return mapperOf<BumpEnvTextureMapperClass>(args, stage);
		case W3DVERTMAT_STAGE0_MAPPING_GRID_WS_CLASSIC_ENV: return mapperOf<GridWSClassicEnvironmentMapperClass>(args, stage);
		case W3DVERTMAT_STAGE0_MAPPING_GRID_WS_ENVIRONMENT: return mapperOf<GridWSEnvironmentMapperClass>(args, stage);
		default: return nullptr;
	}
}
static_assert(W3DVERTMAT_STAGE1_MAPPING_MASK << 8 == W3DVERTMAT_STAGE0_MAPPING_MASK && W3DVERTMAT_STAGE1_MAPPING_GRID_WS_ENVIRONMENT << 8 == W3DVERTMAT_STAGE0_MAPPING_GRID_WS_ENVIRONMENT
	&& W3DVERTMAT_STAGE1_MAPPING_LINEAR_OFFSET << 8 == W3DVERTMAT_STAGE0_MAPPING_LINEAR_OFFSET && W3DVERTMAT_STAGE1_MAPPING_EDGE << 8 == W3DVERTMAT_STAGE0_MAPPING_EDGE, "the same numbers for both layers");

VertexMaterialClass *material(const Look &l, int number)
{
	const uint32 kinds[2] = {(uint32)l.info.Attributes & W3DVERTMAT_STAGE0_MAPPING_MASK, ((uint32)l.info.Attributes & W3DVERTMAT_STAGE1_MAPPING_MASK) << 8};
	std::string key;
	if (!kinds[0] && !kinds[1])
	{
		const auto add = [&key](const auto &x) { key.append((const char *)&x, sizeof x); };
		const uint32 flags = l.info.Attributes & (W3DVERTMAT_USE_DEPTH_CUE | W3DVERTMAT_COPY_SPECULAR_TO_DIFFUSE);
		for (const W3dRGBStruct &c : {l.info.Ambient, l.info.Diffuse, l.info.Specular, l.info.Emissive}) { add(c.R); add(c.G); add(c.B); }
		add(l.info.Shininess); add(l.info.Opacity); add(flags); add(l.ambient); add(l.diffuse); add(l.lighting); add(l.uvs); add(number);
		const auto found = s_shared.find(key);
		if (found != s_shared.end()) { found->second->Add_Ref(); return found->second; }
	}
	VertexMaterialClass *m = NEW_REF(VertexMaterialClass, ());
	m->Set_Ambient(l.color(l.info.Ambient)); m->Set_Diffuse(l.color(l.info.Diffuse)); m->Set_Specular(l.color(l.info.Specular)); m->Set_Emissive(l.color(l.info.Emissive));
	m->Set_Shininess(l.info.Shininess); m->Set_Opacity(l.info.Opacity);
	if (l.info.Attributes & W3DVERTMAT_USE_DEPTH_CUE) m->Set_Flag(VertexMaterialClass::DEPTH_CUE, true);
	if (l.info.Attributes & W3DVERTMAT_COPY_SPECULAR_TO_DIFFUSE) m->Set_Flag(VertexMaterialClass::COPY_SPECULAR_TO_DIFFUSE, true);
	for (int stage = 0; stage < 2; ++stage)
	{
		if (TextureMapperClass *way = mapper(kinds[stage], l.args[stage], stage)) { m->Set_Mapper(way, stage); way->Release_Ref(); }
		m->Set_UV_Source(stage, l.uvs[stage]);
	}
	m->Set_Lighting(l.lighting); m->Set_Ambient_Color_Source(l.ambient); m->Set_Diffuse_Color_Source(l.diffuse);
	if (!key.empty()) { m->Add_Ref(); s_shared[key] = m; }
	return m;
}

TextureClass *textureOf(const Piece &file)
{
	char name[256] = "";
	W3dTextureInfoStruct info;
	bool known = false;
	for (Pieces p = file.inside(); p.next();)
		if (p.id == W3D_CHUNK_TEXTURE_NAME) { const uint32 n = std::min(p.size, (uint32)sizeof name - 1); memcpy(name, p.data, n); name[n] = 0; }
		else if (p.id == W3D_CHUNK_TEXTURE_INFO) known = p.read(info);
	WW3DAssetManager *all = WW3DAssetManager::Get_Instance();
	if (!known) return all->Get_Texture(name);
	MipCountType sizes = MIP_LEVELS_ALL;
	const bool whole = (info.Attributes & W3DTEXTURE_NO_LOD) != 0; // no smaller versions of the picture
	if (whole) sizes = MIP_LEVELS_1;
	else switch (info.Attributes & W3DTEXTURE_MIP_LEVELS_MASK)
	{
		case W3DTEXTURE_MIP_LEVELS_2: sizes = MIP_LEVELS_2; break;
		case W3DTEXTURE_MIP_LEVELS_3: sizes = MIP_LEVELS_3; break;
		case W3DTEXTURE_MIP_LEVELS_4: sizes = MIP_LEVELS_4; break;
		default: break;
	}
	TextureClass *t = all->Get_Texture(name, sizes);
	if (!t) return nullptr;
	if (whole) t->Get_Filter().Set_Mip_Mapping(TextureFilterClass::FILTER_TYPE_NONE);
	t->Get_Filter().Set_U_Addr_Mode(info.Attributes & W3DTEXTURE_CLAMP_U ? TextureFilterClass::TEXTURE_ADDRESS_CLAMP : TextureFilterClass::TEXTURE_ADDRESS_REPEAT);
	t->Get_Filter().Set_V_Addr_Mode(info.Attributes & W3DTEXTURE_CLAMP_V ? TextureFilterClass::TEXTURE_ADDRESS_CLAMP : TextureFilterClass::TEXTURE_ADDRESS_REPEAT);
	return t;
}
}

MeshModelClass::MeshModelClass() : m_low(0, 0, 0), m_high(1, 1, 1), m_middle(0, 0, 0) {}

// Goes through all lists: what points to it, and how many things are in it. Those of the passes exist only when somebody wants them.
template<class F> void MeshModelClass::lists(Pass *passes, const Reading *r, const char *name, F f)
{
	f(m_passes, m_passCount); f(m_materials, m_materialCount); f(m_textures, m_textureCount);
	f(m_places, m_vertices); f(m_normals, m_vertices); f(m_uvs, (size_t)m_uvSets * m_vertices); f(m_shaders, m_shaderCount);
	f(m_colors, r && (r->colors.data || r->light.data) ? m_vertices : 0);
	f(m_triangles, m_polygons); f(m_bones, r && r->bones.data ? m_vertices : 0);
	for (int i = 0; i < m_passCount; ++i)
	{
		f(passes[i].materialOf, r && r->of[i].material.size > 4 ? m_vertices : 0); f(passes[i].shaderOf, r && r->of[i].shader.size > 4 ? m_polygons : 0);
		for (int stage = 0; stage < 2; ++stage) f(passes[i].textureOf[stage], r && r->of[i].texture[stage].size > 4 ? m_polygons : 0);
	}
	f(m_name, name ? strlen(name) + 1 : 0);
}

void MeshModelClass::room(Reading &r)
{
	char name[2 * W3D_NAME_LEN + 2] = "";
	const auto add = [&name](const char *part) { const size_t n = strlen(name); size_t k = 0; while (k < W3D_NAME_LEN && part[k]) ++k; memcpy(name + n, part, k); name[n + k] = 0; };
	add(r.head.ContainerName); if (name[0]) add("."); add(r.head.MeshName);
	m_size = 0;
	const auto round = [](size_t at, size_t unit) { return (at + unit - 1) / unit * unit; };
	lists(r.passes, &r, name, [&](auto *&list, size_t count) { m_size = round(m_size, alignof(std::remove_reference_t<decltype(*list)>)) + count * sizeof(*list); });
	m_memory = (char *)calloc(1, m_size);
	size_t at = 0;
	lists(r.passes, &r, name, [&](auto *&list, size_t count)
	{
		at = round(at, alignof(std::remove_reference_t<decltype(*list)>));
		list = count ? (std::remove_reference_t<decltype(list)>)(m_memory + at) : nullptr;
		at += count * sizeof(*list);
	});
	memcpy(const_cast<char *>(m_name), name, strlen(name) + 1);
}

MeshModelClass::MeshModelClass(const MeshModelClass &from) : RefCountClass(), m_passes(from.m_passes), m_size(from.m_size), m_low(from.m_low), m_high(from.m_high), m_middle(from.m_middle), m_radius(from.m_radius),
	m_flags(from.m_flags), m_attributes(from.m_attributes), m_polygons(from.m_polygons), m_vertices(from.m_vertices), m_materialCount(from.m_materialCount), m_textureCount(from.m_textureCount), m_shaderCount(from.m_shaderCount),
	m_passCount(from.m_passCount), m_uvSets(from.m_uvSets), m_sortLevel(from.m_sortLevel)
{
	m_memory = (char *)malloc(m_size); memcpy(m_memory, from.m_memory, m_size);
	m_name = from.m_name; m_places = from.m_places; m_normals = from.m_normals; m_uvs = from.m_uvs; m_colors = from.m_colors; m_triangles = from.m_triangles; m_bones = from.m_bones;
	m_materials = from.m_materials; m_textures = from.m_textures; m_shaders = from.m_shaders;
	if (from.m_ownName) m_name = nullptr;
	Pass *passes = (Pass *)(m_memory + ((char *)from.m_passes - from.m_memory));
	lists(passes, nullptr, nullptr, [&](auto *&list, size_t) { if (list) list = (std::remove_reference_t<decltype(list)>)(m_memory + ((char *)list - from.m_memory)); });
	if (from.m_ownName) { m_name = ""; Set_Name(from.m_name); }
	// The textures that move start anew.
	for (int i = 0; i < m_materialCount; ++i) { VertexMaterialClass *m = m_materials[i]; if (m->Peek_Mapper(0) || m->Peek_Mapper(1)) m_materials[i] = m->Clone(); else m->Add_Ref(); }
	for (int i = 0; i < m_textureCount; ++i) if (m_textures[i]) m_textures[i]->Add_Ref();
	if (from.m_old) m_old = NEW_REF(OldMeshModelClass, (*from.m_old));
}

MeshModelClass::~MeshModelClass()
{
	for (int i = 0; i < m_materialCount; ++i) if (m_materials[i]) m_materials[i]->Release_Ref();
	for (int i = 0; i < m_textureCount; ++i) if (m_textures[i]) m_textures[i]->Release_Ref();
	if (m_ownName) free((void *)m_name);
	free(m_memory);
	REF_PTR_RELEASE(m_old);
}

void MeshModelClass::Set_Name(const char *name)
{
	const char *copy = strdup(name);
	if (m_ownName) free((void *)m_name);
	m_name = copy; m_ownName = true;
}

void MeshModelClass::setTexture(int i, TextureClass *texture)
{
	if (m_old) { m_old->Replace_Texture(m_textures[i], texture); m_old->MatInfo->Replace_Texture(i, texture); }
	REF_PTR_SET(m_textures[i], texture);
}

bool MeshModelClass::moves() const
{
	for (int i = 0; i < m_materialCount; ++i) if (m_materials[i]->Peek_Mapper(0) || m_materials[i]->Peek_Mapper(1)) return true;
	return false;
}

void MeshModelClass::forgetMaterials()
{
	for (auto it = s_shared.begin(); it != s_shared.end();) if (it->second->Num_Refs() == 1) { it->second->Release_Ref(); it = s_shared.erase(it); } else ++it;
}

// ---- the file

// Equal as we keep them: a tiny height disappears when it is turned over.
static bool samePlaces(const Piece &a, const Piece &b)
{
	if (a.size != b.size) return false;
	if (memcmp(a.data, b.data, a.size) == 0) return true;
	for (uint32 i = 0; i < a.count(8); ++i)
	{
		float x[2], y[2]; a.read(x, i * 8); b.read(y, i * 8);
		x[1] = 1.0f - x[1]; y[1] = 1.0f - y[1];
		if (!models::sameBits(x, y, 8)) return false;
	}
	return true;
}

bool MeshModelClass::readMaterials(const Piece &from, Reading &r)
{
	for (Pieces p = from.inside(); p.next();) switch (p.id)
	{
		case W3D_CHUNK_MATERIAL_INFO:
		{
			W3dMaterialInfoStruct info; if (!p.read(info)) return false;
			r.passCount = std::min<int>(info.PassCount, MeshMatDescClass::MAX_PASSES);
			break;
		}
		case W3D_CHUNK_SHADERS:
			for (uint32 i = 0; i < p.count(sizeof(W3dShaderStruct)); ++i) { W3dShaderStruct s; p.read(s, i * sizeof s); ShaderClass shader; W3dUtilityClass::Convert_Shader(s, &shader); r.shaders.push_back(shader); }
			break;
		case W3D_CHUNK_VERTEX_MATERIALS:
			for (Pieces m = p.inside(); m.next();)
			{
				Look look; memset((void *)&look.info, 0, sizeof look.info);
				for (Pieces x = m.inside(); x.next();)
					if (x.id == W3D_CHUNK_VERTEX_MATERIAL_INFO) { if (!x.read(look.info)) return false; }
					else if (x.id == W3D_CHUNK_VERTEX_MAPPER_ARGS0 || x.id == W3D_CHUNK_VERTEX_MAPPER_ARGS1) look.args[x.id == W3D_CHUNK_VERTEX_MAPPER_ARGS1].assign(x.data, strnlen(x.data, x.size));
				r.looks.push_back(look);
			}
			break;
		case W3D_CHUNK_TEXTURES:
			for (Pieces t = p.inside(); t.next() && t.id == W3D_CHUNK_TEXTURE;) r.textures.push_back(textureOf(t));
			break;
		case W3D_CHUNK_MATERIAL_PASS:
		{
			if (r.passesRead == MeshMatDescClass::MAX_PASSES) break;
			auto &of = r.of[r.passesRead]; Pass &pass = r.passes[r.passesRead++];
			int stage = 0;
			for (Pieces x = p.inside(); x.next();) switch (x.id)
			{
				case W3D_CHUNK_VERTEX_MATERIAL_IDS: of.material = x; break;
				case W3D_CHUNK_SHADER_IDS: of.shader = x; break;
				case W3D_CHUNK_DCG: if (!r.colors.data) r.colors = x; pass.colored = true; break; // the first colors are those of all passes
				case W3D_CHUNK_DIG: if (!r.light.data) r.light = x; pass.colored = true; break;
				case W3D_CHUNK_TEXTURE_STAGE:
					if (stage == 2) break;
					for (Pieces s = x.inside(); s.next();)
						if (s.id == W3D_CHUNK_TEXTURE_IDS) of.texture[stage] = s;
						else if (s.id == W3D_CHUNK_STAGE_TEXCOORDS || s.id == W3D_CHUNK_TEXCOORDS)
						{
							size_t set = 0;
							while (set < r.uvs.size() && !samePlaces(r.uvs[set], s)) ++set;
							if (set == r.uvs.size()) r.uvs.push_back(s);
							pass.uvs[stage] = (signed char)set;
						}
					++stage;
					break;
				default: break;
			}
			break;
		}
		default: break;
	}
	return true;
}

bool MeshModelClass::read(const Piece &file)
{
	Pieces p = file.inside();
	Reading r;
	if (!p.next() || p.id != W3D_CHUNK_MESH_HEADER3 || !p.read(r.head)) return false; // files older than the game's
	const uint32 a = r.head.Attributes;
	m_attributes = a; m_sortLevel = (char)r.head.SortLevel; m_polygons = r.head.NumTris; m_vertices = r.head.NumVertices;
	m_low.Set(r.head.Min.X, r.head.Min.Y, r.head.Min.Z); m_high.Set(r.head.Max.X, r.head.Max.Y, r.head.Max.Z);
	m_middle.Set(r.head.SphCenter.X, r.head.SphCenter.Y, r.head.SphCenter.Z); m_radius = r.head.SphRadius;
	const auto flag = [this](int f) { m_flags |= f; };
	if (r.head.Version >= W3D_MAKE_VERSION(4, 1)) switch (a & W3D_MESH_FLAG_GEOMETRY_TYPE_MASK)
	{
		case W3D_MESH_FLAG_GEOMETRY_TYPE_CAMERA_ALIGNED: flag(ALIGNED); break;
		case W3D_MESH_FLAG_GEOMETRY_TYPE_CAMERA_ORIENTED: flag(ORIENTED); break;
		case W3D_MESH_FLAG_GEOMETRY_TYPE_SKIN: flag(SKIN | ALLOW_NPATCHES); break;
		default: break;
	}
	if (a & W3D_MESH_FLAG_TWO_SIDED) flag(TWO_SIDED);
	if (a & W3D_MESH_FLAG_CAST_SHADOW) flag(CAST_SHADOW);
	if (a & W3D_MESH_FLAG_NPATCHABLE) flag(ALLOW_NPATCHES);
	if (a & W3D_MESH_FLAG_PRELIT_MASK)
	{
		if (a & W3D_MESH_FLAG_PRELIT_LIGHTMAP_MULTI_PASS) { r.baked = W3D_CHUNK_PRELIT_LIGHTMAP_MULTI_PASS; flag(PRELIT_LIGHTMAP_MULTI_PASS); }
		else if (a & W3D_MESH_FLAG_PRELIT_VERTEX) { r.baked = W3D_CHUNK_PRELIT_VERTEX; flag(PRELIT_VERTEX); }
		else r.baked = W3D_CHUNK_PRELIT_UNLIT;
	}
	else if (a & OBSOLETE_W3D_MESH_FLAG_LIGHTMAPPED) flag(PRELIT_LIGHTMAP_MULTI_PASS);

	while (p.next())
		if (p.id == W3D_CHUNK_VERTICES) r.places = p;
		else if (p.id == W3D_CHUNK_VERTEX_NORMALS) r.normals = p;
		else if (p.id == W3D_CHUNK_TRIANGLES) r.triangles = p;
		else if (p.id == W3D_CHUNK_VERTEX_INFLUENCES) { r.bones = p; flag(SKIN); }
		else if (r.baked && p.id == r.baked && !readMaterials(p, r)) return false;
	if (!readMaterials(file, r)) return false;

	m_passCount = (signed char)r.passCount; m_uvSets = (signed char)std::min<size_t>(r.uvs.size(), MeshMatDescClass::MAX_UV_ARRAYS);
	m_textureCount = (uint16)r.textures.size(); m_shaderCount = (uint16)r.shaders.size();
	bool bare = false; // a pass without a material gets a plain one
	for (int i = 0; i < m_passCount; ++i) bare |= !r.of[i].material.data;
	m_materialCount = (uint16)(r.looks.size() + (bare ? m_passCount : 0));
	room(r);

	const auto fill = [this](const Piece &from, uint32 each, int count, auto put) { const int n = std::min<int>(from.count(each), count); for (int i = 0; i < n; ++i) put(i, from.data + (size_t)i * each); };
	static_assert(sizeof(Vector3) == 12 && sizeof(W3dVectorStruct) == 12 && sizeof(W3dTexCoordStruct) == 8, "as in the file");
	fill(r.places, 12, m_vertices, [this](int i, const char *at) { memcpy((void *)(m_places + i), at, 12); });
	fill(r.normals, 12, m_vertices, [this](int i, const char *at) { memcpy((void *)(m_normals + i), at, 12); });
	fill(r.triangles, sizeof(W3dTriStruct), m_polygons, [this](int i, const char *at) { uint32 v[3]; memcpy(v, at, 12); m_triangles[i].I = (unsigned short)v[0]; m_triangles[i].J = (unsigned short)v[1]; m_triangles[i].K = (unsigned short)v[2]; });
	fill(r.bones, sizeof(W3dVertInfStruct), m_vertices, [this](int i, const char *at) { memcpy(m_bones + i, at, 2); });
	for (int set = 0; set < m_uvSets; ++set)
		fill(r.uvs[set], 8, m_vertices, [this, set](int i, const char *at) { float uv[2]; memcpy(uv, at, 8); m_uvs[(size_t)set * m_vertices + i].Set(uv[0], 1.0f - uv[1]); });

	const auto ids = [&](const Piece &from, uint16 &one, uint16 *many, int count, int limit)
	{
		const auto known = [limit](uint32 id) { return id < (uint32)limit ? (uint16)id : (uint16)NONE; };
		uint32 id;
		if (!many) { if (from.read(id)) one = known(id); return; }
		std::fill(many, many + count, (uint16)NONE);
		fill(from, 4, count, [&](int i, const char *at) { memcpy(&id, at, 4); many[i] = known(id); });
	};
	for (int i = 0; i < m_passCount; ++i)
	{
		Pass &pass = r.passes[i];
		ids(r.of[i].material, pass.material, pass.materialOf, m_vertices, (int)r.looks.size());
		ids(r.of[i].shader, pass.shader, pass.shaderOf, m_polygons, m_shaderCount);
		for (int stage = 0; stage < 2; ++stage) ids(r.of[i].texture[stage], pass.texture[stage], pass.textureOf[stage], m_polygons, m_textureCount);
	}
	std::copy(r.shaders.begin(), r.shaders.end(), m_shaders);
	std::copy(r.textures.begin(), r.textures.end(), m_textures);
	if (m_sortLevel == SORT_LEVEL_NONE && m_passCount > 0)
	{
		const auto check = [this](const ShaderClass &s) { if (s.Get_Dst_Blend_Func() != ShaderClass::DSTBLEND_ZERO && s.Get_Alpha_Test() == ShaderClass::ALPHATEST_DISABLE) m_flags |= SORT; };
		const Pass &first = r.passes[0];
		if (first.shaderOf) { for (int i = 0; i < m_polygons; ++i) if (first.shaderOf[i] != NONE) check(m_shaders[first.shaderOf[i]]); }
		else if (first.shader != NONE) check(m_shaders[first.shader]);
	}
	if (m_flags & TWO_SIDED) for (int i = 0; i < m_shaderCount; ++i) m_shaders[i].Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
	paint(r);
	if (m_passCount) memcpy((void *)m_passes, (void *)r.passes, m_passCount * sizeof(Pass));
	return true;
}

// The colors of the points are multiplied by those of the material, and the material is told to use them.
void MeshModelClass::paint(Reading &r)
{
	typedef VertexMaterialClass V;
	const auto color = [this](const Piece &from, int i) { W3dRGBAStruct c; memset((void *)&c, 0, sizeof c); from.read(c, i * sizeof c); Vector4 v; W3dUtilityClass::Convert_Color(c, &v); return v; };
	if (r.colors.data) for (int i = 0; i < m_vertices; ++i) m_colors[i] = Convert_Color(color(r.colors, i));
	if (r.light.data) for (int i = 0; i < m_vertices; ++i)
	{
		Vector4 c = color(r.light, i);
		if (!r.colors.data) c.W = 1.0f;
		else { const Vector4 old = Convert_Color(m_colors[i]); c.X = old.X * c.X; c.Y = old.Y * c.Y; c.Z = old.Z * c.Z; c.W = old.W; }
		m_colors[i] = Convert_Color(c);
	}

	const int fromFile = (int)r.looks.size();
	for (int k = fromFile; k < m_materialCount; ++k) // as EA's material is when nothing is set
	{
		Look plain; memset((void *)&plain.info, 0, sizeof plain.info);
		for (W3dRGBStruct *c : {&plain.info.Ambient, &plain.info.Diffuse}) c->R = c->G = c->B = 255;
		plain.info.Opacity = 1.0f; r.looks.push_back(plain);
	}
	bool dark = true; // materials that only glow need no lamps
	const bool lamps = !(m_flags & PRELIT_VERTEX);
	bool uses[MeshMatDescClass::MAX_PASSES][3] = {};
	for (int k = 0; k < m_passCount; ++k)
	{
		Pass &pass = r.passes[k];
		if (!r.of[k].material.data) pass.material = (uint16)(fromFile + k);
		std::vector<bool> used(r.looks.size());
		if (pass.materialOf) { for (int i = 0; i < m_vertices; ++i) if (pass.materialOf[i] != NONE) used[pass.materialOf[i]] = true; }
		else if (pass.material != NONE) used[pass.material] = true;
		bool (&any)[3] = uses[k];
		for (size_t i = 0; i < used.size(); ++i) if (used[i])
		{
			Look &l = r.looks[i];
			l.diffuse = pass.colored ? V::COLOR1 : V::MATERIAL; l.lighting = lamps;
			for (int stage = 0; stage < 2; ++stage) l.uvs[stage] = pass.uvs[stage] < 0 ? 0 : pass.uvs[stage];
			const W3dRGBStruct *c[3] = {&l.info.Diffuse, &l.info.Ambient, &l.info.Emissive};
			for (int j = 0; j < 3; ++j) any[j] |= c[j]->R || c[j]->G || c[j]->B;
		}
		if (!m_colors || !pass.colored) continue;
		const bool diffuse = any[0], ambient = any[1], glow = any[2];
		const bool glows = !diffuse && !ambient && glow;
		if (!glows && m_passCount != 1 && m_vertices) dark = false;
		if (!glows && (glow || (!diffuse && !ambient))) continue;
		for (int i = 0; i < m_vertices; ++i)
		{
			const int number = pass.materialOf ? pass.materialOf[i] : pass.material;
			if (number == NONE) continue;
			Look &l = r.looks[number];
			const Vector3 by = l.color(glows ? l.info.Emissive : diffuse ? l.info.Diffuse : l.info.Ambient);
			Vector4 c = Convert_Color(m_colors[i]);
			c.X *= by.X; c.Y *= by.Y; c.Z *= by.Z; c.W *= l.info.Opacity;
			m_colors[i] = Convert_Color(c);
			l.ambient = ambient ? V::COLOR1 : V::MATERIAL;
			l.diffuse = ambient && !diffuse ? V::MATERIAL : V::COLOR1;
		}
	}
	if (dark && m_colors) for (int k = 0; k < m_passCount; ++k) if (r.passes[k].colored && !uses[k][0] && !uses[k][1] && uses[k][2])
	{
		const Pass &pass = r.passes[k];
		if (pass.materialOf) { for (int i = 0; i < m_vertices; ++i) if (pass.materialOf[i] != NONE) r.looks[pass.materialOf[i]].lighting = false; }
		else if (pass.material != NONE) r.looks[pass.material].lighting = false;
	}
	for (int i = 0; i < m_materialCount; ++i) m_materials[i] = ::material(r.looks[i], i);
}

bool MeshModelClass::load(const Piece &file)
{
	if (models::mode == models::OURS) return read(file);
	OldMeshModelClass *old = before(file);
	if (models::mode == models::OLD) { if (!old) return false; take(*old); m_old = old; return true; }
	const bool ok = read(file);
	if (ok != (old != nullptr)) models::differs("a part is read: %d, before %d", ok, old != nullptr);
	if (ok) { m_old = old; sameAs(*old); }
	return ok;
}

// ---- questions

void MeshModelClass::Get_Bounding_Box(AABoxClass *box) const { box->Center = (m_high + m_low) * 0.5f; box->Extent = (m_high - m_low) * 0.5f; }
void MeshModelClass::Get_Bounding_Sphere(SphereClass *sphere) const { sphere->Center = m_middle; sphere->Radius = m_radius; }

bool MeshModelClass::Cast_Ray(RayCollisionTestClass &ray)
{
	CastResultStruct before; if (m_old) before = *ray.Result;
	bool hit = false;
	if (models::mode == models::OLD) return m_old->Cast_Ray(ray);
	for (int i = 0; i < m_polygons; ++i)
	{
		Vector3 normal; TriClass t; t.N = &normal;
		t.V[0] = m_places + m_triangles[i].I; t.V[1] = m_places + m_triangles[i].J; t.V[2] = m_places + m_triangles[i].K;
		t.Compute_Normal();
		if (CollisionMath::Collide(ray.Ray, t, ray.Result)) hit = true;
		if (ray.Result->StartBad) { hit = true; break; }
	}
	if (m_old)
	{
		RayCollisionTestClass again(ray.Ray, &before, ray.CollisionType, ray.CheckTranslucent, ray.CheckHidden);
		const bool was = m_old->Cast_Ray(again);
		if (was != hit || !models::sameBits(&before.Fraction, &ray.Result->Fraction, 4) || before.StartBad != ray.Result->StartBad) models::differs("a ray at %s: hit %d at %.9g, before %d at %.9g", m_name, hit, ray.Result->Fraction, was, before.Fraction);
		++models::compared[models::RAYS];
	}
	return hit;
}

void MeshModelClass::scale(float by)
{
	const Vector3 all(by, by, by);
	for (int i = 0; i < m_vertices; ++i) { m_places[i].X *= by; m_places[i].Y *= by; m_places[i].Z *= by; }
	m_low.Scale(all); m_high.Scale(all); m_middle.Scale(all); m_radius *= by;
	if (m_old)
	{
		m_old->Make_Geometry_Unique(); m_old->Scale(all);
		if (models::mode == models::COMPARE) sameAs(*m_old);
	}
}
