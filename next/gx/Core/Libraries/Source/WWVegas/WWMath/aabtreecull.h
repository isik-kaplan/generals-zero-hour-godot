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
 *                 Project Name : WWMath                                                       *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/wwmath/aabtreecull.h                         $*
 *                                                                                             *
 *                       Author:: Greg Hjelstrom                                               *
 *                                                                                             *
 *                     $Modtime:: 7/24/01 10:00a                                              $*
 *                                                                                             *
 *                    $Revision:: 15                                                          $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "cullsys.h"
#include "aaplane.h"
#include "wwmath.h"
#include "WWLib/mempool.h"
#include "WWLib/simplevec.h"
#include <math.h>
#include <float.h>

class AABTreeNodeClass;
class SphereClass;

/**
** AABTreeCullSystemClass
** Derived culling system that uses an Axis-Aligned Bounding Box Tree
*/
class AABTreeCullSystemClass : public CullSystemClass
{
public:

	AABTreeCullSystemClass();
	virtual ~AABTreeCullSystemClass() override;

	/*
	** Statistics about the AAB-Tree
	*/
	int					Partition_Node_Count() const;

	/*
	** Statistics
	*/
	struct StatsStruct
	{
		int				NodeCount;
		int				NodesAccepted;
		int				NodesTriviallyAccepted;
		int				NodesRejected;
	};

protected:

	void					Remove_Object_Internal(CullableClass * obj);

	void					Re_Index_Nodes();
	void					Re_Index_Nodes_Recursive(AABTreeNodeClass * node,int & counter);

	int					Partition_Node_Count_Recursive(AABTreeNodeClass * node) const;

	AABTreeNodeClass *	RootNode;			// root of the AAB-Tree
	int						ObjectCount;		// number of objects in the system

	int						NodeCount;			// number of nodes
	AABTreeNodeClass **	IndexedNodes;		// index access to the nodes

	StatsStruct				Stats;

	friend class AABTreeIterator;
};

/**
** AABTreeIterator
** This iterator allows the user to walk a tree.  It can return the index of the current
** node and the bounds of the current node.
*/
class AABTreeIterator
{
public:

	void					Reset();

private:

	AABTreeCullSystemClass * Tree;
	int					CurNodeIndex;

};

/**
** AABTreeNodeClass - the aab-tree is built out of these objects
** CullableClass's can be linked into any of these nodes. Whenever the
** tree is re-built, all objects will end up in the leaf nodes.  Between
** re-builds, as objects are added, they will be placed as deep into the
** tree as possible.
*/
class AABTreeNodeClass : public AutoPoolClass<AABTreeNodeClass,256>
{

public:

	AABTreeNodeClass();
	~AABTreeNodeClass();

	void						Remove_Object(CullableClass * obj);

	uint32					Index;				// Index of this node
	AABoxClass				Box;					// Bounding box of the node
	AABTreeNodeClass *	Parent;				// parent of this node
	AABTreeNodeClass *	Front;				// front node
	AABTreeNodeClass *	Back;					// back node
	CullableClass *		Object;				// objects in this node
	uint32					UserData;			// 32bit field for the user, initialized to 0

	/*
	** Construction support:
	*/
	struct SplitChoiceStruct
	{

		float					Cost;
		int					FrontCount;
		int					BackCount;
		MinMaxAABoxClass	FrontBox;
		MinMaxAABoxClass	BackBox;
		AAPlaneClass		Plane;
	};

};

/*
** AABTreeLinkClass
** This structure is used to link objects into an AAB-Tree culling system.
*/
class AABTreeLinkClass : public CullLinkClass, public AutoPoolClass<AABTreeLinkClass,256>
{
public:

	AABTreeNodeClass *				Node;					// partition node containing this object
	CullableClass *					NextObject;			// next object in the node
};
