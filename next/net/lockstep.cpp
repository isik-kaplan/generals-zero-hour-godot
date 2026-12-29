// SPDX-License-Identifier: GPL-3.0-or-later
#include "lockstep.h"
#include <algorithm>

namespace lockstep
{
namespace
{
enum : uint8_t { kFromClient = 0xC1, kFromRelay = 0x51 };
constexpr size_t kRelayHead = 31; // bytes before the turns
constexpr int64_t kSecond = 1000000;
constexpr uint32_t kEarlyTurns = 40000; // how far ahead of a gap turns are sent and kept
constexpr size_t kChecks = 4096;
constexpr uint32_t kRepeats = 4;        // new turns are repeated for this many ticks
constexpr uint32_t kChecksumStep = 10;  // turns between two checksums of a player, at least

struct Writer
{
	Bytes out;
	void put(uint64_t v, int n) { for (int i = 0; i < n; ++i) out.push_back((uint8_t)(v >> (8 * i))); }
	void bytes(const Bytes &b) { put(b.size(), 2); out.insert(out.end(), b.begin(), b.end()); }
};

struct Reader
{
	const uint8_t *p; size_t left; bool ok = true;
	uint64_t get(int n)
	{
		if (left < (size_t)n) { ok = false; left = 0; return 0; }
		uint64_t v = 0;
		for (int i = 0; i < n; ++i) v |= (uint64_t)p[i] << (8 * i);
		p += n; left -= n;
		return v;
	}
	Bytes bytes()
	{
		const size_t n = (size_t)get(2);
		if (!ok || n > kMaxCommand || n > left) { ok = false; return {}; }
		Bytes b(p, p + n); p += n; left -= n;
		return b;
	}
};
} // namespace

// ---- relay

Relay::Relay(const std::vector<uint64_t> &tokens) : m_players(tokens.size())
{
	for (size_t i = 0; i < tokens.size(); ++i) m_players[i].token = tokens[i];
}

bool Relay::begin(int player, uint64_t token, uint64_t session, int64_t now)
{
	if (player < 0 || player >= (int)m_players.size() || token == 0) return false;
	Player &p = m_players[player];
	if (p.token == 0) p.token = token;
	if (p.token != token || p.out || session < p.session || (session > p.session && session <= p.stamp)) return false;
	if (session == p.session) return true; // the same greeting again
	if (m_first > 0 && p.session) return false; // the beginning is not there any more
	Player fresh;
	fresh.token = token; fresh.session = fresh.stamp = session; fresh.heard = now; fresh.allowance = p.allowance;
	fresh.crcTurn = p.crcTurn; fresh.anyCrc = p.anyCrc;
	p = std::move(fresh);
	return true;
}

int Relay::receive(const uint8_t *data, size_t size, int64_t now, bool *fresh)
{
	Reader r{data, size};
	if (r.get(1) != kFromClient) return -1;
	const int id = seatOf(r.get(8));
	if (!r.ok || id < 0) return -1;
	Player &p = m_players[id];

	const uint64_t stamp = r.get(8);
	const uint32_t nextTurn = (uint32_t)r.get(4), holeEnd = (uint32_t)r.get(4);
	const uint8_t flags = (uint8_t)r.get(1);
	const uint32_t crcTurn = (uint32_t)r.get(4), crc = (uint32_t)r.get(4), first = (uint32_t)r.get(4);
	const int count = (int)r.get(1);
	std::vector<Bytes> commands;
	for (int i = 0; i < count && r.ok; ++i) commands.push_back(r.bytes());
	// Nothing is applied unless the whole packet is valid. A player who has left stays valid, but has no say.
	if (!r.ok || r.left != 0 || stamp < p.session || nextTurn > turnCount() || holeEnd > turnCount()) return -1;

	const bool newest = stamp > p.stamp;
	if (fresh) *fresh = newest;
	if (newest)
	{
		p.stamp = stamp; p.heard = now;
		p.holeEnd = holeEnd; p.copies = 1 + std::min(flags >> 1 & 3, 2);
	}
	if (nextTurn > p.nextTurn)
	{
		p.nextTurn = nextTurn; p.progress = now; p.burst = std::min(p.burst + 1, 24);
		if (p.markAt >= 0 && nextTurn >= p.mark) { p.trip += (std::min(now - p.markAt, 2 * kSecond) - p.trip) / 5; p.markAt = -1; }
	}
	if (p.out) return id;
	for (size_t i = 0; i < commands.size(); ++i)
	{
		if (first + (uint32_t)i != p.nextCommand) continue; // already have it, or a gap that will be resent
		const double cost = 3.0 + commands[i].size();
		if (p.queue.size() >= kMaxQueuedPerPlayer || p.allowance < cost) break;
		p.allowance -= cost;
		p.queue.push_back(std::move(commands[i]));
		++p.nextCommand;
	}
	if ((flags & 1) && crcTurn < turnCount() && (!p.anyCrc || crcTurn >= p.crcTurn + kChecksumStep))
	{
		p.anyCrc = true; p.crcTurn = crcTurn;
		addChecksum(id, crcTurn, crc);
	}
	return id;
}

void Relay::addChecksum(int player, uint32_t turn, uint32_t crc)
{
	Check &check = m_checks[turn];
	if (!check.seen.emplace(player, crc).second) return; // after a restart the same turns come again
	if (check.decided) { if (crc != check.right && !m_players[player].out) m_strangers.push_back(player); }
	else judge(turn, check, false);
	while (m_checks.size() > kChecks) m_checks.erase(m_checks.begin());
}

void Relay::judge(uint32_t turn, Check &check, bool late)
{
	size_t voters = 0, missing = 0;
	std::map<uint32_t, size_t> votes;
	for (const auto &s : check.seen) if (!m_players[s.first].out) { ++voters; ++votes[s.second]; }
	for (size_t i = 0; i < m_players.size(); ++i) if (m_players[i].session && !m_players[i].out && !check.seen.count((int)i)) ++missing;
	if (voters < 2 || (missing && (votes.size() == 1 || !late))) return;
	uint32_t right = 0; size_t most = 0;
	for (const auto &v : votes) if (v.second > most) { most = v.second; right = v.first; }
	if (most * 2 > voters)
	{
		check.decided = true; check.right = right;
		for (const auto &s : check.seen) if (s.second != right && !m_players[s.first].out) m_strangers.push_back(s.first);
	}
	else if (!missing || turn + 1800 < turnCount()) // nobody is left who could tell, or a minute has passed
	{
		check.decided = true; check.right = right;
		if (m_desyncTurn < 0 || turn < m_desyncTurn) m_desyncTurn = turn;
	}
}

void Relay::closeTurn()
{
	const size_t players = m_players.size(), begin = m_history.size();
	for (Player &p : m_players) p.allowance = std::min<double>(kBytesAtOnce, p.allowance + kBytesPerSecond * (double)kTurnUs / kSecond);
	m_at.push_back((uint32_t)begin);
	m_history.push_back(0);
	size_t size = 1; int count = 0;
	const auto add = [&](uint8_t who, const Bytes &data) {
		m_history.push_back(who); m_history.push_back((uint8_t)data.size()); m_history.push_back((uint8_t)(data.size() >> 8));
		m_history.insert(m_history.end(), data.begin(), data.end());
		size += 3 + data.size(); ++count;
	};
	while (!m_announcements.empty() && count < 255 && size + 3 + m_announcements.front().size() <= kMaxTurnBytes) { add(kRelayPlayer, m_announcements.front()); m_announcements.pop_front(); }
	// One command per player at a time, so that a flood from one player cannot delay the others.
	// A different player goes first every turn. What does not fit goes into the next turn.
	for (bool added = true; added && count < 255;)
	{
		added = false;
		for (size_t i = 0; i < players && count < 255; ++i)
		{
			const size_t id = (turnCount() + i) % players;
			std::deque<Bytes> &queue = m_players[id].queue;
			if (queue.empty() || size + 3 + queue.front().size() > kMaxTurnBytes) continue;
			add((uint8_t)id, queue.front());
			queue.pop_front();
			added = true;
		}
	}
	m_history[begin] = (uint8_t)count;
	// Checksums that some players still owe: after five seconds the others decide without them.
	if (turnCount() % 30 == 0) for (auto &c : m_checks) if (!c.second.decided && c.first + 150 < turnCount()) judge(c.first, c.second, true);
}

bool Relay::due(int player, int64_t now) const
{
	const Player &p = m_players[player];
	if (!p.token || p.heard < 0) return false;
	const int64_t silent = now - p.heard, since = now - p.sent;
	if (p.sent < 0) return true;
	// Whoever does not answer gets only a sign of life; full speed again with the first answer.
	if (silent > 5 * kSecond) return since >= kSecond;
	if (silent > kSecond) return since >= kSecond / 4;
	if (p.sentTurns != turnCount()) return true;
	return p.copies > 1 && p.nextTurn < turnCount() && since >= kTurnUs / p.copies;
}

Bytes Relay::pack(Player &p, uint32_t &turn) const
{
	Writer w;
	w.out.reserve(kMaxPacket);
	w.put(kFromRelay, 1); w.put(p.token, 8); w.put((uint32_t)p.session, 4); w.put(++p.number, 4); w.put(p.nextCommand, 4); w.put(turnCount(), 4); w.put(turn, 4);
	const size_t begin = turn - m_first; size_t end = begin;
	const auto endOf = [&](size_t t) { return t + 1 < m_at.size() ? m_at[t + 1] : (uint32_t)m_history.size(); };
	while (end < m_at.size() && endOf(end) - m_at[begin] <= kMaxPacket - kRelayHead) ++end;
	w.put(end - begin, 2);
	if (end > begin) w.out.insert(w.out.end(), m_history.begin() + m_at[begin], m_history.begin() + endOf(end - 1));
	turn = m_first + (uint32_t)end;
	return std::move(w.out);
}

std::vector<Bytes> Relay::packetsFor(int player, int64_t now)
{
	Player &p = m_players[player];
	std::vector<Bytes> packets;
	const uint32_t missing = std::max(p.nextTurn, m_first), last = turnCount();
	const int64_t patience = std::max<int64_t>(p.trip * 3 / 2, 100000);
	p.sent = now; p.sentTurns = last;
	if (now - p.heard > kSecond) { uint32_t turn = missing; packets.push_back(pack(p, turn)); p.sentTo = turn; return packets; }
	if (now - p.progress > 2 * patience && missing < last) { p.sentTo = missing; p.progress = now; p.burst = std::max(p.burst / 2, 2); } // nothing arrives
	p.sentTo = std::max(p.sentTo, missing);

	// Every turn is sent in several packets, so a lost one is covered by the next. New ones follow without waiting for answers:
	// for a player who is far behind more at a time, as long as they arrive.
	uint32_t turn = std::min(p.sentTo, std::max(missing, last > kRepeats ? last - kRepeats : 0));
	// The player has said that something is missing before the newest turns, or should have confirmed it by now.
	const bool hole = p.holeEnd > missing, overdue = p.markAt >= 0 && now - p.markAt > patience;
	if ((hole || overdue) && missing < turn)
	{
		const bool far = last - missing > 60; // then the answer is worth waiting for, instead of sending it again every time
		if (!far || now - p.holeSent > p.trip)
		{
			p.holeSent = now;
			const uint32_t end = hole ? std::min(p.holeEnd, turn) : turn;
			for (uint32_t t = missing; t < end && packets.size() < (hole ? 8u : 1u);) packets.push_back(pack(p, t));
			if (overdue) p.markAt = -1;
		}
	}
	const size_t most = packets.size() + p.burst;
	do packets.push_back(pack(p, turn)); while (turn < last && turn < missing + kEarlyTurns && packets.size() < most);
	p.sentTo = std::max(p.sentTo, turn);
	if (p.markAt < 0) { p.mark = p.sentTo; p.markAt = now; }
	return packets;
}

int Relay::trim(size_t limit)
{
	if (historyBytes() <= limit) return -1;
	uint32_t keep = turnCount(); int last = -1;
	for (size_t i = 0; i < m_players.size(); ++i) if (m_players[i].session && !m_players[i].out && m_players[i].nextTurn < keep) { keep = m_players[i].nextTurn; last = (int)i; }
	if (keep > m_first)
	{
		const size_t n = keep - m_first; const uint32_t cut = n < m_at.size() ? m_at[n] : (uint32_t)m_history.size();
		m_history.erase(m_history.begin(), m_history.begin() + cut);
		m_at.erase(m_at.begin(), m_at.begin() + n);
		for (uint32_t &at : m_at) at -= cut;
		m_first = keep;
	}
	return historyBytes() > limit ? last : -1;
}

// ---- player

bool Client::submit(const Bytes &command)
{
	if (command.size() > kMaxCommand || m_pending.size() >= 1024) return false;
	m_pending.push_back(command);
	return true;
}

bool Client::wantsToSend(int64_t now) const
{
	if (m_pending.empty() || m_sent < 0) return false;
	const int64_t since = now - m_sent;
	return m_firstPending + m_pending.size() > m_sentPending ? since >= 4000 : since >= kTurnUs / 2;
}

Bytes Client::packet(int64_t now)
{
	Writer w;
	w.put(kFromClient, 1); w.put(m_token, 8); w.put(++m_stamp, 8); w.put(m_nextTurn, 4); w.put(m_early.empty() ? 0 : m_early.begin()->first, 4);
	const int more = m_loss > 0.08 ? 2 : m_loss > 0.01 ? 1 : 0; // extra copies of every packet
	w.put((m_hasCrc ? 1 : 0) | more << 1, 1); w.put(m_crcTurn, 4); w.put(m_crc, 4); w.put(m_firstPending, 4);
	const size_t countAt = w.out.size();
	w.put(0, 1);
	uint8_t count = 0;
	for (const Bytes &c : m_pending)
	{
		if (count == 255 || w.out.size() + 2 + c.size() > kMaxPacket) break;
		w.bytes(c); ++count;
	}
	w.out[countAt] = count;
	m_sent = now; m_sentPending = std::max(m_sentPending, m_firstPending + count);
	return w.out;
}

bool Client::receive(const uint8_t *data, size_t size, int64_t now)
{
	Reader r{data, size};
	if (r.get(1) != kFromRelay || r.get(8) != m_token) return false;
	const uint32_t session = (uint32_t)r.get(4);
	if (session != (uint32_t)m_session && session != 1) return false; // meant for this player's program before it was started again; 1: a relay without greetings
	const uint32_t number = (uint32_t)r.get(4), acked = (uint32_t)r.get(4), closed = (uint32_t)r.get(4), first = (uint32_t)r.get(4);
	const int count = (int)r.get(2);
	std::vector<Turn> turns;
	for (int i = 0; i < count && r.ok; ++i)
	{
		Turn t;
		const int commands = (int)r.get(1);
		for (int c = 0; c < commands && r.ok; ++c) { const uint8_t who = (uint8_t)r.get(1); t.push_back({who, r.bytes()}); }
		turns.push_back(std::move(t));
	}
	if (!r.ok || r.left != 0 || acked > m_firstPending + m_pending.size() || first > m_nextTurn + 2 * kEarlyTurns) return false;

	if (!m_numbered) { m_numbered = true; m_number = number; }
	else if (number > m_number)
	{
		for (uint32_t lost = std::min(number - m_number - 1, 100u); lost--;) m_loss += (1 - m_loss) * 0.01;
		m_loss -= m_loss * 0.01; m_number = number;
	}
	// The first answer, or the first ones after an interruption: how long those turns took says nothing.
	if (m_heard < 0 || now - m_heard > kSecond) m_settled = now + kSecond;
	if (now < m_settled) m_interrupted = std::max(m_interrupted, closed);
	m_heard = now;
	while (m_firstPending < acked) { m_pending.pop_front(); ++m_firstPending; }
	for (size_t i = 0; i < turns.size(); ++i)
	{
		const uint32_t turn = first + (uint32_t)i;
		if (turn == m_nextTurn) { arrived(turn, now); m_ready.push_back(std::move(turns[i])); ++m_nextTurn; }
		else if (turn > m_nextTurn && m_early.size() < 2 * kEarlyTurns) m_early.emplace(turn, std::move(turns[i]));
	}
	while (!m_early.empty() && m_early.begin()->first <= m_nextTurn)
	{
		if (m_early.begin()->first == m_nextTurn) { arrived(m_nextTurn, now); m_ready.push_back(std::move(m_early.begin()->second)); ++m_nextTurn; }
		m_early.erase(m_early.begin());
	}
	return true;
}

void Client::arrived(uint32_t turn, int64_t now)
{
	const int64_t at = now - (int64_t)turn * kTurnUs; // the same for every turn on a perfect connection
	if (now - m_baseSince > 15 * kSecond) { m_baseBefore = m_base; m_base = INT64_MAX; m_baseSince = now; }
	m_base = std::min(m_base, at);
	++m_measured;
	if (turn < m_interrupted) return;
	if (m_arrivals.size() < 1800) m_arrivals.push_back(at); else m_arrivals[m_arrival++ % 1800] = at;
	if (m_measured % 8 == 0) measure();
}

void Client::measure()
{
	std::vector<int64_t> late;
	late.reserve(m_arrivals.size());
	const int64_t begin = base();
	for (int64_t a : m_arrivals) if (a - begin < kSecond) late.push_back(a - begin); // a longer gap is an interruption, no reserve helps
	if (late.empty()) return;
	const size_t n = late.size() - 1 - late.size() / 500;
	std::nth_element(late.begin(), late.begin() + n, late.end());
	const int64_t wanted = std::min<int64_t>(late[n] + 5000, 600000);
	m_reserve = late.size() < 300 ? std::max<int64_t>(wanted, 60000) : wanted;
}

int Client::turnsToRun(int64_t now)
{
	if (m_measured == 0 || now < m_nextRun) return 0;
	const int have = (int)m_ready.size();
	const int64_t late = now - (base() + (int64_t)m_executed * kTurnUs + m_reserve); // since the next turn should have run
	if (have == 0)
	{
		if (late > kTurnUs / 2) { ++m_starved; m_refilling = true; m_nextRun = now + 5000; }
		return 0;
	}
	if (m_refilling && late < -kTurnUs / 2) return 0;
	m_refilling = false; m_late = late;
	// Too early (the reserve grows): 5% slower, nobody sees that. Late: a third of it is made up at once, or every order would stay late.
	m_nextRun = (now - m_nextRun < kTurnUs ? m_nextRun : now) + kTurnUs - std::min<int64_t>(std::max<int64_t>(late / 3, -kTurnUs / 20), kTurnUs / 2);
	return late > kTurnUs * 3 / 2 ? std::min(have, 1 + (int)(late / kTurnUs)) : 1;
}

bool Client::nextTurn(Turn &out)
{
	if (m_ready.empty()) return false;
	out = std::move(m_ready.front());
	m_ready.pop_front(); ++m_executed;
	return true;
}
} // namespace lockstep
