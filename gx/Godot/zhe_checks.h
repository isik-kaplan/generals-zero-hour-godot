// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
// For tests, alone only. ZHE_CHECK="command command ..." plays through menus, missions and saved games, see zhe_checks.cpp.
void zheChecks(uint32_t step, bool newStep);
void zheLooks(uint32_t step, bool newStep); // for pictures, ZHE_LOOK="command ...", see zhe_looks.cpp
