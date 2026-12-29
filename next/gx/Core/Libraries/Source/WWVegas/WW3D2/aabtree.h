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
 *                     $Archive:: /Commando/Code/ww3d2/aabtree.h                              $*
 *                                                                                             *
 *                   Org Author:: Greg Hjelstrom                                               *
 *                                                                                             *
 *                       Author:: Kenny Mitchell                                               *
 *                                                                                             *
 *                     $Modtime:: 6/26/02 2:58p                                               $*
 *                                                                                             *
 *                    $Revision:: 4                                                           $*
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * 06/26/02 KM Integrating shader system
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "WWLib/simplevec.h"
#include "WWMath/vector3.h"
#include "WWMath/Vector3i.h"
#include "WWMath/aaplane.h"
#include "WWLib/bittype.h"
#include "WWMath/colmath.h"
#include "WWDebug/wwdebug.h"
#include "WW3D2/aabtreebuilder.h"
#include "WWMath/obbox.h"
#include <WWMath/tri.h>
#include <float.h>


class MeshClass;
class CameraClass;
class RayCollisionTestClass;
class ChunkLoadClass;
class ChunkSaveClass;
class OldMeshGeometryClass;
class OBBoxClass;
class ChunkLoadClass;

struct BoxRayAPTContextStruct;

#define AABTREE_LEAF_FLAG 0x80000000


/*
** AABTreeClass
** This class encapsulates an Axis-Aligned Bounding Box Tree for a mesh.  This tree
** can be used to perform hierarchical culling for collision detection.  Note that
** this class is constructed using the AABTreeBuilderClass; these two classes are
** very tightly coupled.  Pretty much the only code which needs to know about the AABTreeClass
** is in OldMeshGeometryClass.  I moved these out into a separate file just to reduce the
** size of meshmdl.cpp.
*/
class AABTreeClass : public RefCountClass
{
	W3DMPO_CODE(AABTreeClass)
public:

	AABTreeClass();
	AABTreeClass(AABTreeBuilderClass * builder);
	AABTreeClass(const AABTreeClass & that);
	virtual ~AABTreeClass() override;

	void						Load_W3D(ChunkLoadClass & cload);

	// Uniformly scale the AABTree
	void						Scale(float scale);

	bool						Cast_Ray(RayCollisionTestClass & raytest);

	void						Set_Mesh(OldMeshGeometryClass * mesh);

private:

	AABTreeClass &			operator = (const AABTreeClass & that);

	void						Read_Poly_Indices(ChunkLoadClass & cload);
	void						Read_Nodes(ChunkLoadClass & cload);

	void						Build_Tree_Recursive(AABTreeBuilderClass::CullNodeStruct * node,int &curpolyindex);
	void						Reset();

	/*
	** CullNodeStruct - the culling tree is built out of an array of these structures
	** They contain the extents of an axis-aligned box, indices to children nodes,
	** and indices into the polygon array
	** (05/22/2000 gth - changed this structure to support either child nodes -or-
	** a polygon array but not both at the same time.  Also switched to 32bit indices
	** so that the code doesn't become useless as quickly )
	*/
	struct CullNodeStruct
	{
		Vector3				Min;
		Vector3				Max;

		uint32				FrontOrPoly0;
		uint32				BackOrPolyCount;

		// accessors
		inline bool			Is_Leaf();

		inline int			Get_Back_Child();		// returns index of back child (only call for non-LEAFs!!!)
		inline int			Get_Front_Child();		// returns index of front child (only call for non-LEAFs!!!)
		inline int			Get_Poly0();				// returns index of first polygon (only call on LEAFs)
		inline int			Get_Poly_Count();		// returns polygon count (only call on LEAFs)

		// initialization
		inline void			Set_Front_Child(uint32 index);
		inline void			Set_Back_Child(uint32 index);
		inline void			Set_Poly0(uint32 index);
		inline void			Set_Poly_Count(uint32 count);
	};

