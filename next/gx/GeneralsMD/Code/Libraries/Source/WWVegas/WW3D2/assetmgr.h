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

/* $Header: /Commando/Code/ww3d2/assetmgr.h 19    12/17/01 7:55p Jani_p $ */
/***********************************************************************************************
 ***                            Confidential - Westwood Studios                              ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Commando                                                     *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/assetmgr.h                             $*
 *                                                                                             *
 *                       Author:: Greg_h                                                       *
 *                                                                                             *
 *                     $Modtime:: 12/15/01 4:14p                                              $*
 *                                                                                             *
 *                    $Revision:: 19                                                          $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "WWLib/Vector.h"
#include "models/skeleton.h"
#include <map>
#include <set>
#include <string>
#include "WWLib/SLIST.h"
#include "WW3D2/texture.h"
#include "WWLib/hashtemplate.h"
#include "WWLib/simplevec.h"

class	HAnimClass;
class	HTreeClass;
class	ChunkLoadClass;

namespace models
{
struct Piece;
class Clip;
// Coldwake: names of models, large and small letters are the same.
struct NoCase { typedef void is_transparent; template<class A, class B> bool operator()(const A &a, const B &b) const { return stricmp(text(a), text(b)) < 0; } static const char *text(const char *s) { return s; } static const char *text(const std::string &s) { return s.c_str(); } };
template<class T> using ByName = std::map<std::string, T, NoCase>;
}
class FileClass;
class FileFactoryClass;
class PrototypeLoaderClass;
class	Font3DDataClass;
class	FontCharsClass;
class RenderObjClass;
class HModelClass;
class PrototypeClass;
class TextureIterator;
class TextureFileCache;
class StreamingTextureClass;
struct StreamingTextureConfig;
class TextureClass;
class MetalMapManagerClass;



/*

	WW3DAssetManager

	This object is the manager of all of the 3D data.  Load your meshes, animations,
	etc etc using the Load_3D_Assets function.

	WARNING: hierarchy trees should be loaded before the meshes and animations
	which attach to them.

	-------------------------------------------------------------------------------------
	Dec 11, 1997, Asset Manager Brainstorming:

	- WW3DAssetManager will be differentiated from other game data asset managers
	(sounds, strings, etc) because they behave differently and serve different
	purposes

	- WW3D creates "clones" from the blueprints it has of render objects whereas
	Our commando data asset manager will provide the data (file images) for the
	blueprints.  Maybe the CommandoDataManager could deal in MemoryFileClasses.
	Or void * and then the ww3d manager could convert to MemoryFiles...

	- Future caching: In the case that we want to implement a caching system,
	assets must be "released" when not in use.

   - CommandoW3d asset manager asks the game data asset manager for assets by name.
	Game data manager must have a "directory" structure which maps each named
	asset to data on disk.  It then returns an image of the file once it has
	been loaded into ram.

	- Assets must be individual files, named with the asset name used in code/scripting
	We will write a tool which chops w3d files up so that all of the individual assets
	are brought out into their own file and named with the actual w3d name.

   - Data Asset Manager will load the file into ram, give it to us and forget about it
	W3d will release_ref it or delete it and the file image will go away.

	- Each time the 3d asset manager is requested for an asset, it will look through
	the render objects it has, if the asset isn't found, it will ask for the asset
	from the generic data asset manager.  When creating the actual render object,
	the 3d asset manager may find that it needs another asset (such as a hierarchy tree).
	It will then recurse, and ask for that asset.

	- Copy Mode will go away.  It will be internally set based on whether the mesh
	contains vertex animation.  All other render objects will simply "Clone".

	- Commando will derive a Cmdo3DAssetManager which knows about the special chunks
	required for the terrains.

	-------------------------------------------------------------------------------------
	July 28, 1998

	- Exposed the prototype system and added prototype loaders (PrototypeClass and
	PrototypeLoaderClass in proto.h).  This now allows the user to install his own
	loaders for new render object types.

	- Simplified the interface by removing the special purpose creation functions,
	leaving only the Create_Render_Obj function.

	- In certain cases some users need to know what kind of render object was created
	so we added a Class_ID mechanism to RenderObjClass.

	- Class_ID for render objects is not enough.  Need the asset iterator to be able
	to tell you the Class_ID of each asset in the asset manager.  This also means that
	the prototype class needs to be able to tell you the class ID.  Actually this
	code only seems to be used by tools such as SView but is needed anyway...

	-------------------------------------------------------------------------------------
	TheSuperHackers @fix xezon 08/11/2025
	The Asset Manager will now return null when it cannot find or create a valid font
	with the given inputs. This way the user knows that the requested font is unusable.
*/


class WW3DAssetManager
{

public:

	/*
	** Constructor and destructor
	*/
	WW3DAssetManager();
	virtual ~WW3DAssetManager();

	/*
	** Access to the single instance of a WW3DAssetManager.  The user
	** can subclass their own asset manager class but should only
	** create one instance.  (a violation of this will be caught with
	** a run-time assertion)
	**
	** The "official" way to get at the global asset manager is to
	** use a line of code like this:
	**	WW3DAssetManager::Get_Instance();
	*/
	static WW3DAssetManager *		Get_Instance() { return TheInstance; }

