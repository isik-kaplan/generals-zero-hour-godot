// SPDX-License-Identifier: GPL-3.0-or-later
// What one player saw and did with the mouse in a match, in a block inside the replay (zhe_replay.h; before 0.5.2 a file
// beside it). It is written on that player's own computer and never goes to the others during the match.
//
// The file is a gzip stream. Unpacked: "CWVIEW", version (1 byte, 1), then whole numbers of seven bits in each byte, the
// smallest first; signed ones are doubled, negative ones minus one ("zigzag"):
//   steps a second (30 or 60), seat, rules number, map checksum, the match's random seed, width and height of the player's picture, first moment, then records:
//   time since the last record in sixteenths of a step; one byte with bits for what follows; and in this order, as the difference to before:
//   1 eye: x, y, z in sixteenths of a map unit    2 direction: round, in 65536ths of a turn    4 direction: up
//   8 mouse: x, y in pixels of that picture      16 cursor, number in Mouse.ini's order, and which way a scroll arrow points (2 plain bytes)
//  32 buttons (1 left, 2 right, 4 middle, 8 draws a selection box) and what is under the mouse (0 the world, 1 the control bar or a menu, 2 the minimap), 2 plain bytes
//  64 page of the control bar (1 plain byte): 0 nothing selected, others see ControlBarContext, 100 the generals' powers
// Records come about ten times a second and only when something changed, and at every click.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct ZheLook { uint32_t time = 0; float x = 0, y = 0, z = 0, round = 0, up = 0; float mouseX = 0, mouseY = 0; uint8_t cursor = 0, arrow = 0, buttons = 0, target = 0, page = 0; };
struct ZhePlayerView { int rate = 30, seat = 0, width = 0, height = 0; uint32_t rules = 0, map = 0, seed = 0; /* the seed tells one match from another on the same map */ std::vector<ZheLook> looks; };

bool zheViewRead(const std::vector<uint8_t> &file, ZhePlayerView &view); // false: damaged, or not such a file
ZheLook zheViewAt(const ZhePlayerView &view, double time);               // between two records, time in sixteenths of a step
void zheViewWrite(const ZhePlayerView &view, std::vector<uint8_t> &file);

// In the game (zhe_app.cpp). The player's view is followed while a replay's observer looks at that player.
void zheViewDrawn();                                // after a picture: writes it down
void zheViewButton(int button, bool down, int x, int y);
bool zheViewEnd(int &seat, std::vector<uint8_t> &file); // the match is over; false: nothing was written down
void zheViewsForget();
bool zheViewLoad(const std::string &file);          // for the replay that begins, a file beside it as older versions wrote them
bool zheViewAdd(const std::vector<uint8_t> &file, int seat = -1); // false: damaged, of other rules, or not of this seat (-1: any); more than one player's may be there
bool zheViewOf(int seat);                           // there is a view of this player that belongs to the replay which plays
void zheViewFollow(bool on);                        // off: always the free camera
void zheViewStarts();                               // before a picture: moves the camera
void zheViewPointer();                              // draws the player's mouse, clicks and selection box
