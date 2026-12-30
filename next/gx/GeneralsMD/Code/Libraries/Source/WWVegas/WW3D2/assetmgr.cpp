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

/* $Header: /Commando/Code/ww3d2/assetmgr.cpp 43    11/01/01 1:11a Jani_p $ */
/***********************************************************************************************
 ***                            Confidential - Westwood Studios                              ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Commando                                                     *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/assetmgr.cpp                           $*
 *                                                                                             *
 *                   Org Author:: Greg_h                                                       *
 *                                                                                             *
 *                       Author : Kenny Mitchell                                               *
 *                                                                                             *
 *                     $Modtime:: 08/05/02 10:14a                                              $*
 *                                                                                             *
 *                    $Revision:: 46                                                          $*
 *                                                                                             *
 * 06/27/02 KM Texture class abstraction																			*
 * 07/01/02 KM Shader library integration
 * 08/05/02 KM Texture class redesign (revisited)
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "assetmgr.h"
#include <assert.h>

#include "WWLib/bittype.h"
#include "WWLib/chunkio.h"
#include "WWLib/realcrc.h"

#include "WWDebug/wwdebug.h"

#include "texture.h"
#include "font3d.h"
#include "render2dsentence.h"		// for FontCharsClass
#include "proto.h"
#include "ww3d.h"
#include "WWLib/ffactory.h"
#include "boxrobj.h"
#include "nullrobj.h"
#include "agg_def.h"
#include "WWLib/wwstring.h"
#include "WWDebug/wwmemlog.h"
#include "w3dexclusionlist.h"
#include <WWLib/INI.h>
#include <windows.h>
#include <d3dx8core.h>
#include "WWDebug/wwprofile.h"
#include "assetstatus.h"
#include "models/clip.h"
#include "models/figure.h"
#include "models/mesh.h"
#include "models/old_reader.h"
#include <vector>


/*
** Static member variable which keeps track of the single instanced asset manager
*/
WW3DAssetManager *		WW3DAssetManager::TheInstance = nullptr;

/*
** Static instance of the Null prototype.  This render object is special cased
** to always be available...
*/
static NullPrototypeClass _NullPrototype;


WW3DAssetManager::WW3DAssetManager() :
	PrototypeLoaders		(PROTOLOADERS_VECTOR_SIZE),

	WW3D_Load_On_Demand		(false),
	Activate_Fog_On_Load		(false),
	MetalManager(nullptr)
{
	assert(TheInstance == nullptr);
	TheInstance = this;

	// set the growth rates
	PrototypeLoaders.Set_Growth_Step(PROTOLOADERS_GROWTH_RATE);

	// install the default loaders
	Register_Prototype_Loader(&_BoxLoader);
	Register_Prototype_Loader(&_AggregateLoader);
	Register_Prototype_Loader(&_NullLoader);
	Register_Prototype_Loader(&_EmitterLoader);

}


WW3DAssetManager::~WW3DAssetManager()
{
	delete MetalManager;

	Free();
	TheInstance = nullptr;
}

void WW3DAssetManager::Free()
{
	Free_Assets();
}


void WW3DAssetManager::Free_Assets()
{
	WWPROFILE( "WW3DAssetManager::Free_Assets" );

	for (auto &one : Prototypes) one.second->DeleteSelf();
	Prototypes.clear();
	for (auto &one : Clips) one.second->Release_Ref();
	Clips.clear();
	Skeletons.clear();
	MeshModelClass::forgetMaterials();

	// release all my references to the materials
	Release_All_Textures();
	Release_All_Font3DDatas();
	Release_All_FontChars();

	// Close down cache if it is open.
	// NONONONOO.... Don't close it as we might want to free the assets and still be able to load textures.
//	Close_Texture_File_Cache();
}


// Release all assets that are referenced only by the asset manager.
void WW3DAssetManager::Release_Unused_Assets()
{
	// release all references to objects that have only one reference on them
	// and remove them from our lists.
	Release_Unused_Textures();
	Release_Unused_Font3DDatas();
}