	/*
	** Load data from any type of w3d file
	*/
	virtual bool						Load_3D_Assets( const char * filename);
	virtual bool						Load_3D_Assets(FileClass & assetfile);

	/*
	** Get rid of all of the currently loaded assets
	*/
	virtual void						Free_Assets();

	/*
	**	Release any assets that only the asset manager has a reference to.
	*/
	virtual void						Release_Unused_Assets();

	/*
	** Release assets not in the given exclusion list.
	*/
	virtual void						Free_Assets_With_Exclusion_List(const DynamicVectorClass<StringClass> & model_exclusion_list);
	virtual void						Create_Asset_List(DynamicVectorClass<StringClass> & model_exclusion_list);

	/*
	** create me an instance of one of the prototype render objects
	*/
	virtual RenderObjClass *		Create_Render_Obj(const char * name);

	/*
	** query if there is a render object with the specified name
	*/
	virtual bool						Render_Obj_Exists(const char * name);


	virtual HAnimClass *				Get_HAnim(const char * name);

	/*
	** Access to textures
	*/
//	virtual AssetIterator *			Create_Texture_Iterator();

	virtual TextureClass *			Get_Texture
	(
		const char * filename,
		MipCountType mip_level_count=MIP_LEVELS_ALL,
		WW3DFormat texture_format=WW3D_FORMAT_UNKNOWN,
		bool allow_compression=true,
		TextureBaseClass::TexAssetType type=TextureBaseClass::TEX_REGULAR,
		bool allow_reduction=true
	);

	virtual void						Release_All_Textures();
	virtual void						Release_Unused_Textures();

	/*
	** Access to FontChars. Used by Render2DSentenceClass. Can return null.
	*/
	virtual FontCharsClass *		Get_FontChars( const char * name, int point_size, bool is_bold = false );

	/*
	** Discard the cached glyphs of every font without destroying the fonts.
	*/
	virtual void Free_All_FontChars_Glyph_Caches();

	virtual HTreeClass *				Get_HTree(const char * name);

	/*
	** Prototype Loaders, The user can register new loaders here.  Note that
	** a the pointer to your loader will be stored inside the asset manager.
	** For this reason, your loader should be a static or global object.
	*/
	virtual void						Register_Prototype_Loader(PrototypeLoaderClass * loader);

	/*
	**	The Add_Prototype is public so that we can add prototypes for procedurally
	** generated objects to the asset manager.
	*/
	void									Add_Prototype(PrototypeClass * newproto);
	PrototypeClass *					Find_Prototype(const char * name);

	void	Set_WW3D_Load_On_Demand( bool on_off )	{ WW3D_Load_On_Demand = on_off; }

	/*
	** Add fog to objects on load
	*/
	bool	Get_Activate_Fog_On_Load()				{ return Activate_Fog_On_Load; }

protected:

	virtual void						Release_All_Font3DDatas();
	virtual void						Release_Unused_Font3DDatas();

	virtual void						Release_All_FontChars();

	void									Free();

	PrototypeLoaderClass *			Find_Prototype_Loader(int chunk_id);
	bool									Load_Prototype(const models::Piece & piece);

	/*
	** Compile time control over the dynamic arrays:
	*/
	enum
	{
		PROTOLOADERS_VECTOR_SIZE =	32,
		PROTOLOADERS_GROWTH_RATE =	16,

	};

	/*
	** Prototype Loaders
	** These objects are responsible for importing certain W3D chunk types and turning
	** them into prototypes.
	*/
	DynamicVectorClass < PrototypeLoaderClass * >			PrototypeLoaders;

	/*
	** Coldwake: what was loaded, by name. A prototype makes copies of a model or a part of one.
	*/
	models::ByName<PrototypeClass *>	Prototypes;
	models::ByName<HTreeClass>			Skeletons;
	models::ByName<models::Clip *>	Clips;
	std::set<std::string, models::NoCase>	MissingClips; // no file has them

	/*
	** list of Font3DDatas
	*/
	SList<Font3DDataClass>			Font3DDatas;

	/*
	** list of FontChars
	*/
	SimpleDynVecClass<FontCharsClass*>		FontCharsList;

	/*
	** Should .W3D be loaded if not in memory
	*/
	bool									WW3D_Load_On_Demand;

	/*
	** Should we activate fog on objects while loading them
	*/
	bool									Activate_Fog_On_Load;

	// Metal Map Manager
	MetalMapManagerClass * MetalManager;

	/*
	** Texture hash table for quick texture lookups
	*/
	HashTemplateClass<StringClass, TextureClass *> TextureHash;

	/*
	** The 3d asset manager is a singleton, there should be only
	** one and it is accessible through Get_Instance()
	*/
	static WW3DAssetManager *		TheInstance;

	/*
	** the iterator classes are friends
	*/
	friend class RObjIterator;
	friend class HAnimIterator;
	friend class HTreeIterator;
	friend class Font3DDataIterator;
	friend class TextureIterator;

	// Font3DInstance need access to the Font3DData
	friend class Font3DInstanceClass;
};
