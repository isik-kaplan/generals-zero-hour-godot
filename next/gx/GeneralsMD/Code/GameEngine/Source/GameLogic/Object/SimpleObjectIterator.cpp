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

// SimpleObjectIterator
// Implementation of a simple object iterator
// Author: Steven Johnson, September 2001
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/ObjectIter.h"
#include "near/near.h"

#include "Common/ThingTemplate.h"
#include "GameLogic/Object.h"


/// @todo Doxygenize this file

SimpleObjectIterator::ClumpCompareProc SimpleObjectIterator::theClumpCompareProcs[] =
{
	nullptr,						// "fastest" gets no proc
	SimpleObjectIterator::sortNearToFar,
	SimpleObjectIterator::sortFarToNear,
	SimpleObjectIterator::sortCheapToExpensive,
	SimpleObjectIterator::sortExpensiveToCheap
};

//=============================================================================
SimpleObjectIterator::Clump::Clump()
{
	m_nextClump = nullptr;
}

//=============================================================================
SimpleObjectIterator::Clump::~Clump()
{
}

//=============================================================================
typedef std::vector<SimpleObjectIterator::Found> FoundList;
static std::vector<FoundList> s_spare; ///< the memory of earlier lists

//=============================================================================
SimpleObjectIterator::SimpleObjectIterator()
{
	static_assert(ARRAY_SIZE(theClumpCompareProcs) == ITER_ORDER_TYPE_COUNT, "Incorrect array size");

	m_firstClump = nullptr;
	m_curClump = nullptr;
	m_clumpCount = 0;
	m_left = 0;
	if (!s_spare.empty())
	{
		m_found.swap(s_spare.back());
		s_spare.pop_back();
	}
}

//=============================================================================
SimpleObjectIterator::~SimpleObjectIterator()
{
	makeEmpty();
	if (s_spare.size() < 32)
		s_spare.push_back(std::move(m_found));
}

//=============================================================================
void SimpleObjectIterator::insert(Object *obj, Real numeric)
{
	DEBUG_ASSERTCRASH(obj, ("sorry, no nulls allowed here"));
	m_found.push_back({obj, numeric});
	if (nearby::decides())
		return;

	Clump *clump = newInstance(Clump)();

	clump->m_nextClump = m_firstClump;
	m_firstClump = clump;

	clump->m_obj = obj;
	clump->m_numeric = numeric;

	++m_clumpCount;
}

//=============================================================================
Object *SimpleObjectIterator::nextWithNumeric(Real *num)
{
	Object *obj = nullptr;
	if (num)
		*num = 0.0f;
	if (nearby::decides())
	{
		if (m_left == 0)
			return nullptr;
		const Found &f = m_found[--m_left];
		if (num)
			*num = f.numeric;
		return f.obj;
	}

	if (m_curClump)
	{
		obj = m_curClump->m_obj;
		if (num)
			*num = m_curClump->m_numeric;
		m_curClump = m_curClump->m_nextClump;
	}

	return obj;
}

//=============================================================================
void SimpleObjectIterator::reset()
{
	m_curClump = m_firstClump;
	m_left = m_found.size();
}

//=============================================================================
void SimpleObjectIterator::makeEmpty()
{
	m_found.clear();
	m_left = 0;
	while (m_firstClump)
	{
		Clump *next = m_firstClump->m_nextClump;
		deleteInstance(m_firstClump);
		m_firstClump = next;
		--m_clumpCount;
	}
	DEBUG_ASSERTCRASH(m_clumpCount == 0, ("hmm"));

	m_firstClump = nullptr;
	m_curClump = nullptr;
	m_clumpCount = 0;
}

//=============================================================================
void SimpleObjectIterator::sort(IterOrderType order)
{
	if (nearby::mode == nearby::OLD || order == ITER_FASTEST)
	{
		oldSort(order);
		return;
	}
	// Equal ones keep their order in the list, which is backwards in m_found.
	const auto before = [order](const Found &a, const Found &b)
	{
		switch (order)
		{
			case ITER_SORTED_NEAR_TO_FAR: return a.numeric < b.numeric;
			case ITER_SORTED_FAR_TO_NEAR: return a.numeric > b.numeric;
			case ITER_SORTED_CHEAP_TO_EXPENSIVE: return a.obj->getTemplate()->friend_getBuildCost() < b.obj->getTemplate()->friend_getBuildCost();
			default: return a.obj->getTemplate()->friend_getBuildCost() > b.obj->getTemplate()->friend_getBuildCost();
		}
	};
	if (m_found.size() < 24)
	{
		for (size_t i = 1; i < m_found.size(); ++i)
		{
			const Found f = m_found[i];
			size_t to = i;
			for (; to > 0 && before(m_found[to - 1], f); --to) m_found[to] = m_found[to - 1];
			m_found[to] = f;
		}
	}
	else
	{
		std::reverse(m_found.begin(), m_found.end());
		std::stable_sort(m_found.begin(), m_found.end(), before);
		std::reverse(m_found.begin(), m_found.end());
	}
	if (nearby::mode == nearby::COMPARE)
	{
		oldSort(order);
		size_t left = m_found.size();
		for (const Clump *c = m_firstClump; c; c = c->m_nextClump)
			if (left == 0 || m_found[--left].obj != c->m_obj || m_found[left].numeric != c->m_numeric) nearby::differs("sorted list, order %d, %zu of %zu", (Int)order, left, m_found.size());
		++nearby::compared[nearby::LISTS];
	}
	reset();
}

