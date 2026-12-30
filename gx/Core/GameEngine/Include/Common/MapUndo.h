// SPDX-License-Identifier: GPL-3.0-or-later
// A map can bring rules of its own (map.ini, solo.ini). What they change in place is put back at the end of the match, the newest
// change first: else a player who has played such a map would go on with other rules than the others, and the next match would differ.
// Whoever reads rules with INI_LOAD_CREATE_OVERRIDES and has no Overridable for them says here, before the change, how to undo it.
#pragma once

#include <algorithm>
#include <functional>
#include <utility>
#include <vector>

class MapUndo
{
public:
	static void add(std::function<void()> undo) { list().push_back(std::move(undo)); }

	/// Remembers one entry of a table: its value, or that there was none. Entries stay where they are, others point to them.
	template <class Table> static void entry(Table &table, const typename Table::key_type &key)
	{
		const auto it = table.find(key);
		if (it == table.end())
			add([&table, key] { table.erase(key); });
		else
			add([&table, key, old = it->second] { table.find(key)->second = old; });
	}

	/// The name of an upgrade or a science that only this map has, see MapOrders.h.
	static void addMade(int name) { made().push_back(name); add([] { made().pop_back(); }); }
	static bool isMade(int name) { return std::find(made().begin(), made().end(), name) != made().end(); }

	/// Called by ThingFactory::reset(): the world and the players are gone by then, the objects' templates are not.
	static void run()
	{
		while (!list().empty())
		{
			const std::function<void()> undo = std::move(list().back());
			list().pop_back();
			undo();
		}
	}

private:
	static std::vector<int> &made()
	{
		static std::vector<int> s_made;
		return s_made;
	}

	static std::vector<std::function<void()>> &list()
	{
		static std::vector<std::function<void()>> s_list;
		return s_list;
	}
};