// Checks if each prototype is named or is a child of something named in the given exclusion list.
void WW3DAssetManager::Free_Assets_With_Exclusion_List(const DynamicVectorClass<StringClass> & exclusion_names)
{
	// Build an exclusion list object that will do the real filtering work for us
	W3DExclusionListClass exclusion_list(exclusion_names);

	for (auto it = Prototypes.begin(); it != Prototypes.end();) {
		if (exclusion_list.Is_Excluded(it->second)) { ++it; continue; }
		it->second->DeleteSelf();
		it = Prototypes.erase(it);
	}
	for (auto it = Clips.begin(); it != Clips.end();) {
		if (it->second->Num_Refs() > 1 || exclusion_list.Is_Excluded(it->second)) { ++it; continue; }
		it->second->Release_Ref();
		it = Clips.erase(it);
	}
	for (auto it = Skeletons.begin(); it != Skeletons.end();) {
		if (exclusion_list.Is_Excluded(&it->second)) ++it; else it = Skeletons.erase(it);
	}

	MeshModelClass::forgetMaterials();

	// release references to textures that are not used
	Release_Unused_Textures();

}

// Creates a list of the W3D files that are loaded.
// WARNING: As in other places in the code, we are assuming that w3d filenames match the "top-level"
// render object contained within them!
void WW3DAssetManager::Create_Asset_List(DynamicVectorClass<StringClass> & model_list)
{
	// - sub objects have a '.' in their name, changed objects a '#'
	for (const auto &one : Prototypes) {
		if (one.first.find_first_of("#.") == std::string::npos) model_list.Add(StringClass(one.first.c_str()));
	}

	// the w3d files of the animations
	for (const auto &one : Clips) {
		const size_t dot = one.first.find('.');
		if (dot != std::string::npos) model_list.Add(StringClass(one.first.c_str() + dot + 1));
	}
}


bool WW3DAssetManager::Load_3D_Assets( const char * filename )
{
	bool result = false;

	FileClass * file = _TheFileFactory->Get_File( filename );
	if ( file ) {
		if ( file->Is_Available() ) {
			result = WW3DAssetManager::Load_3D_Assets( *file );
		} else {
			WWDEBUG_SAY(("Missing asset '%s'.", filename));
		}
		_TheFileFactory->Return_File( file );
	}

	return result;
}


bool WW3DAssetManager::Load_3D_Assets(FileClass & w3dfile)
{
	WWPROFILE( "WW3DAssetManager::Load_3D_Assets" );
	if (!w3dfile.Open()) {
		return false;
	}

	// Coldwake: the whole file at once, and its pieces are looked at in memory.
	std::vector<char> all(w3dfile.Size());
	const int got = w3dfile.Read(all.data(), (int)all.size());
	w3dfile.Close();

	for (models::Pieces piece(all.data(), got > 0 ? got : 0); piece.next();) {

		switch (piece.id) {

			case W3D_CHUNK_HIERARCHY:
			{
				HTreeClass tree;
				if (tree.load(piece)) Skeletons.emplace(tree.Get_Name(), tree); // the first one stays
				break;
			}

			case W3D_CHUNK_ANIMATION:
			case W3D_CHUNK_COMPRESSED_ANIMATION:
			{
				models::Clip * clip = NEW_REF(models::Clip,());
				if (!clip->load(piece) || !Clips.emplace(clip->Get_Name(), clip).second) clip->Release_Ref();
				break;
			}

			default:
				Load_Prototype(piece);
				break;
		}
	}

	return true;
}


