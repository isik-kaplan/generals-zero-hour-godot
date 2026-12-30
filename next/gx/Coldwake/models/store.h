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
// Coldwake: everything that was read from files for the picture, by name: models, skeletons, animations, textures and fonts. What is not there yet
// is read when somebody asks for it. Replaces EA's WW3DAssetManager and W3DAssetManager with their loaders and prototypes.
#pragma once

#include "models/skeleton.h"
#include "WW3D2/texture.h"
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

class FontCharsClass;
namespace models { class Clip; }
typedef models::Clip HAnimClass;
class RenderObjClass;

namespace models
{
class Clip;
// Large and small letters are the same.
struct NoCase { typedef void is_transparent; template<class A, class B> bool operator()(const A &a, const B &b) const { return stricmp(text(a), text(b)) < 0; } static const char *text(const char *s) { return s; } static const char *text(const std::string &s) { return s.c_str(); } };
template<class T> using ByName = std::map<std::string, T, NoCase>;

// Something of which any number can be made.
struct Plan
{
	virtual ~Plan() {}
	virtual RenderObjClass *make() = 0; // the caller gets a reference
};
}

class WW3DAssetManager
{
public:
	WW3DAssetManager() { s_only = this; }
	~WW3DAssetManager() { Free_Assets(); s_only = nullptr; }
	WW3DAssetManager(const WW3DAssetManager &) = delete;
	static WW3DAssetManager *Get_Instance() { return s_only; }

	// The caller gets a reference to what these give, or nothing if there is no such thing.
	RenderObjClass *Create_Render_Obj(const char *name);
	RenderObjClass *Create_Render_Obj(const char *name, float scale, int color); // for a player: a mesh that changes gets a copy for each color
	HAnimClass *Get_HAnim(const char *name); // "skeleton.animation"
	TextureClass *Get_Texture(const char *name, MipCountType levels = MIP_LEVELS_ALL, WW3DFormat format = WW3D_FORMAT_UNKNOWN);
	FontCharsClass *Get_FontChars(const char *name, int size, bool bold = false);
	const HTreeClass *Get_HTree(const char *name); // stays ours

	bool Load_3D_Assets(const char *file); // yes also when it was read before
	void Free_Assets();
	void Free_Assets_With_Exclusion_List(const std::set<std::string> &keep); // names of files without the ending
	void Release_Unused_Assets(); // textures that nobody holds
	void Release_All_Textures();
	void Free_All_FontChars_Glyph_Caches();

private:
	models::Plan *find(const char *name);
	models::Plan *findOrLoad(const char *name);
	bool loadFor(const std::string &name); // from the file with this name
	void add(const std::string &name, models::Plan *plan);

	models::ByName<std::unique_ptr<models::Plan>> m_plans;
	models::ByName<HTreeClass> m_skeletons;
	models::ByName<models::Clip *> m_clips;
	models::ByName<TextureClass *> m_textures;
	std::set<std::string, models::NoCase> m_missingClips; // no file has them
	std::vector<FontCharsClass *> m_fonts;
	static WW3DAssetManager *s_only;
};
