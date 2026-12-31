// SPDX-License-Identifier: GPL-3.0-or-later
// What happened in a match: promotions, bought generals' powers, killed builders, income. Read while the match is worked
// out, live or from a replay; the match itself is never changed.
#pragma once
#include <string>

const char *zheVersion(); // of the program, such as 0.5.3
void zheInstallReplays(); // before the engine starts

// All players as JSON; times are in turns of 1/30 second. minutes: over how many minutes the income is averaged, 0.1 to 60.
//   {"turns":n,"seats":[{"seat":0,"promotions":[{"turn","rank"}],"powers":[{"turn","name"}],
//    "kills":[{"turn","seat","thing","by","x","y"}],   builders of enemies killed by this player; seat: whose, x,y: where on the map
//    "defeated":turn or null,
//    "builders_killed":n,"earned":[money in each 10 seconds],"income":[money a minute, for each 10 seconds]}]}
std::string zheStatistics(double minutes = 1);
std::string zheReportStatistics(); // the shorter form for the match report: [{"seat","promotions","powers","builders_killed","income":[whole minutes]}]

// The replay of the last match, complete once this returns another number than before: when the match is left, or when the
// program is closed (after zheRunApp). Call it on the engine's thread.
unsigned zheLastRecording(std::string &replay);

void zheStopRecording(); // before the program ends: completes the replay of a match that still runs

// Plays a replay as fast as possible without a window. 0: every checksum in it was equal.
int zhePlayReplay(const std::string &gameDir, const std::string &baseDir, const std::string &userDir, const std::string &replay, const std::string &json, double minutes, unsigned steps);
