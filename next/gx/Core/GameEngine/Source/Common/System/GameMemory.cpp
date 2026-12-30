// SPDX-License-Identifier: GPL-3.0-or-later
#include "Common/GameMemory.h"

#ifndef DISABLE_GAMEMEMORY_NEW_OPERATORS
void *operator new(size_t size)
{
	if (void *memory = calloc(1, size ? size : 1)) return memory;
	throw ERROR_OUT_OF_MEMORY;
}
void *operator new[](size_t size) { return operator new(size); }
void operator delete(void *memory) noexcept { free(memory); }
void operator delete[](void *memory) noexcept { free(memory); }
void operator delete(void *memory, size_t) noexcept { free(memory); }
void operator delete[](void *memory, size_t) noexcept { free(memory); }
#endif
