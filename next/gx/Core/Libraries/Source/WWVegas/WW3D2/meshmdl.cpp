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
 *                     $Archive:: /Commando/Code/ww3d2/meshmdl.cpp                            $*
 *                                                                                             *
 *                    Org Author:: Greg Hjelstrom                                               *
 *                                                                                             *
 *                      $Author:: Kenny Mitchell                                               *
 *                                                                                             *
 *                     $Modtime:: 06/26/02 4:04p                                             $*
 *                                                                                             *
 *                    $Revision:: 48                                                          $*
 *                                                                                             *
 * 06/26/02 KM Matrix name change to avoid MAX conflicts                                       *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "meshmdl.h"
#include "matinfo.h"
#include "aabtree.h"
#include "htree.h"
#include "WWMath/vp.h"
#include "camera.h"
#include "WWLib/hashtemplate.h"
#include <Utility/bit_adapter.h>


/*
** Temporary Buffers
** These buffers are used by the skin code for temporary storage of the deformed vertices and
** vertex normals.
*/
static DynamicVectorClass<Vector3>	_TempVertexBuffer;
static DynamicVectorClass<Vector3>	_TempNormalBuffer;
static DynamicVectorClass<unsigned long> _TempClipFlagBuffer;


/*
**
** OldMeshModelClass Implementation
**
*/


OldMeshModelClass::OldMeshModelClass() :
	DefMatDesc(nullptr),
	AlternateMatDesc(nullptr),
	CurMatDesc(nullptr),
	MatInfo(nullptr)
{
	Set_Flag(DIRTY_BOUNDS,true);

	DefMatDesc = W3DNEW OldMeshMatDescClass;
	CurMatDesc = DefMatDesc;

	MatInfo = NEW_REF( OldMaterialInfoClass, () );
}

OldMeshModelClass::OldMeshModelClass(const OldMeshModelClass & that) :
	OldMeshGeometryClass(that),
	DefMatDesc(nullptr),
	AlternateMatDesc(nullptr),
	CurMatDesc(nullptr),
	MatInfo(nullptr),
	HasBeenInUse(false)
{
	DefMatDesc = W3DNEW OldMeshMatDescClass(*(that.DefMatDesc));
	if (that.AlternateMatDesc != nullptr) {
		AlternateMatDesc = W3DNEW OldMeshMatDescClass(*(that.AlternateMatDesc));
	}
	CurMatDesc = DefMatDesc;

	clone_materials(that);
}

OldMeshModelClass::~OldMeshModelClass()
{

	Reset(0,0,0);
	REF_PTR_RELEASE(MatInfo);

	delete DefMatDesc;
	delete AlternateMatDesc;

}

OldMeshModelClass & OldMeshModelClass::operator = (const OldMeshModelClass & that)
{
	if (this != &that) {

		OldMeshGeometryClass::operator = (that);

		*DefMatDesc = *(that.DefMatDesc);
		CurMatDesc = DefMatDesc;

		delete AlternateMatDesc;
		AlternateMatDesc = nullptr;

		if (that.AlternateMatDesc != nullptr) {
			AlternateMatDesc = W3DNEW OldMeshMatDescClass(*(that.AlternateMatDesc));
		}

		clone_materials(that);

	}
	return * this;
}

void OldMeshModelClass::Reset(int polycount,int vertcount,int passcount)
{
	Reset_Geometry(polycount,vertcount);

	// Release everything we have and reset to initial state


	MatInfo->Reset();
	DefMatDesc->Reset(polycount,vertcount,passcount);

	delete AlternateMatDesc;
	AlternateMatDesc = nullptr;

	CurMatDesc = DefMatDesc;
}

void OldMeshModelClass::Replace_Texture(TextureClass* texture,TextureClass* new_texture)
{
	WWASSERT(texture);
	WWASSERT(new_texture);
	for (int stage=0;stage<OldMeshMatDescClass::MAX_TEX_STAGES;++stage) {
		for (int pass=0;pass<Get_Pass_Count();++pass) {
			if (Has_Texture_Array(pass,stage)) {
				for (int i=0;i<Get_Polygon_Count();++i) {
					if (Peek_Texture(i,pass,stage)==texture) {
						Set_Texture(i,new_texture,pass,stage);
					}
				}
			}
			else {
				if (Peek_Single_Texture(pass,stage)==texture) {
					Set_Single_Texture(new_texture,pass,stage);
				}
			}
		}
	}
}