//=============================================================================
void SimpleObjectIterator::oldSort(IterOrderType order)
{
	if (m_clumpCount == 0)
		return;

#ifdef INTENSE_DEBUG
{
	DEBUG_LOG(("\n\n---------- BEFORE sort for %d -----------",order));
	for (Clump *p = m_firstClump; p; p = p->m_nextClump)
	{
		DEBUG_LOG(("    obj %08lx numeric %f",p->m_obj,p->m_numeric));
	}
}
#endif

	ClumpCompareProc cmpProc = theClumpCompareProcs[order];

	if (!cmpProc)
		return;	// my, that was easy

	// do a basic mergesort, which works nicely for linked lists,
	// and is reasonably efficient (N log N).

  for ( Int n = 1 ; ; n *= 2 )
	{
		Clump *to_do = m_firstClump;
		Clump *tail = nullptr;
		m_firstClump = nullptr;

		Int mergeCount = 0;

		while (to_do)
		{
			++mergeCount;

			Int to_do_count = 0;

			// make two lists of length 'n' (to_do is one, sub is the other)
			Clump *sub = to_do;
			for (Int i = 0; i < n; i++)
			{
				++to_do_count;
				sub = sub->m_nextClump;
				if (!sub)
					break;
			}
			Int subCount = sub ? n : 0;

			// merge the two lists.
			DEBUG_ASSERTCRASH(to_do_count + subCount >= 0, ("uhoh"));
			while (to_do_count + subCount > 0) {

				DEBUG_ASSERTCRASH(to_do_count + subCount >= 0, ("uhoh"));

				Clump *tmp;

				// bleah, coalesce into more elegant test case
				if (subCount == 0)
				{
					DEBUG_ASSERTCRASH(to_do_count > 0, ("hmm, expected nonzero to_do_count"));
					tmp = to_do;
					to_do = to_do->m_nextClump;
					--to_do_count;
				}
				else if (to_do_count == 0)
				{
					DEBUG_ASSERTCRASH(subCount > 0, ("hmm, expected nonzero subCount"));
					tmp = sub;
					sub = sub->m_nextClump;
					--subCount;
				}
				else if ((*cmpProc)(to_do, sub) <= 0.0f)
				{
					DEBUG_ASSERTCRASH(to_do_count > 0, ("hmm, expected nonzero to_do_count"));
					tmp = to_do;
					to_do = to_do->m_nextClump;
					--to_do_count;
				}
				else
				{
					DEBUG_ASSERTCRASH(subCount > 0, ("hmm, expected nonzero subCount"));
					tmp = sub;
					sub = sub->m_nextClump;
					--subCount;
				}
				if (!sub) subCount = 0;
				if (!to_do) to_do_count = 0;

				if (tail)
					tail->m_nextClump = tmp;
				else
					m_firstClump = tmp;
				tail = tmp;
			}

			to_do = sub;
		}
		if (tail)
			tail->m_nextClump = nullptr;

		if (mergeCount <= 1)	// when we have done just one (or none) swap, we're done
			break;
	}

#ifdef INTENSE_DEBUG
{
	DEBUG_LOG(("\n\n---------- sort for %d -----------",order));
	for (Clump *p = m_firstClump; p; p = p->m_nextClump)
	{
		DEBUG_LOG(("    obj %08lx numeric %f",p->m_obj,p->m_numeric));
	}
}
#endif

	// always reset after sorting, to prevent weirdness
	reset();
}

//-----------------------------------------------------------------------------
Real SimpleObjectIterator::sortNearToFar(Clump *a, Clump *b)
{
	return a->m_numeric - b->m_numeric;
}

//-----------------------------------------------------------------------------
Real SimpleObjectIterator::sortFarToNear(Clump *a, Clump *b)
{
	return b->m_numeric - a->m_numeric;
}

//-----------------------------------------------------------------------------
Real SimpleObjectIterator::sortCheapToExpensive(Clump *a, Clump *b)
{
	return a->m_obj->getTemplate()->friend_getBuildCost() -
				 b->m_obj->getTemplate()->friend_getBuildCost();
}

//-----------------------------------------------------------------------------
Real SimpleObjectIterator::sortExpensiveToCheap(Clump *a, Clump *b)
{
	return b->m_obj->getTemplate()->friend_getBuildCost() -
				 a->m_obj->getTemplate()->friend_getBuildCost();
}

