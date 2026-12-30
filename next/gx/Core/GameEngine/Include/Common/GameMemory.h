// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: memory. Every new gives zeroes, which much of the game's code counts on. The macros are the names that EA's memory pools left in it.
#pragma once

#include <new>
#include <stdlib.h>
#ifndef __APPLE__
#include <malloc.h>
#endif
#include <Utility/stdio_adapter.h>
#include "Common/Debug.h"
#include "Common/Errors.h"

#define newInstance(CLASS) new CLASS
#define MSGNEW(NAME) new
#define NEW new
#define EMPTY_DTOR(CLASS) inline CLASS::~CLASS() {}

#define MEMORY_POOL_GLUE_ABC(CLASS) protected: virtual ~CLASS(); public:
#define MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CLASS, NAME) MEMORY_POOL_GLUE_ABC(CLASS)

/// What is freed with deleteInstance() only.
class MemoryPoolObject
{
public:
	static void deleteInstanceInternal(MemoryPoolObject *object) { delete object; } ///< a name with one meaning, for RefCountValue

protected:
	virtual ~MemoryPoolObject() {}
};
inline void deleteInstance(MemoryPoolObject *object) { MemoryPoolObject::deleteInstanceInternal(object); }

/// Frees what it holds at the end of the block. Mostly for iterators.
class MemoryPoolObjectHolder
{
public:
	MemoryPoolObjectHolder(MemoryPoolObject *object = nullptr) : m_object(object) {}
	~MemoryPoolObjectHolder() { deleteInstance(m_object); }
	void hold(MemoryPoolObject *object) { m_object = object; }
	void release() { m_object = nullptr; }

private:
	MemoryPoolObject *m_object;
};
