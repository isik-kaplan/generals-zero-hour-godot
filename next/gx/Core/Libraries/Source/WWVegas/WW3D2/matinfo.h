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

/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : WW3D                                                         *
 *                                                                                             *
 *                     $Archive:: /VSS_Sync/ww3d2/matinfo.h                                   $*
 *                                                                                             *
 *                       Author:: Greg Hjelstrom                                               *
 *                                                                                             *
 *                     $Modtime:: 8/29/01 7:29p                                               $*
 *                                                                                             *
 *                    $Revision:: 11                                                          $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "models/mesh_model.h" // what the game uses; EA's class below is called Old...
#include "WWLib/always.h"
#include "WWDebug/wwdebug.h"
#include "WWLib/Vector.h"
#include "WW3D2/vertmaterial.h"
#include "texture.h"
#include "WW3D2/shader.h"
#ifdef _UNIX
#include "osdep.h"
#endif

class OldMeshModelClass;
class OldMeshMatDescClass;

/***********************************************************************************************
** OldMaterialInfoClass
**
** This class gives an interface to the "changeable" material parameters inside a
** W3D render object.  Typically, this will include things like the following:
** - one or more textures,
** - the vertex material used by the mesh (defines lighting properties, etc)
**
** Another purpose of this class is to actually hold onto a ref for each material
** object that a mesh uses.  The "per-triangle" pointer arrays are not ref counted
** so the material info serves as a place to hold a reference to each material object
** that the mesh is using.
**
***********************************************************************************************/
class OldMaterialInfoClass : public RefCountClass
{
	W3DMPO_CODE(OldMaterialInfoClass)
public:

	OldMaterialInfoClass();
	OldMaterialInfoClass(const OldMaterialInfoClass & src);
	virtual ~OldMaterialInfoClass() override;

	void							Reset()									{ Free(); }
	int							Vertex_Material_Count() const	{ return VertexMaterials.Count(); }
	int							Texture_Count() const				{ return Textures.Count(); }

	int							Add_Vertex_Material(VertexMaterialClass * vmat);
	int							Add_Texture(TextureClass * tex);

	int							Get_Vertex_Material_Index(const char * name);

	VertexMaterialClass *	Peek_Vertex_Material(int index);
	VertexMaterialClass *	Peek_Vertex_Material(const char * name);

	TextureClass *				Peek_Texture(int index);
	TextureClass *				Peek_Texture(const char * name);
	void							Replace_Texture(int index, TextureClass *newTexture);

//	void							Set_Texture_Reduction_Factor(float trf);
//	void							Process_Texture_Reduction();

private:

	void Free();

	DynamicVectorClass<VertexMaterialClass *>		VertexMaterials;
	DynamicVectorClass<TextureClass *>			Textures;

};



/***********************************************************************************************
** MaterialRemapperClass
** This class is used when we need to "remap" all of the material pointers in a mesh
** to a new set of cloned materials.  Basically, it assumes that you are going to initialize
** it with two identical material info objects (src and dest) and then you can give it pointers
** to materials in the "src" material info and it will give you back pointers to materials
** in the "dest" material info class.
**
** This class attempts to take advantage of the fact that meshes should normally be sorted
** with respect to their materials so we shouldn't really be doing a linear search for
** each remap...
**
** Please Note: this class does not hold references to the materials and is meant only to
** be used in a temporary fashion.  Create it, do your conversion, then delete it :-)
***********************************************************************************************/
class MaterialRemapperClass
{
public:
	MaterialRemapperClass(OldMaterialInfoClass * src,OldMaterialInfoClass * dest);
	~MaterialRemapperClass();

	TextureClass *					Remap_Texture(TextureClass * src);
	VertexMaterialClass *		Remap_Vertex_Material(VertexMaterialClass * src);
	void								Remap_Mesh(const OldMeshMatDescClass * srcmeshmatdesc, OldMeshMatDescClass * destmeshmatdesc);

private:

	struct VmatRemapStruct
	{
		VertexMaterialClass *	Src;
		VertexMaterialClass *	Dest;
	};

	struct TextureRemapStruct
	{
		TextureClass *				Src;
		TextureClass *				Dest;
	};

	OldMaterialInfoClass *			SrcMatInfo;
	OldMaterialInfoClass *			DestMatInfo;

	int								TextureCount;
	TextureRemapStruct *			TextureRemaps;
	int								VertexMaterialCount;
	VmatRemapStruct *				VertexMaterialRemaps;

	VertexMaterialClass *		LastSrcVmat;
	VertexMaterialClass *		LastDestVmat;
	TextureClass *					LastSrcTex;
	TextureClass *					LastDestTex;
};



inline int OldMaterialInfoClass::Add_Vertex_Material(VertexMaterialClass * vmat)
{
	if (vmat != nullptr) {
		vmat->Add_Ref();
	}
	int index = VertexMaterials.Count();
	VertexMaterials.Add(vmat);
	return index;
}

inline int OldMaterialInfoClass::Get_Vertex_Material_Index(const char * name)
{
	for (int i=0; i<VertexMaterials.Count(); i++) {
		if (stricmp(name,VertexMaterials[i]->Get_Name()) == 0) {
			return i;
		}
	}
	return -1;
}

inline VertexMaterialClass * OldMaterialInfoClass::Peek_Vertex_Material(int index)
{
	WWASSERT(index >= 0);
	WWASSERT(index < VertexMaterials.Count());
	return VertexMaterials[index];
}

inline VertexMaterialClass * OldMaterialInfoClass::Peek_Vertex_Material(const char * name)
{
	int index = Get_Vertex_Material_Index(name);
	if (index == -1) {
		return nullptr;
	} else {
		return Peek_Vertex_Material(index);
	}
}

inline TextureClass *	OldMaterialInfoClass::Peek_Texture(int index)
{
	WWASSERT(index >= 0);
	WWASSERT(index < Textures.Count());
	return Textures[index];
}

inline void	OldMaterialInfoClass::Replace_Texture(int index, TextureClass *newTexture)
{
	REF_PTR_SET(Textures[index],newTexture);
}
