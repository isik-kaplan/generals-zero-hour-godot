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
 *                     $Archive:: /Commando/Code/ww3d2/aabtree.cpp                            $*
 *                                                                                             *
 *                       Author:: Greg Hjelstrom                                               *
 *                                                                                             *
 *                     $Modtime:: 11/24/01 5:34p                                              $*
 *                                                                                             *
 *                    $Revision:: 4                                                           $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */


#include "aabtree.h"
#include "aabtreebuilder.h"
#include "WWDebug/wwdebug.h"
#include "WWMath/tri.h"
#include "meshgeometry.h"
#include "coltest.h"
#include "inttest.h"
#include "WWMath/colmathinlines.h"
#include "w3d_file.h"
#include "WWLib/chunkio.h"



AABTreeClass::AABTreeClass() :
	NodeCount(0),
	Nodes(nullptr),
	PolyCount(0),
	PolyIndices(nullptr),
	Mesh(nullptr)
{
}

AABTreeClass::AABTreeClass(AABTreeBuilderClass * builder)
{
	NodeCount = builder->Node_Count();
	Nodes = W3DNEWARRAY AABTreeClass::CullNodeStruct[NodeCount];

	PolyCount = builder->Poly_Count();
	PolyIndices = W3DNEWARRAY uint32[PolyCount];

	int curpolyindex = 0;
	Build_Tree_Recursive(builder->Root,curpolyindex);
}


AABTreeClass::AABTreeClass(const AABTreeClass & that) :
	NodeCount(0),
	Nodes(nullptr),
	PolyCount(0),
	PolyIndices(nullptr),
	Mesh(nullptr)
{
	*this = that;
}

AABTreeClass::~AABTreeClass()
{
	Reset();
}

AABTreeClass & AABTreeClass::operator = (const AABTreeClass & that)
{
	Reset();

	NodeCount = that.NodeCount;
	if (NodeCount > 0) {
		Nodes = W3DNEWARRAY CullNodeStruct[NodeCount];
		memcpy(Nodes,that.Nodes,NodeCount * sizeof(CullNodeStruct));
	}

	PolyCount = that.PolyCount;
	if (PolyCount > 0) {
		PolyIndices = W3DNEWARRAY uint32[PolyCount];
		memcpy(PolyIndices,that.PolyIndices,PolyCount * sizeof(uint32));
	}

	Mesh = that.Mesh;

	return *this;
}


void AABTreeClass::Reset()
{
	NodeCount = 0;
	delete[] Nodes;
	Nodes = nullptr;

	PolyCount = 0;
	delete[] PolyIndices;
	PolyIndices = nullptr;

	Mesh = nullptr;
}

void AABTreeClass::Scale(float f)
{
	for (int i=0;i<NodeCount;++i) {
		Nodes[i].Min*=f;
		Nodes[i].Max*=f;
	}
}


void AABTreeClass::Build_Tree_Recursive(AABTreeBuilderClass::CullNodeStruct * node,int & curpolyindex)
{
	/*
	** Copy data from the builder's node into our node
	*/
	CullNodeStruct * newnode = &(Nodes[node->Index]);

	newnode->Min = node->Min;
	newnode->Max = node->Max;

	/*
	** If this is a non-leaf node, set up the child indices, otherwise set up the polygon indices
	*/
	if (node->Front != nullptr) {

		WWASSERT(node->Back != nullptr);		// if we have one child, we better have both!
		newnode->Set_Front_Child(node->Front->Index);
		newnode->Set_Back_Child(node->Back->Index);

	} else {

		newnode->Set_Poly0(curpolyindex);
		newnode->Set_Poly_Count(node->PolyCount);

	}

	/*
	** Copy the polygon indices for this node into our array
	*/
	for (int pcounter = 0; pcounter < node->PolyCount; pcounter++) {
		PolyIndices[curpolyindex++] = node->PolyIndices[pcounter];
	}

	/*
	** Install the children
	*/
	if (node->Front) {
		Build_Tree_Recursive(node->Front,curpolyindex);
	}
	if (node->Back) {
		Build_Tree_Recursive(node->Back,curpolyindex);
	}
}


void AABTreeClass::Set_Mesh(OldMeshGeometryClass * mesh)
{
	Mesh = mesh;
}