// The Add_Prototype call is responsible for adding the prototype to the Prototypes list.
bool WW3DAssetManager::Load_Prototype(const models::Piece & piece)
{
	WWPROFILE( "WW3DAssetManager::Load_Prototype" );
	WWMEMLOG(MEM_GEOMETRY);

	/*
	** Get the chunk id
	*/
	int chunk_id = piece.id;

	/*
	** Find a loader that handles that type of chunk
	*/
	PrototypeLoaderClass * loader = Find_Prototype_Loader(chunk_id);
	PrototypeClass * newproto = nullptr;

	if (chunk_id == W3D_CHUNK_HLOD) {

		models::Figure * figure = new models::Figure;
		if (figure->load(piece)) newproto = figure; else figure->DeleteSelf();

	} else if (chunk_id == W3D_CHUNK_MESH) {

		MeshModelClass * model = NEW_REF(MeshModelClass,());
		if (model->load(piece)) {
			MeshClass * mesh = NEW_REF(MeshClass,(model));
			newproto = W3DNEW PrimitivePrototypeClass(mesh);
			mesh->Release_Ref();
		} else {
			model->Release_Ref();
		}

	} else if (loader != nullptr) {

		/*
		** Ask it to create a prototype from the contents of the
		** chunk.
		*/
		models::OldReader old(piece);
		newproto = loader->Load_W3D(old.load);

	} else {

		/*
		** Warn user about an unknown chunk type
		*/
		WWDEBUG_SAY(("Unknown chunk type encountered!  Chunk Id = %d",chunk_id));
		return false;
	}

	/*
	** Now, see if the prototype that we loaded has a duplicate
	** name with any of our currently loaded prototypes (can't have that!)
	*/
	if (newproto != nullptr) {

		if (!Render_Obj_Exists(newproto->Get_Name())) {

			/*
			** Add the new, unique prototype to our list
			*/
			Add_Prototype(newproto);

		} else {

			/*
			** Warn the user about a name collision with this prototype
			** and dump it
			*/
			WWDEBUG_SAY(("Render Object Name Collision: %s",newproto->Get_Name()));
			newproto->DeleteSelf();
			newproto = nullptr;
			return false;
		}

	} else {

		/*
		** Warn user that a prototype was not generated from this
		** chunk type
		*/
		WWDEBUG_SAY(("Could not generate prototype!  Chunk  = %d",chunk_id));
		return false;
	}

	return true;
}


// This function will create any type of render object. I.e. if you pass in the name of an HModel,
// it will create an hmodel for you.
RenderObjClass * WW3DAssetManager::Create_Render_Obj(const char * name)
{
	WWPROFILE( "WW3DAssetManager::Create_Render_Obj" );
	WWMEMLOG(MEM_GEOMETRY);

	// Try to find a prototype
	PrototypeClass * proto = Find_Prototype(name);

	if (WW3D_Load_On_Demand && proto == nullptr && strlen(name) + sizeof(".w3d") <= MAX_PATH) {
		// If we didn't find one, try to load on demand
		AssetStatusClass::Peek_Instance()->Report_Load_On_Demand_RObj(name);

		char filename [MAX_PATH];
		const char *mesh_name = ::strchr (name, '.');
		if (mesh_name != nullptr) {
			::lstrcpyn (filename, name, (int)(mesh_name - name) + 1);
			::lstrcat (filename, ".w3d");
		} else {
			snprintf( filename, ARRAY_SIZE(filename), "%s.w3d", name);
		}

		// If we can't find it, try the parent directory
		if ( Load_3D_Assets( filename ) == false ) {
			StringClass	new_filename(StringClass("..\\"),true);
			new_filename+=filename;
			Load_3D_Assets( new_filename );
		}

		proto = Find_Prototype(name);		// try again
	}

	if (proto == nullptr) {
		static int warning_count = 0;
		// Note - objects named "#..." are scaled cached objects, so don't warn...
		if (name[0] != '#') {
			if (++warning_count <= 20) {
				WWDEBUG_SAY(("WARNING: Failed to create Render Object: %s",name));
			}
			AssetStatusClass::Peek_Instance()->Report_Missing_RObj(name);
		}
		return nullptr;		// Failed to find a prototype
	}

	return proto->Create();
}


bool WW3DAssetManager::Render_Obj_Exists(const char * name)
{
	if (Find_Prototype(name) == nullptr) return false;
	else return true;
}


// WARNING: The implementation has changed since its inception, the asset manager no longer owns the
// hanims so they need to be released by the caller.
HAnimClass *	WW3DAssetManager::Get_HAnim(const char * name)
{
	WWPROFILE( "WW3DAssetManager::Get_HAnim" );

	// Try to find the hanim
	const auto find = [this,name]() -> HAnimClass * { const auto it = Clips.find(name); if (it == Clips.end()) return nullptr; it->second->Add_Ref(); return it->second; };
	HAnimClass * anim = find();

	if (WW3D_Load_On_Demand && anim == nullptr) {
		// If we didn't find it, try to load on demand

		if ( MissingClips.find( name ) == MissingClips.end() ) {
			// if this is NOT a known missing anim

			AssetStatusClass::Peek_Instance()->Report_Load_On_Demand_HAnim(name);

			char filename[ MAX_PATH ];
			const char *animname = strchr( name, '.');
			if (animname != nullptr) {
				snprintf( filename, ARRAY_SIZE(filename), "%s.w3d", animname+1);
			} else {
				WWDEBUG_SAY(( "Animation %s has no . in the name", name ));
				WWASSERT( 0 );
				return nullptr;
			}

			// If we can't find it, try the parent directory
			if ( Load_3D_Assets( filename ) == false ) {
				StringClass	new_filename = StringClass("..\\") + filename;
				Load_3D_Assets( new_filename );
			}

			anim = find();		// Try again
			if (anim == nullptr) {
				MissingClips.insert( name );		// This is now a KNOWN missing anim
				AssetStatusClass::Peek_Instance()->Report_Missing_HAnim(name);
			}
		}
	}

	return anim;
}


