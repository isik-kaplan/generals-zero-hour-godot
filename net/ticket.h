// SPDX-License-Identifier: GPL-3.0-or-later
// A ticket is the website's signed word for who somebody is. It is checked with the website's public key alone. Layout, big-endian:
// version 2 (1 byte), expiry in Unix seconds (8), player id (16), length of the name (1), name (3 to 20 of A-Z a-z 0-9 _ -), Ed25519
// signature (64) over "coldwake match ticket\0", everything before it, and the connection it was made for (8, not in the ticket):
// so nobody else can use it.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace lockstep
{
constexpr size_t kMinTicket = 1 + 8 + 16 + 1 + 3 + 64, kMaxTicket = kMinTicket + 17;
struct Person { uint8_t id[16] = {}; std::string name; }; // without a name: a guest
bool readTicket(const uint8_t *data, size_t size, uint64_t connection, const uint8_t key[32], int64_t now, Person &out); // now: Unix seconds
bool readKey(const char *hex, uint8_t key[32]); // 64 hex digits
} // namespace lockstep