	/*
	** OBBoxAPTContextStruct - this is a temporary datastructure used in building
	** an APT by culling the mesh to an oriented bounding box.
	*/
	struct OBBoxAPTContextStruct
	{

		OBBoxClass							Box;
		SimpleDynVecClass<uint32> &	APT;
	};

	/**
	** OBBoxRayAPTContextStruct - temporary datastructure used in building an APT
	** by culling the mesh to a oriented box and eliminating backfaces to a ray.
	*/
	struct OBBoxRayAPTContextStruct
	{

		OBBoxClass							Box;
		Vector3								ViewVector;
		SimpleDynVecClass<uint32> &	APT;
	};

	bool						Cast_Ray_Recursive(CullNodeStruct * node,RayCollisionTestClass & raytest);

	bool						Cast_Ray_To_Polys(CullNodeStruct * node,RayCollisionTestClass & raytest);

	int						NodeCount;			// number of nodes in the tree
	CullNodeStruct *		Nodes;				// array of nodes
	int						PolyCount;			// number of polygons in the parent mesh (and the number of indexes in our array)
	uint32 *					PolyIndices;		// linear array of polygon indices, nodes index into this array
	OldMeshGeometryClass *	Mesh;					// pointer to the parent mesh (non-ref-counted; we are a member of this mesh)

	friend class MeshClass;
	friend class OldMeshGeometryClass;
	friend class AuxMeshDataClass;
	friend class AABTreeBuilderClass;

};

inline bool AABTreeClass::Cast_Ray(RayCollisionTestClass & raytest)
{
	WWASSERT(Nodes != nullptr);
	return Cast_Ray_Recursive(&(Nodes[0]),raytest);
}


/***********************************************************************************************

  AABTreeClass::CullNodeStruct implementation

  These nodes can be either leaf nodes or non-leaf nodes.  If they are leaf nodes, they
  will contain an index to their first polygon index and a polygon count.  If they are
  non-leafs they will contain indices to their front and back children.  Since I'm re-using
  the same variables for the child indices and the polygon indices, you have to call
  the Is_Leaf function then only call the appropriate functions.  The flag indicating whether
  this node is a leaf is stored in the MSB of the FrontOrPoly0 variable.  It will always
  be stripped off by these accessor functions

***********************************************************************************************/

inline bool AABTreeClass::CullNodeStruct::Is_Leaf()
{
	return ((FrontOrPoly0 & AABTREE_LEAF_FLAG) != 0);
}

inline int AABTreeClass::CullNodeStruct::Get_Front_Child()
{
	WWASSERT(!Is_Leaf());
	return FrontOrPoly0;		// we shouldn't be calling this on a leaf and the leaf bit should be zero...
}

inline int AABTreeClass::CullNodeStruct::Get_Back_Child()
{
	WWASSERT(!Is_Leaf());
	return BackOrPolyCount;
}

inline int AABTreeClass::CullNodeStruct::Get_Poly0()
{
	WWASSERT(Is_Leaf());
	return (FrontOrPoly0 & ~AABTREE_LEAF_FLAG);
}

inline int AABTreeClass::CullNodeStruct::Get_Poly_Count()
{
	WWASSERT(Is_Leaf());
	return BackOrPolyCount;
}

inline void AABTreeClass::CullNodeStruct::Set_Front_Child(uint32 index)
{
	WWASSERT(index < 0x7FFFFFFF);
	FrontOrPoly0 = index;
}

inline void AABTreeClass::CullNodeStruct::Set_Back_Child(uint32 index)
{
	WWASSERT(index < 0x7FFFFFFF);
	BackOrPolyCount = index;
}

inline void AABTreeClass::CullNodeStruct::Set_Poly0(uint32 index)
{
	WWASSERT(index < 0x7FFFFFFF);
	FrontOrPoly0 = (index | AABTREE_LEAF_FLAG);
}

inline void AABTreeClass::CullNodeStruct::Set_Poly_Count(uint32 count)
{
	WWASSERT(count < 0x7FFFFFFF);
	BackOrPolyCount = count;
}
