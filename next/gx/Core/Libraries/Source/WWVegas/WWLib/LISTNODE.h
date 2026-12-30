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
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/wwlib/listnode.h                             $*
 *                                                                                             *
 *                      $Author:: Ian_l                                                       $*
 *                                                                                             *
 *                     $Modtime:: 9/20/01 9:46p                                               $*
 *                                                                                             *
 *                    $Revision:: 4                                                           $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

/*
** Includes
*/
#include	"assert.h"

/*
**	This is a doubly linked list node. Typical use of this node is to derive
**	objects from this node. The interface class for this node can be used for
**	added convenience.
*/
class GenericList;
class GenericNode {
	public:
		GenericNode() : NextNode(nullptr), PrevNode(nullptr) {}
		virtual ~GenericNode() {Unlink();}
		GenericNode(GenericNode & node) {node.Link(this);}
		GenericNode & operator = (GenericNode & node) {
			if (&node != this) {
				node.Link(this);
			}
			return(*this);
		}

		void Unlink() {
			// note that this means that the special generic node at the head
			// and tail of the list can not be unlinked.  This is done because
			// the user should never unlink them -- it will destroy the list in
			// an evil way.
			if (Is_Valid()) {
				PrevNode->NextNode = NextNode;
				NextNode->PrevNode = PrevNode;
				PrevNode = nullptr;
				NextNode = nullptr;
			}
		}

		void Link(GenericNode * node) {
			assert(node != (GenericNode *)0);
			node->Unlink();
			node->NextNode = NextNode;
			node->PrevNode = this;
			if (NextNode) NextNode->PrevNode = node;
			NextNode = node;
		}

		GenericNode * Next() const {return(NextNode);}
		GenericNode * Prev() const {return(PrevNode);}
		bool Is_Valid() const {return(this != (GenericNode *)nullptr && NextNode != (GenericNode *)nullptr && PrevNode != (GenericNode *)nullptr);}

	protected:
		GenericNode * NextNode;
		GenericNode * PrevNode;
};

/*
**	This is a generic list handler. It manages N generic nodes. Use the interface class
**	to the generic list for added convenience.
*/
class GenericList {
	public:
		GenericList() {
			FirstNode.Link(&LastNode);
		}

		virtual ~GenericList() {
			while (FirstNode.Next()->Is_Valid()) {
				FirstNode.Next()->Unlink();
			}
		}

		GenericNode * First() const {return(FirstNode.Next());}

		GenericNode * Last() const {return(LastNode.Prev());}

		bool Is_Empty() const {return(!FirstNode.Next()->Is_Valid());}
		void Add_Head(GenericNode * node) {FirstNode.Link(node);}
		void Add_Tail(GenericNode * node) {LastNode.Prev()->Link(node);}
//		void Delete() {while (FirstNode.Next()->Is_Valid()) delete FirstNode.Next();}

	protected:
		GenericNode FirstNode;
		GenericNode LastNode;

	private:
		GenericList(GenericList & list);
		GenericList & operator = (GenericList const &);
};

/*
**	This node class serves only as an "interface class" for the normal node
**	object. In order to use this interface class you absolutely must be sure
**	that the node is the root base object of the "class T". If it is true that the
**	address of the node is the same as the address of the "class T", then this
**	interface class will work. You can usually ensure this by deriving the
**	class T object from this node.
*/
template<class T> class List;
template<class T>
class Node : public GenericNode {
	public:
		T Next() const {return((T)GenericNode::Next());}
		bool Is_Valid() const {return(GenericNode::Is_Valid());}
};

/*
**	This is an "interface class" for a list of nodes. The rules for the class T object
**	are the same as the requirements required of the node class.
*/
template<class T>
class List : public GenericList {
	public:
		List() {};

		T First() const {return((T)GenericList::First());}
		T Last() const {return((T)GenericList::Last());}
		void Delete() {while (First()->Is_Valid()) delete First();}

	private:
		List(List<T> const & rvalue);
		List<T> operator = (List<T> const & rvalue);
};

/*

  The DataNode template class allows you to have a node with a peice of data associated with it.
  Commonly used to maintain a list of objects which are not derived from GenericNode.
		- EHC
*/

template<class T>
class DataNode : public GenericNode {
	T Value;
public:
	DataNode() {};
	void Set(T value) { Value = value; };
	T Get() const { return Value; };

	DataNode<T> * Next() const { return (DataNode<T> *)GenericNode::Next(); }
};

/*

	The ContextDataNode template class is an extension of the DataNode class and has an additional
	data value associated with it. Commonly used for tracking the owner of a DataNode.
		- EHC
*/
template<class C, class D>
class ContextDataNode : public DataNode<D> {
	C Context;
public:
};

/*
	The DoubleNode class has double everything a DataNode has!
	Each DataNode's data member points to the DoubleNode object
	that owns it. This type of object can therefore be in two distinct
	lists, and when it is destroyed it is removed from both of them
	automatically.

	usage example:

	typedef a symbol for the usage of the DoubleNode class as such:

		typedef DoubleNode<int, bool> DOUBLENODE;

	declare the head of the list as a DataNode with type DOUBLENODE

		List<DOUBLENODE *> PrimaryList; // member of object1
		List<DOUBLENODE *> SecondaryList; // member of object2

	Iterate through the list starting at PrimaryList or SecondaryList.
	These two lists are intended to be located in different
	objects, such as an Active list and an Association list as used in G
	Planet mode.
*/
template<class PRIMARY, class SECONDARY>
class DoubleNode {
	void Initialize() { Primary.Set(this); Secondary.Set(this); };
	PRIMARY PrimaryValue;
	SECONDARY SecondaryValue;

public:
	typedef DoubleNode<PRIMARY, SECONDARY> Type;

	DataNode<Type *> Primary;
	DataNode<Type *> Secondary;

	DoubleNode() { Initialize(); };
	DoubleNode(PRIMARY primary, SECONDARY secondary) { Initialize(); Set_Primary(primary); Set_Secondary(secondary); };
	void Set_Primary(PRIMARY value) { PrimaryValue = value; };
	void Set_Secondary(SECONDARY value) { SecondaryValue = value; };
};
