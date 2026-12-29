// SPDX-License-Identifier: GPL-3.0-or-later
// Lets people who know the same room name find each other and play through one server, without open ports at home.
// The server passes lobby messages on inside a room, runs the relays of the matches, and keeps the maps that a host offers.
// Everybody in a room has a made-up address (100.64.0.0/10), chosen by their own computer.
#pragma once
#include "match_host.h"
#include <memory>
#include <string>
#include <vector>

namespace lockstep
{
constexpr uint32_t kEverybody = 0xFFFFFFFF;
constexpr size_t kMaxLobby = 1150;

class RoomServer
{
public:
	RoomServer();
	~RoomServer();
	bool open(uint16_t port);
	void arrived(const sockaddr_in &from, const uint8_t *data, size_t size); // for tests: as if it came from the network
	void fixedKey(uint64_t a, uint64_t b); // for tests
	std::string status(); // one line

private:
	struct Impl;
	std::unique_ptr<Impl> m;
};

// Works on its own thread. All calls return at once.
class RoomClient
{
public:
	RoomClient(const std::string &host, const std::string &port, const std::string &room);
	~RoomClient();
	bool found() const;          // the server's name could be looked up
	bool here();                 // the server has answered in the last 10 seconds
	uint32_t address() const;    // this computer's made-up address
	uint32_t server() const;     // in host byte order
	uint16_t port() const;
	void send(uint32_t to, const uint8_t *data, size_t size);
	int receive(uint32_t &from, uint8_t *data, size_t size); // 0: nothing there
	void startMatch(uint32_t match, const std::vector<uint32_t> &people); // made-up addresses by seat, 0 without a person
	uint64_t token(uint32_t match, uint32_t host) const; // for this computer's seat in the match that this made-up address has started
	void offer(uint32_t match, uint16_t file, Bytes data);

private:
	struct Impl;
	std::unique_ptr<Impl> m;
};
} // namespace lockstep
