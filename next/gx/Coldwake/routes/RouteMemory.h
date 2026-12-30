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

// Coldwake: the memory of one route search. Flat arrays that all searches share; a search leaves nothing to clean up,
// because its number tells its entries from older ones.
#pragma once

#include <algorithm>
#include <bit>
#include <cstdint>
#include <vector>

typedef uint32_t RouteId;            // ground cell: ((x + 1) << shift) + y + 1; cells of bridges and walls follow after the ground
constexpr RouteId NO_ROUTE_ID = 0;   // a corner of the border

struct RouteCell
{
	enum : uint8_t
	{
		LISTED = 0x01,           // open or closed
		OPEN = 0x02,
		BLOCKED_BY_ALLY = 0x04,
		LINE_OPEN = 0x08,        // the direct line to the goal may pass
		LINE_SHUT = 0x10,
		EXPANDED = 0x20          // its neighbours have been tried
	};
	enum : uint8_t { UNITS_KNOWN = 0x01, MAY_PASS = 0x02, ALLY_MOVING = 0x04, ALLY_GOAL = 0x08, ENEMY_FIXED = 0x10, ALLY_FIXED = 0x20 };

	uint16_t search;                // the entry counts only for the search with this number
	uint16_t cost;                  // so far; 16 bits that wrap around, like the original's
	uint8_t state;
	uint8_t units;                  // what checkForMovement found here
	uint16_t total;                 // cost so far + estimate
};
static_assert(sizeof(RouteCell) == 8);

struct RouteLink
{
	RouteId parent, next, previous;
	uint32_t turn;                  // direction back to the parent
};

// Cells to be looked at, cheapest total first, equal totals in the order they came. One chain for each possible total.
class RouteQueue
{
public:
	RouteQueue() : m_ends(0x10000) {}

	bool empty() const { return m_size == 0; }

	void clear()
	{
		for (int s = 0; s < 16; ++s)
			for (; m_summary[s]; m_summary[s] &= m_summary[s] - 1)
				m_used[s * 64 + std::countr_zero(m_summary[s])] = 0;
		m_size = 0;
		m_lowest = 1023;
	}

	void push(RouteLink *links, RouteId id, uint16_t total)
	{
		Ends &ends = m_ends[total];
		const unsigned word = total >> 6;
		const uint64_t bit = uint64_t(1) << (total & 63);
		RouteLink &link = links[id];
		link.next = NO_ROUTE_ID;
		if (m_used[word] & bit)
		{
			link.previous = ends.last;
			links[ends.last].next = id;
		}
		else
		{
			m_used[word] |= bit;
			m_summary[word >> 6] |= uint64_t(1) << (word & 63);
			link.previous = NO_ROUTE_ID;
			ends.first = id;
			m_lowest = std::min(m_lowest, word);
		}
		ends.last = id;
		++m_size;
	}

	void remove(RouteLink *links, RouteId id, uint16_t total)
	{
		Ends &ends = m_ends[total];
		const RouteLink &link = links[id];
		if (link.previous) links[link.previous].next = link.next; else ends.first = link.next;
		if (link.next) links[link.next].previous = link.previous; else ends.last = link.previous;
		if (!ends.first)
		{
			const unsigned word = total >> 6;
			m_used[word] &= ~(uint64_t(1) << (total & 63));
			if (!m_used[word])
				m_summary[word >> 6] &= ~(uint64_t(1) << (word & 63));
		}
		--m_size;
	}

	// the cheapest cell; the queue must not be empty
	RouteId first()
	{
		if (!m_used[m_lowest])
		{
			unsigned s = m_lowest >> 6; // nothing is below m_lowest
			while (!m_summary[s]) ++s;
			m_lowest = s * 64 + std::countr_zero(m_summary[s]);
		}
		return m_ends[m_lowest * 64 + std::countr_zero(m_used[m_lowest])].first;
	}

private:
	struct Ends { RouteId first, last; };
	std::vector<Ends> m_ends;
	uint64_t m_used[1024] = {}, m_summary[16] = {};
	unsigned m_lowest = 1023;
	int m_size = 0;
};
