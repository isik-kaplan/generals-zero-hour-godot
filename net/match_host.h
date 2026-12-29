// SPDX-License-Identifier: GPL-3.0-or-later
// Runs the relays of any number of matches behind one UDP port, on its own thread. The computer that hosts a match
// has one of these; because it does not wait for the game, a slow host does not slow the others down.
#pragma once
#include "lockstep.h"
#include <functional>
#include <memory>

struct sockaddr_in;

namespace lockstep
{
// The relay's own messages, sent to everybody as orders of kRelayPlayer: a kind and a seat.
// kDesync: the game of this seat went another way than the others' (kEverySeat: nobody knows whose is right).
// kOtherBuild: this seat's program follows other rules and was refused.
enum : uint8_t { kSeatLeft = 1, kDesync = 2, kOtherBuild = 3 };
constexpr uint8_t kEverySeat = 255;

// Files (maps) do not go through the turns: a player asks for the parts that are missing and gets them right away.
constexpr size_t kFilePart = 1024;
Bytes askPacket(uint64_t token, uint16_t file, const std::vector<uint32_t> &parts); // up to 64 parts
bool readPart(const uint8_t *data, size_t size, uint64_t token, uint16_t &file, uint32_t &part, const uint8_t *&content, size_t &length);

// session: goes up when the same player's program starts again.
// build: stands for the rules and the game data; all players of a match need the same one.
Bytes helloPacket(uint64_t token, uint64_t session, uint32_t match, uint8_t seat, uint32_t build = 0);
bool refused(const uint8_t *data, size_t size, uint64_t token); // the relay's answer to a greeting from another build
int64_t microseconds(); // of a clock that only goes forward
uint64_t keyedHash(uint64_t key0, uint64_t key1, uint64_t a, uint64_t b); // SipHash-2-4: without the key nobody can work out another result

class MatchHost
{
public:
	// 0 for a seat without a person. Addresses are in host byte order; this computer itself may take any seat.
	// With a token the seat belongs to whoever knows it, from any address; without one to the first who comes from that address.
	struct Seat { uint32_t address; uint64_t token = 0; };
	MatchHost();
	~MatchHost();
	bool open(uint16_t port); // does nothing when it is open already
	void add(uint32_t match, const std::vector<Seat> &seats, uint32_t build = 0, uint64_t owner = 0); // build 0: that of the first who comes. Matches of different owners may have the same number
	void leave(uint32_t match, int seat); // this player closes the game: do not wait until the silence is noticed
	int people(); // how many are playing right now, over all matches
	// For a server that does more on the same port. All of it runs on, or excludes, the host's own thread.
	void others(std::function<void(const sockaddr_in &from, const uint8_t *data, size_t size)> handler); // packets that belong to no match; before open
	void send(const sockaddr_in &to, const Bytes &data);
	void locked(const std::function<void()> &work);
	bool has(uint32_t match, uint64_t owner = 0);
	// Does this player really use this address? Without it a player could have the turns sent to somebody else. Before open.
	void proven(std::function<bool(uint64_t token, uint32_t address)> asks);
	void arrived(const sockaddr_in &from, const uint8_t *data, size_t size); // for tests: as if it came from the network, and a turn passes
	void close();
	void offer(uint32_t match, uint16_t file, Bytes data, uint64_t owner = 0);

private:
	struct Impl;
	std::unique_ptr<Impl> m;
};
} // namespace lockstep
