// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
// For tests, alone only. ZHE_CHECK="command command ..." plays through menus, missions and saved games, see zhe_checks.cpp.
void zheChecks(uint32_t step, bool newStep);
void zheLooks(uint32_t step, bool newStep); // for pictures, ZHE_LOOK="command ...", see zhe_looks.cpp
bool zhePlaying(); // a match or mission is running and the player may act
void zheDeepStep(); // after a step of the simulation, see test-deep.inl
void zheDeepBattles(); // the same after every step of match_test -battle
struct ZheAppFrame;
void zheTraceStart(); // ZHE_TRACE=file, see test-trace.inl
void zheTrace(const ZheAppFrame &f);