bool AABTreeClass::Cast_Ray_Recursive(CullNodeStruct * node,RayCollisionTestClass & raytest)
{
	/*
	** Cull the collision test against the bounding volume of this node
	** If it is culled, stop descending the tree.
	*/
	if (raytest.Cull(node->Min,node->Max)) {
		return false;
	}

	bool res = false;
	if (node->Is_Leaf()) {

		return Cast_Ray_To_Polys(node,raytest);

	} else {

		res = res | Cast_Ray_Recursive(&(Nodes[node->Get_Front_Child()]),raytest);
		res = res | Cast_Ray_Recursive(&(Nodes[node->Get_Back_Child()]),raytest);

	}

	return res;
}





bool AABTreeClass::Cast_Ray_To_Polys(CullNodeStruct * node,RayCollisionTestClass & raytest)
{
	if (node->Get_Poly_Count() > 0) {
		/*
		** Simply loop through the polys in this node, checking each for collision
		*/
		TriClass tri;

		const Vector3 * loc = Mesh->Get_Vertex_Array();
		const TriIndex * polyverts = Mesh->Get_Polygon_Array();
#if (!OPTIMIZE_PLANEEQ_RAM)
		const Vector4 * norms = Mesh->Get_Plane_Array();
#endif

		int polyhit = -1;
		int poly0 = node->Get_Poly0();
		int polycount = node->Get_Poly_Count();

		for (int poly_counter=0; poly_counter<polycount; poly_counter++) {

			int poly_index = PolyIndices[poly0 + poly_counter];

			tri.V[0] = &(loc[ polyverts[poly_index][0] ]);
			tri.V[1] = &(loc[ polyverts[poly_index][1] ]);
			tri.V[2] = &(loc[ polyverts[poly_index][2] ]);
#if (!OPTIMIZE_PLANEEQ_RAM)
			tri.N = (Vector3*)&(norms[poly_index]);
#else
			Vector3 normal;
			tri.N = &normal;
			tri.Compute_Normal();
#endif
			if (CollisionMath::Collide(raytest.Ray,tri,raytest.Result)) {;
				polyhit = poly_index;
			}

			if (raytest.Result->StartBad) {
				return true;
			}
		}
		if (polyhit != -1) {
			raytest.Result->SurfaceType = Mesh->Get_Poly_Surface_Type (polyhit);
			return true;
		}
	}
	return false;
}







void AABTreeClass::Load_W3D(ChunkLoadClass & cload)
{
	Reset();

	W3dMeshAABTreeHeader header;
	cload.Open_Chunk();
	WWASSERT(cload.Cur_Chunk_ID() == W3D_CHUNK_AABTREE_HEADER);
	cload.Read(&header,sizeof(header));
	cload.Close_Chunk();

	NodeCount = header.NodeCount;
	PolyCount = header.PolyCount;
	Nodes = W3DNEWARRAY CullNodeStruct[NodeCount];
	PolyIndices = W3DNEWARRAY uint32[PolyCount];

	while (cload.Open_Chunk()) {
		switch (cload.Cur_Chunk_ID())
		{
		case W3D_CHUNK_AABTREE_POLYINDICES:
			Read_Poly_Indices(cload);
			break;

		case W3D_CHUNK_AABTREE_NODES:
			Read_Nodes(cload);
			break;
		}
		cload.Close_Chunk();
	}
}


void AABTreeClass::Read_Poly_Indices(ChunkLoadClass & cload)
{
	cload.Read(PolyIndices,sizeof(uint32) * PolyCount);
}


void AABTreeClass::Read_Nodes(ChunkLoadClass & cload)
{
	W3dMeshAABTreeNode w3dnode;

	for (int i=0; i<NodeCount; i++) {
		cload.Read(&w3dnode,sizeof(w3dnode));

		Nodes[i].Min.X = w3dnode.Min.X;
		Nodes[i].Min.Y = w3dnode.Min.Y;
		Nodes[i].Min.Z = w3dnode.Min.Z;

		Nodes[i].Max.X = w3dnode.Max.X;
		Nodes[i].Max.Y = w3dnode.Max.Y;
		Nodes[i].Max.Z = w3dnode.Max.Z;

		Nodes[i].FrontOrPoly0 = w3dnode.FrontOrPoly0;
		Nodes[i].BackOrPolyCount = w3dnode.BackOrPolyCount;
	}
}



