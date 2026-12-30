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
 *                     $Archive:: /Commando/Code/wwdebug/wwprofile.h                          $*
 *                                                                                             *
 *                      $Author:: Jani_p                                                      $*
 *                                                                                             *
 *                     $Modtime:: 3/25/02 2:05p                                               $*
 *                                                                                             *
 *                    $Revision:: 14                                                          $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

//#define ENABLE_TIME_AND_MEMORY_LOG
#include "WWLib/wwstring.h"

#ifdef _UNIX
typedef signed long long __int64;
typedef signed long long _int64;
#endif

// enable profiling by default in debug mode.

class FileClass;

/*
** A node in the WWProfile Hierarchy Tree
*/
class	WWProfileHierarchyNodeClass {

public:
	WWProfileHierarchyNodeClass( const char * name, WWProfileHierarchyNodeClass * parent );
	~WWProfileHierarchyNodeClass();

	WWProfileHierarchyNodeClass * Get_Parent()			{ return Parent; }
	WWProfileHierarchyNodeClass * Get_Sibling()		{ return Sibling; }
	WWProfileHierarchyNodeClass * Get_Child()			{ return Child; }

	void								Reset();
	bool								Return();

	const char *					Get_Name()				{ return Name; }

protected:

	const char *					Name;
	int								TotalCalls;
	float								TotalTime;
	__int64							StartTime;
	int								RecursionCounter;
	unsigned						ProfileStringID;

	WWProfileHierarchyNodeClass *	Parent;
	WWProfileHierarchyNodeClass *	Child;
	WWProfileHierarchyNodeClass *	Sibling;
};

class	WWProfileHierarchyInfoClass {
public:
	~WWProfileHierarchyInfoClass();

	const char *						Get_Name()				{ return Name; }

protected:

	StringClass							Name;
	int								TotalCalls;
	float								TotalTime;

	WWProfileHierarchyInfoClass *	Parent;
	WWProfileHierarchyInfoClass *	Child;
	WWProfileHierarchyInfoClass *	Sibling;
};

/*
** An iterator to navigate through the tree
*/
class WWProfileIterator
{
public:
	// Access all the children of the current parent
	void				First();
	void				Next();
	bool				Is_Done();

protected:
	WWProfileHierarchyNodeClass *	CurrentParent;
	WWProfileHierarchyNodeClass *	CurrentChild;

	friend	class		WWProfileManager;
};

/*
** An iterator to walk through the tree in depth first order
*/
class WWProfileInOrderIterator
{
public:
	void				First();
	void				Next();
	bool				Is_Done();

protected:
	WWProfileHierarchyNodeClass *	CurrentNode;

	WWProfileInOrderIterator();
	friend	class		WWProfileManager;
};

/*
** The Manager for the WWProfile system
*/
class	WWProfileManager {
public:

	static	void								Reset();

private:
	static	WWProfileHierarchyNodeClass		Root;
	static	int									FrameCounter;
	static	__int64								ResetTime;

	friend	class		WWProfileInOrderIterator;
};

/*
** WWProfileSampleClass is a simple way to profile a function's scope
** Use the WWPROFILE macro at the start of scope to time
*/
class	WWProfileSampleClass {
	bool IsRoot;
	bool Enabled;
public:

};

#define	WWPROFILE( name )
#define	WWROOTPROFILE( name )

/*
** WWTimeIt is like WWProfile, but it doesn't save anything, it just times one routine, regardless of thread
*/
class	WWTimeItClass {
public:
private:
	const char * Name;
	__int64	Time;
};

#define	WWTIMEIT( name )

/*
** WWMeasureItClass is like WWTimeItClass, but it pokes the result into the given float,
** and can be used in the release build.
*/
class	WWMeasureItClass {
public:

private:
	__int64	Time;
	float *  PResult;
};

// ----------------------------------------------------------------------------
//
// Use the first macro to log time and memory usage within the stack segment.
// Use the second macro to log intermediate values. The intermediate values are
// calculated from the previous intermediate log, so you can log how much each
// item takes by placing the macro after each of the
//
// ----------------------------------------------------------------------------

#ifdef ENABLE_TIME_AND_MEMORY_LOG
#define WWLOG_PREPARE_TIME_AND_MEMORY(t) WWMemoryAndTimeLog memory_and_time_log(t)
#define WWLOG_INTERMEDIATE(t) memory_and_time_log.Log_Intermediate(t)
#else
#define WWLOG_PREPARE_TIME_AND_MEMORY(t)
#define WWLOG_INTERMEDIATE(t)
#endif

struct WWMemoryAndTimeLog
{
	unsigned TimeStart;
	unsigned IntermediateTimeStart;
	int AllocCountStart;
	int IntermediateAllocCountStart;
	int AllocSizeStart;
	int IntermediateAllocSizeStart;
	StringClass Name;

};
