// SPDX-License-Identifier: GPL-3.0-or-later
// Computers in one online match must work out exactly the same game. This number says which rules a build follows;
// builds with different numbers refuse to play with each other, with a message.
#pragma once
#include <cstdint>
#include <cstdlib>

// RAISE IT BY ONE with every change that is given to players and that
//  - makes the simulation come out differently in any way (anything under GameLogic, the order of random numbers, step
//    lengths, a bug fix in an attack, computer players), or
//  - changes what is sent over the network (orders in zhe_orders.*, zhe_network.cpp, net/lockstep.*, net/match_host.*, LANMessage).
// Not for graphics, sound or menus. When in doubt, raise it: two equal builds refusing is impossible, two different ones
// playing ends in a mismatch. Changed game data (INI) needs nothing: its checksum is compared too.
constexpr uint32_t kSimulationRules = 12;

// ZHE_RULES: for tests, pretends to be another build.
inline uint32_t simulationRules()
{
	static const char *const other = getenv("ZHE_RULES");
	static const uint32_t rules = other ? (uint32_t)atoi(other) : kSimulationRules;
	return rules;
}
// Rules 12 changed only what is sent over the network, so replays of 11 (version 0.4) still come out the same. Raise this with every change of the simulation.
inline bool replayRulesFit(uint32_t rules) { return rules >= 11 && rules <= simulationRules(); }
// As sent in the lobby, in place of the program's checksum, which differs between Mac and Windows. Older builds send that checksum, or 0.
inline uint32_t simulationRulesStamp() { return 0x5A520000u | (simulationRules() & 0xFFFF); }
// Rules and game data in one number, for the relay.
inline uint32_t simulationFingerprint(uint32_t iniCRC) { return (simulationRulesStamp() ^ iniCRC) * 2654435761u | 1; }
