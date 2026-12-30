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
// Coldwake: models, animations, textures and fonts by name. Derived from EA's assetmgr.cpp, W3DAssetManager.cpp, agg_def.cpp and nullrobj.cpp.
#include "models/store.h"
#include "models/box.h"
#include "models/clip.h"
#include "models/figure.h"
#include "models/mesh.h"
#include "WWLib/ffactory.h"
#include "WWLib/WWFILE.h"
#include "WW3D2/render2dsentence.h"
#include <algorithm>
#include <cmath>

using models::Piece;
using models::Pieces;
using models::Plan;

WW3DAssetManager *WW3DAssetManager::s_only = nullptr;

template<size_t N> static std::string text(const char (&from)[N]) { return std::string(from, strnlen(from, N)); }

// ---- kinds of models

namespace
{
// Shows nothing. Three models of the game (EXHydrant, EXDrTExp01, EXLeafFall) are old particle emitters; objects that use them must still find a model.
class EmptyPart : public RenderObjClass
{
	std::string m_name;
public:
	explicit EmptyPart(const std::string &name) : m_name(name) {}
	virtual RenderObjClass *Clone() const override { return new EmptyPart(m_name); }
	virtual int Class_ID() const override { return CLASSID_NULL; }
	virtual const char *Get_Name() const override { return m_name.c_str(); }
	virtual void Get_Obj_Space_Bounding_Sphere(SphereClass &sphere) const override { sphere.Center.Set(0, 0, 0); sphere.Radius = 0.1f; }
	virtual void Get_Obj_Space_Bounding_Box(AABoxClass &box) const override { box.Center.Set(0, 0, 0); box.Extent.Set(0.1f, 0.1f, 0.1f); }
};

// Copies of one object.
struct Copies : Plan
{
	RenderObjClass *object;
	explicit Copies(RenderObjClass *takes) : object(takes) {}
	virtual ~Copies() override { object->Release_Ref(); }
	virtual RenderObjClass *make() override { return object->Clone(); }
};

// A model with other models on its bones.
struct Aggregate : Plan
{
	std::string name, base;
	std::vector<std::pair<std::string, std::string>> parts; // model, bone

	bool load(const Piece &file)
	{
		W3dAggregateHeaderStruct head;
		W3dAggregateInfoStruct info;
		W3dAggregateSubobjectStruct part;
		for (Pieces p = file.inside(); p.next();)
		{
			if (p.id == W3D_CHUNK_AGGREGATE_HEADER) { if (!p.read(head)) return false; name = text(head.Name); }
			if (p.id != W3D_CHUNK_AGGREGATE_INFO) continue;
			if (!p.read(info)) return false;
			base = text(info.BaseModelName);
			for (uint32 i = 0; i < info.SubobjectCount; ++i)
			{
				if (!p.read(part, sizeof info + i * (uint32)sizeof part)) return false;
				parts.push_back({text(part.SubobjectName), text(part.BoneName)});
			}
		}
		return !name.empty();
	}

	virtual RenderObjClass *make() override
	{
		RenderObjClass *model = WW3DAssetManager::Get_Instance()->Create_Render_Obj(base.c_str());
		if (!model) return nullptr;
		for (const auto &part : parts) if (RenderObjClass *object = WW3DAssetManager::Get_Instance()->Create_Render_Obj(part.first.c_str()))
		{
			model->Add_Sub_Object_To_Bone(object, part.second.c_str());
			object->Release_Ref();
		}
		model->Set_Name(name.c_str());
		return model;
	}
};
}

// ---- reading

void WW3DAssetManager::add(const std::string &name, Plan *plan)
{
	std::unique_ptr<Plan> own(plan);
	if (!find(name.c_str())) m_plans.emplace(name, std::move(own)); // the first one stays
}

