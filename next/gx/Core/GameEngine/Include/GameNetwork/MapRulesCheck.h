// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <string>

// Whether a map.ini or solo.ini may come from another player: only the blocks, modules and fields of MapRulesList.inc, with numbers of a usual size
// and limits for length, count and nesting. Needs nothing of the engine. If not, why says what stands in the way.
bool MapRulesFit(const char *text, size_t size, std::string &why);
