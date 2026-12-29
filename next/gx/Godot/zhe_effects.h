// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <vector>
void zheInstallEffects(); // before the engine starts
void zheStepEffects();    // after every step
struct ZheView { float x = 0, y = 0, radius = 1e9f; bool has(float px, float py, float margin) const { const float dx = px - x, dy = py - y, r = radius + margin; return dx * dx + dy * dy <= r * r; } };
extern ZheView g_view; // engine axes

// Starts the engine with these command line options. The working folder becomes the game folder.
bool zheStartEngine(const std::string &gameDir, const std::string &baseDir, const std::string &userDir, const std::vector<std::string> &args, std::string &error);