// WARNING: DO NOT DELETE the HTree you get from this function, it is "owned" by the asset manager.
HTreeClass *	WW3DAssetManager::Get_HTree(const char * name)
{
	WWPROFILE( "WW3DAssetManager::Get_HTree" );

	// Try to find the htree
	const auto find = [this,name]() -> HTreeClass * { const auto it = Skeletons.find(name); return it == Skeletons.end() ? nullptr : &it->second; };
	HTreeClass * htree = find();

	if (WW3D_Load_On_Demand && htree == nullptr) {
		// If we didn't find it, try to load on demand

		AssetStatusClass::Peek_Instance()->Report_Load_On_Demand_HTree(name);

		char filename[ MAX_PATH ];
		snprintf( filename, ARRAY_SIZE(filename), "%s.w3d", name);

		// If we can't find it, try the parent directory
		if ( Load_3D_Assets( filename ) == false ) {
			StringClass	new_filename("..\\",true);
			new_filename+=filename;
			Load_3D_Assets( new_filename );
		}

		htree = find();	// Try again

		if (htree == nullptr) {
			AssetStatusClass::Peek_Instance()->Report_Missing_HTree(name);
		}
	}

	return htree;
}

TextureClass * WW3DAssetManager::Get_Texture
(
	const char * filename,
	MipCountType mip_level_count,
	WW3DFormat texture_format,
	bool allow_compression,
	TextureBaseClass::TexAssetType type,
	bool allow_reduction
)
{
	WWPROFILE( "WW3DAssetManager::Get_Texture 1" );

	/*
	** We cannot currently mip-map bumpmaps
	*/
	if (texture_format==WW3D_FORMAT_U8V8)
	{
		mip_level_count=MIP_LEVELS_1;
	}

	/*
	** Bail if the user isn't really asking for anything
	*/
	if ((filename == nullptr) || (strlen(filename) == 0))
	{
		return nullptr;
	}

	StringClass lower_case_name(filename,true);
	_strlwr(lower_case_name.Peek_Buffer());

	/*
	** See if the texture has already been loaded.
	*/
	TextureClass* tex = TextureHash.Get(lower_case_name);
	if (tex && (tex->Is_Initialized() == true) && (texture_format!=WW3D_FORMAT_UNKNOWN))
	{
		WWASSERT_PRINT(tex->Get_Texture_Format()==texture_format,("Texture %s has already been loaded with different format",filename));
	}

	/*
	** Didn't have it so we have to create a new texture
	*/
	if (!tex)
	{
		tex = NEW_REF (TextureClass, (lower_case_name, nullptr, mip_level_count, texture_format, allow_compression, allow_reduction));

		TextureHash.Insert(tex->Get_Texture_Name(),tex);
	}

	tex->Add_Ref();
	return tex;
}


void WW3DAssetManager::Release_All_Textures()
{
	/*
	** for each texture in the list, get it and release ref it
	*/

	HashTemplateIterator<StringClass,TextureClass*> ite(TextureHash);
	for (ite.First();!ite.Is_Done();ite.Next()) {
		TextureClass * tex=ite.Peek_Value();
//		WWASSERT(tex->Num_Refs()==1);	// If asset manager is releasing the texture,
														// nobody should be referencing to it anymore!
		tex->Release_Ref();
	}
	TextureHash.Remove_All();
}


