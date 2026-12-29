// SPDX-License-Identifier: GPL-3.0-or-later
// Relay-ordered lockstep. Commands go to the relay, the relay closes one turn per tick without waiting for anybody,
// and every client runs the same turns in the same order. No sockets and no clock here: the caller moves the packets and
// says what time it is, in microseconds of any clock that only goes forward.
#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <vector>

namespace lockstep
{
using Bytes = std::vector<uint8_t>;

constexpr size_t kMaxPacket = 1150;      // stays below common internet packet limits
constexpr size_t kMaxCommand = 880;
constexpr size_t kMaxTurnBytes = 900;    // a full turn always fits in one packet
constexpr size_t kMaxQueuedPerPlayer = 64; // more than this stays unacknowledged, so one player cannot flood a match
constexpr int kBytesPerSecond = 6000;    // of one player's commands in the long run; 200 selected units are 800 bytes
constexpr int kBytesAtOnce = 65536;
constexpr int kTurnMs = 33;
constexpr int kTurnUs = 33333;
constexpr uint8_t kRelayPlayer = 255;   // "player" of the relay's own messages

struct Command { uint8_t player; Bytes data; };
using Turn = std::vector<Command>;

class Relay
{
public:
	// The tokens must be random and secret: they are what identifies a player. 0: this seat is still free.
	explicit Relay(const std::vector<uint64_t> &tokens);

	// Returns the player the packet belongs to, or -1 if it is not valid. fresh: it is newer than all before it, so not a copy
	// that somebody sends again.
	int receive(const uint8_t *data, size_t size, int64_t now, bool *fresh = nullptr);
	// A player's program begins. The same token with a higher session is the same player after a restart, who gets everything from
	// the first turn. False when somebody else has the seat, or for an old session.
	bool begin(int player, uint64_t token, uint64_t session, int64_t now);
	bool mayBegin(int player, uint64_t token) const { return token && player >= 0 && player < (int)m_players.size() && (!m_players[player].token || m_players[player].token == token); }
	uint64_t sessionOf(int player) const { return m_players[player].session; }
	int seatOf(uint64_t token) const { if (token) for (size_t i = 0; i < m_players.size(); ++i) if (m_players[i].token == token) return (int)i; return -1; }
	void announce(const Bytes &message) { m_announcements.push_back(message); } // reaches everybody in the same turn
	void closeTurn();
	bool due(int player, int64_t now) const; // is it time to send something to this player?
	std::vector<Bytes> packetsFor(int player, int64_t now);

	uint32_t turnCount() const { return m_first + (uint32_t)m_at.size(); }
	uint32_t acknowledged(int player) const { return m_players[player].nextTurn; }
	// Checksums. With three or more players the odd one out is named by stranger(), once; the match goes on without them.
	// When there is no majority nobody knows who is right: desyncTurn() is the first such turn, otherwise -1.
	int64_t desyncTurn() const { return m_desyncTurn; }
	int stranger() { if (m_strangers.empty()) return -1; const int s = m_strangers.front(); m_strangers.pop_front(); return s; }
	void setOut(int player) { m_players[player].out = true; } // has left: their checksums and their place in the history do not matter
	// The history is what a returning player needs. Above the limit, what everybody has seen is dropped. Returns a player
	// who is so far behind that this is not enough, or -1.
	int trim(size_t limit);
	size_t historyBytes() const { return m_history.size() + m_at.size() * sizeof(m_at[0]); }

private:
	struct Player
	{
		uint64_t token = 0, session = 0, stamp = 0;
		uint32_t nextTurn = 0, holeEnd = 0, nextCommand = 0;
		std::deque<Bytes> queue;
		double allowance = kBytesAtOnce;
		bool out = false; int copies = 1;
		int64_t heard = -1, sent = -1, progress = 0, holeSent = 0, markAt = -1, trip = 150000;
		uint32_t mark = 0, sentTo = 0, sentTurns = 0, number = 0; int burst = 4;
		uint32_t crcTurn = 0; bool anyCrc = false;
	};
	struct Check { std::map<int, uint32_t> seen; bool decided = false; uint32_t right = 0; };
	void addChecksum(int player, uint32_t turn, uint32_t crc);
	void judge(uint32_t turn, Check &check, bool late);
	Bytes pack(Player &p, uint32_t &turn) const;

	std::vector<Player> m_players;
	std::deque<Bytes> m_announcements;
	Bytes m_history;                // the turns as they are sent: number of commands, then player, size and bytes of each
	std::vector<uint32_t> m_at;     // where each turn begins in it
	uint32_t m_first = 0;           // the turns before this one were dropped
	std::map<uint32_t, Check> m_checks;
	std::deque<int> m_strangers;
	int64_t m_desyncTurn = -1;
};

class Client
{
public:
	explicit Client(uint64_t token, uint64_t session = 1) : m_token(token), m_session(session), m_stamp(session) {}

	bool submit(const Bytes &command);
	bool receive(const uint8_t *data, size_t size, int64_t now);
	Bytes packet(int64_t now);
	bool wantsToSend(int64_t now) const; // own commands are waiting: do not wait for the next tick

	// How many turns to run now. Ask often: 0 when the next one is not due or not there, 1 normally, more while catching up.
	// The pace changes a little to keep the reserve right.
	int turnsToRun(int64_t now);
	bool nextTurn(Turn &out);
	void reportChecksum(uint32_t turn, uint32_t crc) { m_crcTurn = turn; m_crc = crc; m_hasCrc = true; }

	uint32_t executed() const { return m_executed; }
	uint64_t session() const { return m_session; }
	size_t buffered() const { return m_ready.size(); }
	size_t pending() const { return m_pending.size(); }
	double targetBuffer() const { return (double)m_reserve / kTurnUs; }
	uint32_t starvedTicks() const { return m_starved; } // 5 ms each
	int64_t late() const { return m_late; } // how long after its best moment the last turn began, in microseconds
	double loss() const { return m_loss; } // of what the relay sends

private:
	void arrived(uint32_t turn, int64_t now);
	void measure();
	int64_t base() const { return m_base < m_baseBefore ? m_base : m_baseBefore; }

	uint64_t m_token, m_session, m_stamp;
	std::deque<Bytes> m_pending;
	uint32_t m_firstPending = 0, m_sentPending = 0;
	int64_t m_sent = -1;
	std::deque<Turn> m_ready;
	std::map<uint32_t, Turn> m_early; // after a gap
	uint32_t m_nextTurn = 0; // next turn needed from the relay
	uint32_t m_executed = 0;
	bool m_hasCrc = false;
	uint32_t m_crcTurn = 0, m_crc = 0;
	uint32_t m_number = 0; bool m_numbered = false; double m_loss = 0.1; // assumed until it is known
	int64_t m_heard = -1, m_settled = 0; uint32_t m_interrupted = 0;

	// When does a turn arrive, compared with the quickest ones? The reserve covers nearly all of the last minute.
	std::vector<int64_t> m_arrivals; size_t m_arrival = 0; uint32_t m_measured = 0;
	int64_t m_base = INT64_MAX, m_baseBefore = INT64_MAX, m_baseSince = 0;
	int64_t m_reserve = 60000;
	bool m_refilling = true;
	int64_t m_nextRun = 0, m_late = 0;
	uint32_t m_starved = 0;
};
} // namespace lockstep
