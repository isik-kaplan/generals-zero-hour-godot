// SPDX-License-Identifier: GPL-3.0-or-later
// Turns the engine's order messages into bytes and back. Bytes from other players are not trusted:
// anything that is not a known order with exactly the expected arguments is refused, in the same way on every machine.
#pragma once
#include "Common/MessageStream.h"
#include <cstdint>
#include <vector>

struct ZheArg
{
	char kind; // i integer, o object, b yes/no, r number, l location
	int32_t i; float x, y, z;
	static ZheArg integer(int32_t v) { return {'i', v, 0, 0, 0}; }
	static ZheArg object(uint32_t v) { return {'o', (int32_t)v, 0, 0, 0}; }
	static ZheArg boolean(bool v) { return {'b', v ? 1 : 0, 0, 0, 0}; }
	static ZheArg real(float v) { return {'r', 0, v, 0, 0}; }
	static ZheArg location(float x, float y, float z) { return {'l', 0, x, y, z}; }
};

std::vector<uint8_t> zheEncode(GameMessage::Type type, const std::vector<ZheArg> &args);
// An order of the interface. Large selections become several orders; empty when it is not an order for the other players.
std::vector<std::vector<uint8_t>> zheEncodeMessage(const GameMessage &msg);
GameMessage *zheDecode(const std::vector<uint8_t> &bytes, int playerIndex); // null when refused
// The same check for an order of a replay, and what only a replay has: the camera and the checksum.
bool zheReplayOrderFits(const GameMessage &msg, int playerIndex);
