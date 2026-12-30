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
 *                 Project Name : WWDebug                                                      *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/wwdebug/wwprofile.cpp                        $*
 *                                                                                             *
 *                      $Author:: Jani_p                                                      $*
 *                                                                                             *
 *                     $Modtime:: 4/01/02 10:30a                                              $*
 *                                                                                             *
 *                    $Revision:: 20                                                          $*
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 *   WWProfile_Get_Ticks -- Retrieves the cpu performance counter                              *
 *   WWProfileHierarchyNodeClass::WWProfileHierarchyNodeClass -- Constructor                     *
 *   WWProfileHierarchyNodeClass::~WWProfileHierarchyNodeClass -- Destructor                     *
 *   WWProfileHierarchyNodeClass::Get_Sub_Node -- Searches for a child node by name (pointer)   *
 *   WWProfileHierarchyNodeClass::Reset -- Reset all profiling data in the tree                 *
 *   WWProfileHierarchyNodeClass::Call -- Start timing                                          *
 *   WWProfileHierarchyNodeClass::Return -- Stop timing, record results                         *
 *   WWProfileManager::Start_Profile -- Begin a named profile                                  *
 *   WWProfileManager::Stop_Profile -- Stop timing and record the results.                     *
 *   WWProfileManager::Reset -- Reset the contents of the profiling system                     *
 *   WWProfileManager::Increment_Frame_Counter -- Increment the frame counter                  *
 *   WWProfileManager::Get_Time_Since_Reset -- returns the elapsed time since last reset       *
 *   WWProfileManager::Get_Iterator -- Creates an iterator for the profile tree                *
 *   WWProfileManager::Release_Iterator -- Return an iterator for the profile tree             *
 *   WWProfileManager::Get_In_Order_Iterator -- Creates an "in-order" iterator for the profile *
 *   WWProfileManager::Release_In_Order_Iterator -- Return an "in-order" iterator              *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "WWLib/always.h"
#include "wwprofile.h"
#include "WWLib/FastAllocator.h"
#include "wwdebug.h"
//#include "systimer.h"
#include "WWLib/systimer.h"
#include "WWLib/RAWFILE.h"
#include "WWLib/ffactory.h"
#include "WWLib/simplevec.h"
#include "WWLib/cpudetect.h"
#include "WWLib/hashtemplate.h"
#include <Utility/intrin_compat.h>

static SimpleDynVecClass<WWProfileHierarchyNodeClass*> ProfileCollectVector;

static HashTemplateClass<StringClass, unsigned> ProfileStringHash;
static unsigned ProfileStringCount;

WWINLINE double WWProfile_Get_Inv_Processor_Ticks_Per_Second()
{
#ifdef WIN32
	return CPUDetectClass::Get_Inv_Processor_Ticks_Per_Second();
#elif defined (_UNIX)
	return 0.001;
#endif
}

// Retrieves the cpu performance counter.
static inline void WWProfile_Get_Ticks(_int64 * ticks)
{
#ifdef _UNIX
       *ticks = TIMEGETTIME();
#else
	*ticks = _rdtsc();
#endif
}

// WARNING: The name is assumed to be a static pointer, only the pointer is stored and compared for
// efficiency reasons.
WWProfileHierarchyNodeClass::WWProfileHierarchyNodeClass( const char * name, WWProfileHierarchyNodeClass * parent ) :
	Name( name ),
	TotalCalls( 0 ),
	TotalTime( 0 ),
	StartTime( 0 ),
	RecursionCounter( 0 ),
	Parent( parent ),
	Child( nullptr ),
	Sibling( nullptr )
{
	Reset();

	if (!ProfileStringHash.Get(name, ProfileStringID)) {
		ProfileStringID=ProfileStringCount++;
		ProfileStringHash.Insert(name,ProfileStringID);
	}
}

WWProfileHierarchyNodeClass::~WWProfileHierarchyNodeClass()
{
	delete Child;
	delete Sibling;
}

// Reset all profiling data in the tree.
void	WWProfileHierarchyNodeClass::Reset()
{
	TotalCalls = 0;
	TotalTime = 0.0f;

	if ( Child ) {
		Child->Reset();
	}
	if ( Sibling ) {
		Sibling->Reset();
	}
}

// Stop timing, record results.
bool	WWProfileHierarchyNodeClass::Return()
{
	if (--RecursionCounter == 0) {
		if ( TotalCalls != 0 ) {
			__int64 time;
			WWProfile_Get_Ticks(&time);
			time-=StartTime;

			TotalTime += float(double(time)*WWProfile_Get_Inv_Processor_Ticks_Per_Second());
		}
	}
	return RecursionCounter == 0;
}

WWProfileHierarchyNodeClass		WWProfileManager::Root( "Root", nullptr );
int									WWProfileManager::FrameCounter = 0;
__int64								WWProfileManager::ResetTime = 0;

// GeneralsX @bugfix BenderAI 24/02/2026 Phase 5 - ThreadID type must match THREAD_ID on all platforms
#ifdef _WIN32
static unsigned int				ThreadID = static_cast<unsigned int>(-1);
#else
#include "thread_compat.h"
static THREAD_ID				ThreadID = {};  // Default-initialized thread ID (platform-specific)
#endif

// Resets everything except for the tree structure.
void	WWProfileManager::Reset()
{
	ThreadID = ::GetCurrentThreadId();

	Root.Reset();
	FrameCounter = 0;
	WWProfile_Get_Ticks(&ResetTime);
}

void	WWProfileIterator::First()
{
	CurrentChild = CurrentParent->Get_Child();
}

void	WWProfileIterator::Next()
{
	CurrentChild = CurrentChild->Get_Sibling();
}

bool	WWProfileIterator::Is_Done()
{
	return CurrentChild == nullptr;
}

/***************************************************************************************************
**
** WWProfileInOrderIterator Implementation
**
***************************************************************************************************/

WWProfileInOrderIterator::WWProfileInOrderIterator()
{
	CurrentNode = &WWProfileManager::Root;
}

void	WWProfileInOrderIterator::First()
{
	CurrentNode = &WWProfileManager::Root;
}

void	WWProfileInOrderIterator::Next()
{
	if ( CurrentNode->Get_Child() ) {
		// If I have a child, go to child
		CurrentNode = CurrentNode->Get_Child();
	} else if ( CurrentNode->Get_Sibling() ) {
		// If I have a sibling, go to sibling
		CurrentNode = CurrentNode->Get_Sibling();
	} else {
		//	if not, go to my parent's sibling, or his.......
		// Find a parent with a sibling....
		bool done = false;
		while ( CurrentNode != nullptr && !done ) {

			// go to my parent
			CurrentNode = CurrentNode->Get_Parent();

			// If I have a sibling, go there
			if ( CurrentNode != nullptr && CurrentNode->Get_Sibling() != nullptr ) {
				CurrentNode = CurrentNode->Get_Sibling();
				done = true;
			}
		}
	}
}

bool	WWProfileInOrderIterator::Is_Done()
{
	return CurrentNode == nullptr;
}

// ----------------------------------------------------------------------------
//
//
//
// ----------------------------------------------------------------------------

WWProfileHierarchyInfoClass::~WWProfileHierarchyInfoClass()
{
	delete Child;
	delete Sibling;
}