bool WW3DAssetManager::Load_3D_Assets(const char *name)
{
	const std::string file(name), base = file.substr(0, file.rfind('.'));
	if (find(base.c_str())) return true;
	std::vector<char> all;
	FileClass *from = _TheFileFactory->Get_File(name);
	if (!from) return false;
	const bool there = from->Is_Available() && from->Open();
	if (there)
	{
		all.resize(std::max(0, from->Size()));
		all.resize(std::max(0, from->Read(all.data(), (int)all.size())));
		from->Close();
	}
	_TheFileFactory->Return_File(from);

	for (Pieces piece(all.data(), (uint32)all.size()); piece.next();) switch (piece.id)
	{
		case W3D_CHUNK_HIERARCHY:
		{
			HTreeClass tree;
			if (tree.load(piece)) m_skeletons.emplace(tree.Get_Name(), tree);
			break;
		}
		case W3D_CHUNK_ANIMATION:
		case W3D_CHUNK_COMPRESSED_ANIMATION:
		{
			models::Clip *clip = new models::Clip;
			if (!clip->load(piece) || !m_clips.emplace(clip->Get_Name(), clip).second) clip->Release_Ref();
			break;
		}
		case W3D_CHUNK_HLOD:
		{
			models::Figure *figure = new models::Figure;
			if (figure->load(piece)) add(figure->name, figure); else delete figure;
			break;
		}
		case W3D_CHUNK_AGGREGATE:
		{
			Aggregate *aggregate = new Aggregate;
			if (aggregate->load(piece)) add(aggregate->name, aggregate); else delete aggregate;
			break;
		}
		case W3D_CHUNK_MESH:
		{
			MeshModelClass *model = new MeshModelClass;
			if (model->load(piece)) add(model->Get_Name(), new Copies(new MeshClass(model))); else model->Release_Ref();
			break;
		}
		case W3D_CHUNK_BOX:
		{
			W3dBoxStruct box;
			if (piece.read(box)) add(text(box.Name), new Copies(new BoxPart(box)));
			break;
		}
		case W3D_CHUNK_NULL_OBJECT:
		{
			W3dNullObjectStruct empty;
			if (piece.read(empty)) add(text(empty.Name), new Copies(new EmptyPart(text(empty.Name))));
			break;
		}
		case W3D_CHUNK_EMITTER:
		{
			W3dEmitterHeaderStruct head;
			for (Pieces p = piece.inside(); p.next();) if (p.id == W3D_CHUNK_EMITTER_HEADER && p.read(head)) add(text(head.Name), new Copies(new EmptyPart(text(head.Name))));
			break;
		}
	}
	return there;
}

bool WW3DAssetManager::loadFor(const std::string &name)
{
	const std::string file = name + ".w3d";
	if (file.size() >= MAX_PATH) return false;
	return Load_3D_Assets(file.c_str()) || Load_3D_Assets(("..\\" + file).c_str());
}

// ---- models

Plan *WW3DAssetManager::find(const char *name)
{
	const auto it = m_plans.find(name);
	if (it != m_plans.end()) return it->second.get();
	if (stricmp(name, "NULL") != 0) return nullptr;
	return m_plans.emplace("NULL", new Copies(new EmptyPart("NULL"))).first->second.get(); // always there
}

Plan *WW3DAssetManager::findOrLoad(const char *name)
{
	if (Plan *plan = find(name)) return plan;
	loadFor(std::string(name, strcspn(name, "."))); // a part has the name "model.part"
	return find(name);
}

RenderObjClass *WW3DAssetManager::Create_Render_Obj(const char *name)
{
	Plan *plan = findOrLoad(name);
	return plan ? plan->make() : nullptr;
}

// The color of a player belongs to the object, not to the mesh, so copies share one mesh. Only a mesh with a moving texture and a place for the color
// (in the texture, or the whole mesh) needs one of its own.
static void giveOwnMeshes(RenderObjClass *object)
{
	if (object->Class_ID() == RenderObjClass::CLASSID_HLOD) for (int i = 0; i < object->Get_Num_Sub_Objects(); ++i)
	{
		RenderObjClass *part = object->Get_Sub_Object(i);
		giveOwnMeshes(part);
		part->Release_Ref();
	}
	if (object->Class_ID() != RenderObjClass::CLASSID_MESH) return;
	MeshClass *mesh = (MeshClass *)object;
	MeshModelClass *model = mesh->Peek_Model();
	if (!model->moves()) return;
	const char *name = mesh->Get_Name(), *dot = strchr(name, '.');
	bool colored = _strnicmp(dot && dot[1] ? dot + 1 : name, "HOUSECOLOR", 10) == 0;
	for (int i = 0; i < model->textures() && !colored; ++i) colored = _strnicmp(model->texture(i)->Get_Texture_Name(), "ZHC", 3) == 0;
	if (colored) mesh->Make_Unique();
}