// Release all textures with refcount == 1.
void WW3DAssetManager::Release_Unused_Textures()
{
	/*
	** for each texture in the list, get it, check it's refcount, and and release ref it if the
	** refcount is one.
	*/

	unsigned count=0;
	TextureClass* temp_textures[256];

	HashTemplateIterator<StringClass,TextureClass*> ite(TextureHash);
	for (ite.First();!ite.Is_Done();ite.Next()) {
		TextureClass* tex=ite.Peek_Value();
		if (tex->Num_Refs() == 1) {
			temp_textures[count++]=tex;
			if (count==256) {
				for (unsigned i=0;i<256;++i) {
					TextureHash.Remove(temp_textures[i]->Get_Texture_Name());
					temp_textures[i]->Release_Ref();
				}
				count=0;
				ite.First();	// iterator doesn't support modifying the hash table while iterating, so start from the
									// beginning.
			}
		}
	}
	for (unsigned i=0;i<count;++i) {
		TextureHash.Remove(temp_textures[i]->Get_Texture_Name());
		temp_textures[i]->Release_Ref();
	}
}


void	WW3DAssetManager::Release_All_Font3DDatas()
{
	// for each mat in the list, get it and release ref it
	Font3DDataClass *head;
	while ((head = Font3DDatas.Remove_Head()) != nullptr )	{
		head->Release_Ref();
	}
}

// Release all Font3DDatas with refcount == 1.
void	WW3DAssetManager::Release_Unused_Font3DDatas()
{
	/*
	** for each font data in the list, get it, check it's refcount, and and release ref it if the
	** refcount is one.
	*/
	SLNode<Font3DDataClass> *node, * next;
	for (	node = Font3DDatas.Head(); node; node = next) {
		next = node->Next();
		Font3DDataClass *font = node->Data();
		if (font->Num_Refs() == 1) {
			Font3DDatas.Remove(font);
			font->Release_Ref();
		}
	}
}

// Gets a pointer to a loaded FontChars or creates it.
FontCharsClass *	WW3DAssetManager::Get_FontChars( const char * name, int point_size, bool is_bold )
{
	WWPROFILE( "WW3DAssetManager::Get_FontChars" );

	// loop through and see if we already have the font chars and we can just return it.
	for ( int i = 0; i < FontCharsList.Count(); i++ ) {
		if ( FontCharsList[i]->Is_Font( name, point_size, is_bold ) ) {
			FontCharsList[i]->Add_Ref();
			return FontCharsList[i];
		}
	}

	// If one hasn't been found, try create it
	FontCharsClass * font = NEW_REF( FontCharsClass, () );
	if (font->Initialize_GDI_Font( name, point_size, is_bold ))
	{
		font->Add_Ref();
		FontCharsList.Add( font );
		return font;
	}

	font->Release_Ref();
	return nullptr;
}


void	WW3DAssetManager::Release_All_FontChars()
{
	// for each fontchars in the list, get it and release ref it
	while ( FontCharsList.Count() ) {
		FontCharsList[0]->Release_Ref();
		FontCharsList.Delete( 0 );
	}
}


void	WW3DAssetManager::Free_All_FontChars_Glyph_Caches()
{
	for ( int i = 0; i < FontCharsList.Count(); i++ ) {
		FontCharsList[i]->Free_Glyph_Cache();
	}
}

// The library will automatically install loaders for the "built-in" render object types. This
// function exists so that the user can design App-specific render objects, define a chunk format
// for them, and have the asset manager load them in like everything else.
void WW3DAssetManager::Register_Prototype_Loader(PrototypeLoaderClass * loader)
{
	WWASSERT(loader != nullptr);
	PrototypeLoaders.Add(loader);
}


PrototypeLoaderClass * WW3DAssetManager::Find_Prototype_Loader(int chunk_id)
{
	for (int i=0; i<PrototypeLoaders.Count(); i++) {
		PrototypeLoaderClass * loader = PrototypeLoaders[i];
		if (loader && loader->Chunk_Type() == chunk_id) {
			return loader;
		}
	}
	return nullptr;
}


void WW3DAssetManager::Add_Prototype(PrototypeClass * newproto)
{
	WWASSERT(newproto != nullptr);
	Prototypes[newproto->Get_Name()] = newproto;
}


PrototypeClass * WW3DAssetManager::Find_Prototype(const char * name)
{
	// Special case Null render object.  So we always have it...
	if (stricmp(name,"NULL") == 0) {
		return &(_NullPrototype);
	}

	const auto it = Prototypes.find(name);
	return it == Prototypes.end() ? nullptr : it->second;
}

/*
** Iterator Implementations.
** =====================================================================
** If the user derives a custom asset manager, you will have
** to implement iterators which can walk through your datastructures.
*/


