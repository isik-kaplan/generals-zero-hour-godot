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
// Coldwake: the points, triangles and materials of one part of a model. Replaces EA's MeshGeometryClass, MeshMatDescClass and MeshModelClass.
#pragma once

#include "models/models.h"
#include "WWLib/refcount.h"
#include "WWMath/Vector3i.h"
#include "WWMath/vector2.h"
#include "WWMath/vector3.h"
#include "WW3D2/shader.h"
#include "WW3D2/w3derr.h"
#include <vector>

class AABoxClass;
class OldMeshModelClass;
class RayCollisionTestClass;
class SphereClass;
class TextureClass;
class VertexMaterialClass;
typedef Vector3i16 TriIndex;

struct MeshMatDescClass { enum { MAX_PASSES = 4, MAX_TEX_STAGES = 2, MAX_UV_ARRAYS = MAX_PASSES * MAX_TEX_STAGES }; };

class MeshModelClass : public RefCountClass
{
public:
	enum FlagsType { SORT = 0x10, TWO_SIDED = 0x100, ALIGNED = 0x200, SKIN = 0x400, ORIENTED = 0x800, CAST_SHADOW = 0x1000, PRELIT_VERTEX = 0x2000, PRELIT_LIGHTMAP_MULTI_PASS = 0x4000, ALLOW_NPATCHES = 0x10000 };

	MeshModelClass();
	MeshModelClass(const MeshModelClass &);
	virtual ~MeshModelClass() override;
	MeshModelClass &operator=(const MeshModelClass &) = delete;

	bool load(const models::Piece &file); // no: the file is broken

	const char *Get_Name() const { return m_name; }
	void Set_Name(const char *name);
	int Get_Flag(FlagsType flag) const { return m_flags & flag; }
	int attributes() const { return m_attributes; } // as the file has them
	void Set_Sort_Level(int level) { m_sortLevel = (char)level; }
	int Get_Polygon_Count() const { return m_polygons; }
	int Get_Vertex_Count() const { return m_vertices; }
	int Get_Pass_Count() const { return m_passCount; }

	const TriIndex *Get_Polygon_Array() const { return m_triangles; }
	Vector3 *Get_Vertex_Array() { return m_places; }
	const Vector3 *Get_Vertex_Normal_Array() const { return m_normals; }
	const uint16 *Get_Vertex_Bone_Links() const { return m_bones; }
	const Vector2 *Get_UV_Array(int pass = 0, int stage = 0) const { const int set = m_passes[pass].uvs[stage]; return set < 0 ? nullptr : m_uvs + (size_t)set * m_vertices; }
	const Vector2 *Get_UV_Array_By_Index(int set) const { return set < m_uvSets ? m_uvs + (size_t)set * m_vertices : nullptr; }
	unsigned *Get_Color_Array(int set, bool = true) { return set == 0 ? m_colors : nullptr; }

	VertexMaterialClass *Peek_Material(int vertex, int pass = 0) const { const Pass &p = m_passes[pass]; const int i = p.materialOf ? p.materialOf[vertex] : p.material; return i == NONE ? nullptr : m_materials[i]; }
	ShaderClass Get_Shader(int polygon, int pass = 0) const { const Pass &p = m_passes[pass]; const int i = p.shaderOf ? p.shaderOf[polygon] : p.shader; return i == NONE ? ShaderClass(0) : m_shaders[i]; }
	TextureClass *Peek_Texture(int polygon, int pass = 0, int stage = 0) const { const Pass &p = m_passes[pass]; const int i = p.textureOf[stage] ? p.textureOf[stage][polygon] : p.texture[stage]; return i == NONE ? nullptr : m_textures[i]; }
	bool Has_Shader_Array(int pass) const { return m_passes[pass].shaderOf != nullptr; }
	bool Has_Texture_Array(int pass, int stage) const { return m_passes[pass].textureOf[stage] != nullptr; }
	ShaderClass Get_Single_Shader(int pass = 0) const { const int i = m_passes[pass].shader; return i == NONE ? ShaderClass(0) : m_shaders[i]; }
	TextureClass *Peek_Single_Texture(int pass = 0, int stage = 0) const { const int i = m_passes[pass].texture[stage]; return i == NONE ? nullptr : m_textures[i]; }

	int materials() const { return m_materialCount; }
	VertexMaterialClass *material(int i) const { return m_materials[i]; }
	int textures() const { return m_textureCount; }
	TextureClass *texture(int i) const { return m_textures[i]; }
	void setTexture(int i, TextureClass *texture);
	bool moves() const; // a texture that slides, turns or changes: it runs from the moment this was made, so two of these are never the same

	void Get_Bounding_Box(AABoxClass *box) const;
	void Get_Bounding_Sphere(SphereClass *sphere) const;
	bool Cast_Ray(RayCollisionTestClass &ray);
	void scale(float by); // only when nobody else uses it

	static void forgetMaterials(); // those that no model uses any more

private:
	enum { NONE = 0xffff };
	struct Pass
	{
		uint16 *materialOf = nullptr, *shaderOf = nullptr, *textureOf[2] = {}; // for each point or triangle; none: they all have the same
		uint16 material = NONE, shader = NONE, texture[2] = {NONE, NONE};
		signed char uvs[2] = {-1, -1};
		bool colored = false;
	};
	struct Reading;
	bool read(const models::Piece &file);
	bool readMaterials(const models::Piece &from, Reading &r);
	void paint(Reading &r);
	template<class F> void lists(Pass *passes, const Reading *wanted, const char *name, F f);
	void room(Reading &r); // one block of memory for all lists
	static OldMeshModelClass *before(const models::Piece &file); // EA's answer
	void take(OldMeshModelClass &old);
	void sameAs(OldMeshModelClass &old);

	char *m_memory = nullptr; // all lists in one block
	const char *m_name = "";
	Vector3 *m_places = nullptr, *m_normals = nullptr;
	Vector2 *m_uvs = nullptr;
	unsigned *m_colors = nullptr;
	TriIndex *m_triangles = nullptr;
	uint16 *m_bones = nullptr;
	Pass *m_passes = nullptr;
	VertexMaterialClass **m_materials = nullptr;
	TextureClass **m_textures = nullptr;
	ShaderClass *m_shaders = nullptr;
	size_t m_size = 0;
	Vector3 m_low, m_high, m_middle;
	float m_radius = 1;
	int m_flags = 0, m_attributes = 0, m_polygons = 0, m_vertices = 0;
	uint16 m_materialCount = 0, m_textureCount = 0, m_shaderCount = 0;
	signed char m_passCount = 0, m_uvSets = 0;
	char m_sortLevel = 0;
	bool m_ownName = false;
	OldMeshModelClass *m_old = nullptr; // for ZHE_OLD and ZHE_COMPARE
};
typedef MeshModelClass MeshGeometryClass;

// The list of materials and textures of a part, for those who go through them.
class MaterialInfoClass : public RefCountClass
{
	MeshModelClass *m_model;
public:
	explicit MaterialInfoClass(MeshModelClass *model) : m_model(model) { m_model->Add_Ref(); }
	virtual ~MaterialInfoClass() override { m_model->Release_Ref(); }
	int Vertex_Material_Count() const { return m_model->materials(); }
	int Texture_Count() const { return m_model->textures(); }
	VertexMaterialClass *Peek_Vertex_Material(int i) const { return m_model->material(i); }
	TextureClass *Peek_Texture(int i) const { return m_model->texture(i); }
	void Replace_Texture(int i, TextureClass *texture) { m_model->setTexture(i, texture); }
};