RenderObjClass *WW3DAssetManager::Create_Render_Obj(const char *name, float scale, int color)
{
	const bool scaled = std::fabs(scale - 1.0f) > 0.01f, colored = (color & 0xFFFFFF) != 0; // black: no color
	if (!scaled && !colored) return Create_Render_Obj(name);
	char how[64];
	snprintf(how, sizeof how, "#%d!%g!#", color, scale);
	const std::string changed = std::string(how) + name;
	Plan *plan = find(changed.c_str());
	if (!plan)
	{
		RenderObjClass *object = Create_Render_Obj(name);
		if (!object) return nullptr;
		if (scaled) object->Scale(scale);
		if (colored) giveOwnMeshes(object);
		add(changed, new Copies(object));
		plan = find(changed.c_str());
	}
	RenderObjClass *object = plan->make();
	object->Set_ObjectColor(color); // the ghosts of buildings read it back
	return object;
}

// ---- animations and skeletons

HAnimClass *WW3DAssetManager::Get_HAnim(const char *name)
{
	auto it = m_clips.find(name);
	if (it == m_clips.end())
	{
		const char *dot = strchr(name, '.');
		if (!dot || m_missingClips.count(name)) return nullptr;
		loadFor(dot + 1);
		it = m_clips.find(name);
		if (it == m_clips.end()) { m_missingClips.insert(name); return nullptr; }
	}
	it->second->Add_Ref();
	return it->second;
}

const HTreeClass *WW3DAssetManager::Get_HTree(const char *name)
{
	auto it = m_skeletons.find(name);
	if (it == m_skeletons.end()) { loadFor(name); it = m_skeletons.find(name); }
	return it == m_skeletons.end() ? nullptr : &it->second;
}

// ---- textures

TextureClass *WW3DAssetManager::Get_Texture(const char *name, MipCountType levels, WW3DFormat format)
{
	if (!name || !*name) return nullptr;
	TextureClass *&texture = m_textures[name];
	if (!texture)
	{
		std::string lower(name);
		for (char &c : lower) c = (char)tolower((unsigned char)c);
		texture = NEW_REF(TextureClass, (lower.c_str(), nullptr, levels, format, true, _strnicmp(name, "ZHC", 3) != 0)); // those with player colors stay sharp
	}
	texture->Add_Ref();
	return texture;
}

void WW3DAssetManager::Release_All_Textures()
{
	for (const auto &one : m_textures) one.second->Release_Ref();
	m_textures.clear();
}

void WW3DAssetManager::Release_Unused_Assets()
{
	for (auto it = m_textures.begin(); it != m_textures.end();)
	{
		if (it->second->Num_Refs() > 1) { ++it; continue; }
		it->second->Release_Ref();
		it = m_textures.erase(it);
	}
}

// ---- fonts

FontCharsClass *WW3DAssetManager::Get_FontChars(const char *name, int size, bool bold)
{
	for (FontCharsClass *font : m_fonts) if (font->Is_Font(name, size, bold)) { font->Add_Ref(); return font; }
	FontCharsClass *font = NEW_REF(FontCharsClass, ());
	if (!font->Initialize_GDI_Font(name, size, bold)) { font->Release_Ref(); return nullptr; }
	font->Add_Ref();
	m_fonts.push_back(font);
	return font;
}

void WW3DAssetManager::Free_All_FontChars_Glyph_Caches()
{
	for (FontCharsClass *font : m_fonts) font->Free_Glyph_Cache();
}

// ---- letting go

void WW3DAssetManager::Free_Assets()
{
	m_plans.clear();
	for (const auto &one : m_clips) one.second->Release_Ref();
	m_clips.clear();
	m_skeletons.clear();
	MeshModelClass::forgetMaterials();
	Release_All_Textures();
	for (FontCharsClass *font : m_fonts) font->Release_Ref();
	m_fonts.clear();
}

void WW3DAssetManager::Free_Assets_With_Exclusion_List(const std::set<std::string> &keep)
{
	for (auto it = m_plans.begin(); it != m_plans.end();)
	{
		const std::string &name = it->first; // "model.part", or "#..." for a changed one: those go
		if (name.find('#') == std::string::npos && keep.count(name.substr(0, name.find('.')))) ++it; else it = m_plans.erase(it);
	}
	for (auto it = m_clips.begin(); it != m_clips.end();)
	{
		const size_t dot = it->first.find('.');
		if (it->second->Num_Refs() > 1 || (dot != std::string::npos && keep.count(it->first.substr(dot + 1)))) { ++it; continue; }
		it->second->Release_Ref();
		it = m_clips.erase(it);
	}
	for (auto it = m_skeletons.begin(); it != m_skeletons.end();) if (keep.count(it->first)) ++it; else it = m_skeletons.erase(it);
	MeshModelClass::forgetMaterials();
	Release_Unused_Assets();
}