void OldMeshModelClass::Make_Geometry_Unique()
{
	WWASSERT(Vertex);

	ShareBufferClass<Vector3> * unique_verts = NEW_REF(ShareBufferClass<Vector3>,(*Vertex));
	REF_PTR_SET(Vertex,unique_verts);
	REF_PTR_RELEASE(unique_verts);

	ShareBufferClass<Vector3> * norms = NEW_REF(ShareBufferClass<Vector3>,(*VertexNorm));
	REF_PTR_SET(VertexNorm,norms);
	REF_PTR_RELEASE(norms);

#if (!OPTIMIZE_PLANEEQ_RAM)
	ShareBufferClass<Vector4> * peq = NEW_REF(ShareBufferClass<Vector4>,(*PlaneEq, "OldMeshModelClass::PlaneEq"));
	REF_PTR_SET(PlaneEq,peq);
	REF_PTR_RELEASE(peq);
#endif
}

struct TriangleSide
{
	Vector3 loc1;
	Vector3 loc2;
	TriangleSide() {}

	bool operator== (const TriangleSide& s)
	{
		unsigned i=std::bit_cast<unsigned>(loc1[0])^std::bit_cast<unsigned>(s.loc1[0]);
		i|=std::bit_cast<unsigned>(loc1[1])^std::bit_cast<unsigned>(s.loc1[1]);
		i|=std::bit_cast<unsigned>(loc1[2])^std::bit_cast<unsigned>(s.loc1[2]);
		i|=std::bit_cast<unsigned>(loc2[0])^std::bit_cast<unsigned>(s.loc2[0]);
		i|=std::bit_cast<unsigned>(loc2[1])^std::bit_cast<unsigned>(s.loc2[1]);
		i|=std::bit_cast<unsigned>(loc2[2])^std::bit_cast<unsigned>(s.loc2[2]);
		return !i;
	}
};

// Get_Hash_Value specialization for Vector3.

template <> inline unsigned int HashTemplateKeyClass<Vector3>::Get_Hash_Value(const Vector3& location)
{
	const unsigned char* buffer=(const unsigned char*)&location;
	unsigned int hval=0;
	for (unsigned int a=0;a<sizeof(Vector3);++a) {
		hval+=37*hval+buffer[a];
	}
	return hval;
}

// Get_Hash_Value specialization for TriangleSide.

template <> inline unsigned int HashTemplateKeyClass<TriangleSide>::Get_Hash_Value(const TriangleSide& side)
{
	const unsigned char* buffer=(const unsigned char*)&side;
	unsigned int hval=0;
	for (unsigned int a=0;a<sizeof(TriangleSide);++a) {
		hval+=37*hval+buffer[a];
	}
	return hval;
}

struct SideIndexInfo
{
	unsigned short vidx1;
	unsigned short vidx2;
	unsigned polygon_index;
	SideIndexInfo() {}
	SideIndexInfo(int i) { WWASSERT(0); }
};


HashTemplateClass<Vector3, unsigned> LocationHash;
HashTemplateClass<Vector3, unsigned> DuplicateLocationHash;
HashTemplateClass<TriangleSide,SideIndexInfo> SideHash;

// ----------------------------------------------------------------------------
//
// Allocate a gap-filler object. The constructor allocates memory for the
// maximum possible amount of gap polygons, which is quite much. After all
// the gap polygons have been added to the arrays, Shrink_Arrays() should
// be called to free up all unneeded memory.
//
// ----------------------------------------------------------------------------

// ----------------------------------------------------------------------------
//
// Destruct gap-filler object. Release references to all textures and release
// the arrays.
//
// ----------------------------------------------------------------------------

// ----------------------------------------------------------------------------
//
// Add polygon to gap filler.
//
// ----------------------------------------------------------------------------

// ----------------------------------------------------------------------------
//
// Resize buffers to match the polygon count exactly. After this call no more
// polygons can be added to the buffers.
//
// ----------------------------------------------------------------------------

// ----------------------------------------------------------------------------
//
// Hard edges cause gaps to n-patches meshes. This code searches for hard edges
// and adds gaps filler polygons, using existing vertices.
//
// ----------------------------------------------------------------------------

