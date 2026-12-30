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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

//----------------------------------------------------------------------------=
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright(C) 2001 - All Rights Reserved
//
//----------------------------------------------------------------------------
//
// Project:    WSYS Library
//
// Module:
//
// File name:  wsys/List.h
//
// Created:    10/31/01
//
//----------------------------------------------------------------------------

#pragma once

//----------------------------------------------------------------------------
//           Includes
//----------------------------------------------------------------------------

//----------------------------------------------------------------------------
//           Forward References
//----------------------------------------------------------------------------

//----------------------------------------------------------------------------
//           Type Defines
//----------------------------------------------------------------------------

//================================
// LLNode
//================================
/**
  * Link list node abstraction for WSYS.
*/
//================================

class	LListNode
{
	friend class LList;

	protected:

		LListNode			*m_next;				///< Next node in list
		LListNode			*m_prev;				///< Previous node in list
		Int						m_pri;					///< Node's priority, used for sorting
		void					*m_item;				///< Item we are referencing if any
		Bool					m_autoDelete;		///< destroy() should call delete

	public:

									LListNode();											///< Constructor
		void					remove();										///< Removes node from list
		void					insert( LListNode *new_node );		///< Inserts new_node infront of itself
		void					append( LListNode *new_node );		///< Appends new node after itself
		LListNode*		next();											///< Returns next node in list
		LListNode*		prev();											///< Returns previous node in list
		Bool					inList();										///< Returns whether or not node in list
		Bool					isHead();										///< Returns whether or not this node is the head/tail node
		Int						priority();									///< Returns node's priority
		void*					item();											///< Returns the item this links to, if any
		void					setItem( void *item );						///< Make node point to an item
		void					destroy();									///< Delete node
}	;

//================================
// LList
//================================
/**
	* Linked list abstraction.
*/
//================================

class	LList
{
	public:

		/// Enumeration of list sorting methods
		enum SortMode
			{
				ASCENDING,  ///< Lower priority numbers to front of list
				DESCENDING  ///< Higher priority numbers to front of list
			};

	protected:

		LListNode			m_head;								///< List head node
		SortMode			m_sortMode;						///< What sorting method to use for this list's Add() operation
		Bool					m_addToEndOfGroup;		///< Add nodes to end of group of nodes with same priority

	public:

									LList();
		void					add( LListNode *new_node );							///< Adds new node to list sorted by priority

		LListNode*		firstNode();											///< Returns first node in list
		Bool					isEmpty();												///< Returns whether or not the the list is empty
		void					clear();													///< Deletes all items in the list. Use with care!!
		void					destroy();												///< Free up the list items

}	;

//----------------------------------------------------------------------------
//           Inlining
//----------------------------------------------------------------------------

inline		Bool					LListNode::inList() { return m_prev != this; };
inline		Bool					LListNode::isHead() { return ( m_item == (void*)&this->m_item ); };
inline		Int						LListNode::priority() { return m_pri; };
inline		void*					LListNode::item() { return m_item; };
inline		void					LListNode::setItem( void *item ) { m_item = item; };

inline		LListNode*		LList::firstNode() { return m_head.next();} ;
inline		Bool					LList::isEmpty() { return !m_head.inList(); };
inline		void					LList::destroy() { clear();};
