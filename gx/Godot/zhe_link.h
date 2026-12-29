// SPDX-License-Identifier: GPL-3.0-or-later
// Where the orders of each turn come from: this machine only, or a relay. Knows nothing about the engine.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct ZheOrder { uint8_t slot; std::vector<uint8_t> data; };

class ZheLink
{
public:
	virtual ~ZheLink() {}
	virtual bool submit(const std::vector<uint8_t> &order) = 0;
	virtual void poll() = 0;                                  // call often: says that the game is alive
	virtual int turnsToRun() = 0;                             // call often, then nextTurn that many times: 0 until the next one is due
	virtual bool nextTurn(std::vector<ZheOrder> &out) = 0;
	virtual void reportChecksum(uint32_t turn, uint32_t crc) = 0;
	virtual void send() = 0;                                  // confirms at once what has run; otherwise it happens by itself
	virtual uint32_t waited() const = 0;                      // how often the next turn was due but not there
	virtual size_t pending() const { return 0; }              // own orders that the relay has not confirmed
	virtual size_t buffered() const { return 0; }             // turns that have arrived and not run
	virtual int lateMs() const { return 0; }                  // how long after its best moment the last turn began
	virtual std::string state() const { return ""; }          // for the log
	virtual uint64_t token() const { return 0; }              // with it a program that starts again gets its seat back
	// Files that the host of the match offers, outside of the turns.
	virtual void fetch(uint16_t file, uint32_t size) {}
	virtual int fetched(uint16_t file, std::vector<uint8_t> &data) { return 0; } // percent; at 100 the data is handed over, once
	enum Answer { NONE, REFUSED, ACCEPTED };
	virtual Answer answer() const { return ACCEPTED; }        // REFUSED: the match is played with another build
	virtual int silentMs() const { return 0; }                // time since the relay was last heard
};

std::unique_ptr<ZheLink> zheLocalLink(uint8_t slot);
// Takes a seat in a match of a MatchHost. The address is in host byte order. Token 0: a new random one.
std::unique_ptr<ZheLink> zheLobbyLink(uint32_t address, uint16_t port, uint32_t match, uint8_t seat, int simulatedLossPercent, uint64_t token = 0, uint32_t build = 0);
std::unique_ptr<ZheLink> zheRelayLink(const std::string &host, const std::string &port, uint64_t token, int simulatedLossPercent, std::string &error);
