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
 *                     $Archive:: /Commando/Code/wwmath/gridcull.h                            $*
 *                                                                                             *
 *                       Author:: Greg Hjelstrom                                               *
 *                                                                                             *
 *                     $Modtime:: 5/10/01 10:42a                                              $*
 *                                                                                             *
 *                    $Revision:: 14                                                          $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "cullsys.h"
#include "WWLib/mempool.h"
#include "frustum.h"
#include "aabox.h"
#include "lineseg.h"
#include "obbox.h"

/*
** GridCullSystemClass
** This is a culling system designed for dynamic objects (objects which are moving or
** changing bounding box size).  It features O(1) insertion as opposed to
** the AABTree, QuadTree, or Octree insertion times which are O(logn).  It's disadvantages
** compared to the above mentioned systems are that it must uniformly divide space.  The
** AABTree conforms to the geometry placed in it and can therefore cull things more
** efficiently.  In actual use, this system is like an AAB-tree which is uniformly subdivided,
** its just that we can jump straight to the leaves of the tree for insertion...
**
** The bounding volume for each grid cell is considered to be the volume of the cell, expanded
** by the maximum object size.  Inserting an object into the grid is a matter of determining
** which cell its center point is in.  Objects which are larger than the maximum size are
** allowed but they are simply put into a linked list which is iterated with each call to
** the culling system (linearly culled rather than logarithmic...)
*/
class GridCullSystemClass : public CullSystemClass
{

public:

	GridCullSystemClass();
	virtual ~GridCullSystemClass() override;

	virtual void		Re_Partition(const Vector3 & min,const Vector3 & max,float objdim);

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

	void					Reset_Statistics();

protected:

	void					Collect_And_Unlink_All();

	enum
	{
		TERMINATION_CELL_COUNT	= 16384,			// algorithm terminates if we ever have more than this many cells.
		UNGRIDDED_ADDRESS			= 0xFFFFFFFF	// address given to objs that didn't fit in grid
	};

	// Constants which control the division of space:
	Vector3				MinCellSize;			// min dimensions for a cell (don't go below this...)
	float					MaxObjExtent;			// max extent/radius (objects bigger than this are just put in a list)
	int					TerminationCellCount;

	// Constants that define the division of space
	Vector3				Origin;
	Vector3				CellDim;
	Vector3				OOCellDim;
	int					CellCount[3];

	//	3D array of pointers to objects in each cell
	CullableClass **	Cells;

	// list of objs that were outside or too big for the grid.
	CullableClass *	NoGridList;

	// number of objects in the system
	int					ObjCount;

	// statistics
	StatsStruct				Stats;

	// Structure used to define a volume in the grid.  The volume spans from the cell indexed
	// by Min[0],Min[1],Min[2] to the cell indexed by Max[0]-1,Max[1]-1,Max[2]-1.
	struct VolumeStruct
	{
		VolumeStruct();
		bool Is_Empty() const;

		int Min[3];
		int Max[3];
	};

	void					link_object(CullableClass * obj);
	void					link_object(CullableClass * obj,int address);
	void					unlink_object(CullableClass * obj);
	void					link_object_to_list(CullableClass ** head,CullableClass * obj);
	void					unlink_object_from_list(CullableClass ** head,CullableClass * obj);

	bool					map_point_to_cell(const Vector3 & pt,int & set_i,int & set_j,int & set_k);
	bool					map_point_to_address(const Vector3 & pt,int & set_address);
	WWINLINE int			map_indices_to_address(int i,int j,int k);

	int					total_cell_count();

};

/*
** Macros for gathering statistics.  Placed here in the header file so that
** derived classes can use them as well.
*/

#define GRIDCULL_NODE_ACCEPTED
#define GRIDCULL_NODE_TRIVIALLY_ACCEPTED
#define GRIDCULL_NODE_REJECTED

/*
** GridLinkClass
** This structure is used to link cullable objects into a Grid culling system
** This class is should only be used by classes which derive from GridCullSystemClass
** not normal users.
*/
class GridLinkClass : public CullLinkClass, public AutoPoolClass<GridLinkClass,256>
{
public:
	virtual ~GridLinkClass() override;

	int									GridAddress;		// address in the grid.
	CullableClass *					Prev;					// prev object in this cell
	CullableClass *					Next;					// next object in this cell
};

/*
** GridListIterator
** This is just a simple iterator that contains the code for traversing the
** list of objects either in a cell in the grid or in the NoGridList...
** This class should only be used by classes which derive from GridCullSystemClass
** not normal users.
*/
class GridListIterator
{
public:

	void			First(CullableClass * head)	{ Head = head; CurObj = head; }
	void			First()							{ CurObj = Head; }
	void			Next()							{ if (CurObj) { CurObj = ((GridLinkClass *)CurObj->Get_Cull_Link())->Next; } }
	bool			Is_Done()						{ return (CurObj == nullptr); }

	CullableClass *	Get_Obj()				{ if (CurObj) { CurObj->Add_Ref(); } return CurObj; }
	CullableClass *	Peek_Obj()				{ return CurObj; }

private:

	CullableClass *	Head;				// head of the list we're working in
	CullableClass *	CurObj;			// node we're currently at.

};

WWINLINE bool GridCullSystemClass::map_point_to_cell(const Vector3 & pt,int & set_i,int & set_j,int & set_k)
{
	Vector3 dp = pt - Origin;
	set_i = floor(dp.X * OOCellDim.X);
	set_j = floor(dp.Y * OOCellDim.Y);
	set_k = floor(dp.Z * OOCellDim.Z);

	if (	(set_i >= 0) && (set_j >= 0) && (set_k >= 0) &&
			(set_i < CellCount[0]) && (set_j < CellCount[1]) && (set_k < CellCount[2])	)
	{
		return true;
	}
	return false;
}

WWINLINE bool GridCullSystemClass::map_point_to_address(const Vector3 & pt,int &set_address)
{
	int i,j,k;
	bool res = map_point_to_cell(pt,i,j,k);

	if (res) {
		set_address = map_indices_to_address(i,j,k);
		return true;
	} else {
		set_address = UNGRIDDED_ADDRESS;
		return false;
	}
}

WWINLINE int GridCullSystemClass::map_indices_to_address(int i,int j,int k)
{
	return i + j*CellCount[0] + k*CellCount[0]*CellCount[1];
}

WWINLINE int GridCullSystemClass::total_cell_count()
{
	return CellCount[0] * CellCount[1] * CellCount[2];
}

WWINLINE GridCullSystemClass::VolumeStruct::VolumeStruct()
{
}

// Also returns true for an invalid volume.
WWINLINE bool GridCullSystemClass::VolumeStruct::Is_Empty() const
{
	return ((Max[0]-Min[0] <= 0) || (Max[1]-Min[1] <= 0) || (Max[2]-Min[2] <= 0));
}

