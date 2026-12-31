// SPDX-License-Identifier: GPL-3.0-or-later
#include "zhe_quick.h"
#include <algorithm>
#include <cstring>
#include <iterator>

namespace
{
using Bytes = QuickPairing::Bytes;
enum : uint8_t { kSeek = 1, kGone, kOffer, kAnswer, kDrop };
constexpr uint8_t kMark[8] = {'C', 'W', 'q', 'u', 'i', 'c', 'k', 1}; // the last one: raise it when the messages change
constexpr uint32_t kEverybody = 0xFFFFFFFF;
constexpr int64_t kListen = 1000, kSeekEvery = 2000, kSendEvery = 400, kForgotten = 7000, kSilent = 5000, kFinalWait = 6000, kMadeWait = 25000;
constexpr int64_t kSureCount = 4000; // a stranger's program cannot make the count-down shorter than this

void put(Bytes &b, uint64_t v, int n) { for (int i = 0; i < n; ++i) b.push_back((uint8_t)(v >> (8 * i))); }
void put(Bytes &b, const std::u16string &s) { put(b, s.size(), 1); for (char16_t c : s) put(b, c, 2); }
Bytes message(uint8_t type) { Bytes b(kMark, kMark + 8); b.push_back(type); return b; }

struct Reader
{
	const uint8_t *p, *end; bool ok = true;
	uint64_t get(int n) { if (end - p < n) { ok = false; return 0; } uint64_t v = 0; for (int i = 0; i < n; ++i) v |= (uint64_t)*p++ << (8 * i); return v; }
	std::u16string name()
	{
		const size_t n = (size_t)get(1); std::u16string s;
		if (n > QuickPairing::kMaxName) ok = false;
		for (size_t i = 0; ok && i < n; ++i) s += (char16_t)get(2);
		if (ok && s != QuickPairing::cleanName(s)) ok = false;
		return s;
	}
	bool done() const { return ok && p == end; }
};
int armyOf(uint64_t v) { return (int)v - 1; } // 0: random
} // namespace

bool QuickPairing::ours(const uint8_t *data, size_t size) { return size > 8 && !memcmp(data, kMark, 8); }

// Names stand between signs in the text that describes a match, see ParseAsciiStringToGameInfo.
std::u16string QuickPairing::cleanName(std::u16string name)
{
	if (name.size() > kMaxName) name.resize(kMaxName);
	bool seen = false;
	for (char16_t &c : name)
	{
		if (c < 0x20 || c == ',' || c == ':' || c == ';' || (c >= 0x7F && c <= 0x9F) || c == 0x2028 || c == 0x2029 || (c >= 0xD800 && c <= 0xDFFF)) c = '_';
		seen = seen || !(c == 0x20 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200F) || c == 0x202F || c == 0x205F || c == 0x3000);
	}
	return seen ? name : u"Player";
}

void QuickPairing::search(uint32_t address, const QuickWish &wish, int64_t now)
{
	if (m_state != IDLE) return;
	m_address = address; m_wish = wish; m_wish.name = cleanName(wish.name);
	std::sort(m_wish.maps.begin(), m_wish.maps.end());
	m_wish.maps.erase(std::unique(m_wish.maps.begin(), m_wish.maps.end()), m_wish.maps.end());
	if (m_wish.maps.size() > kMaxMaps) m_wish.maps.resize(kMaxMaps);
	m_session = m_world.random(); m_people.clear();
	m_state = SEARCHING; m_since = m_nextSeek = now;
}

bool QuickPairing::cancel()
{
	if (m_state == FINAL || m_state == PLAY) return false;
	if (m_state == IDLE) return true;
	if (m_state == COUNTING) for (int i = 0; i < 3; ++i) drop(other(), m_offer);
	m_world.send(kEverybody, message(kGone));
	m_ended = m_offer; m_state = IDLE; m_people.clear();
	return true;
}

void QuickPairing::drop(uint32_t to, uint64_t offer) const { Bytes b = message(kDrop); put(b, offer, 8); m_world.send(to, b); }

void QuickPairing::avoid(uint32_t address, int64_t now)
{
	if (m_avoided.size() >= kMaxPeople && !m_avoided.count(address)) m_avoided.clear();
	Avoided &a = m_avoided[address];
	if (now > a.until + 120000) a.times = 0;
	// The one who is asked waits half as long. With equal times it would still refuse whenever the other one asks again.
	a.until = now + ((int64_t)(m_leads ? 2000 : 1000) << (std::min)(a.times++, 5));
}

void QuickPairing::back(bool tell, int64_t now)
{
	if (tell) drop(other(), m_offer);
	avoid(other(), now); // somebody else first, if there is anybody
	m_ended = m_offer; m_state = SEARCHING; m_nextSeek = now;
}

void QuickPairing::seek(int64_t now)
{
	m_nextSeek = now + kSeekEvery + (int64_t)(m_world.random() % 400);
	Bytes b = message(kSeek);
	put(b, m_wish.build, 4); put(b, m_wish.version, 4); put(b, m_session, 8); put(b, (uint64_t)(std::min)((now - m_since) / 1000, (int64_t)3600), 2);
	put(b, m_state != SEARCHING, 1); put(b, (uint64_t)(m_wish.army + 1), 1); put(b, (uint64_t)m_wish.rate, 1); put(b, m_wish.name);
	put(b, m_wish.maps.size(), 1); for (uint32_t m : m_wish.maps) put(b, m, 4);
	m_world.send(kEverybody, b);
}

// The one with the smaller number asks. Whoever has the largest number among those who ask is asking somebody who does not, so
// there is always a pair that succeeds.
void QuickPairing::lead(int64_t now)
{
	const std::pair<const uint32_t, Seeker> *best = nullptr; std::vector<uint32_t> maps;
	for (const auto &p : m_people)
	{
		const Seeker &s = p.second;
		if (s.busy || s.session <= m_session || avoided(p.first, now)) continue;
		if (best && (s.waited < best->second.waited || (s.waited == best->second.waited && s.session < best->second.session))) continue;
		std::vector<uint32_t> both;
		std::set_intersection(m_wish.maps.begin(), m_wish.maps.end(), s.maps.begin(), s.maps.end(), std::back_inserter(both));
		if (!both.empty()) { best = &p; maps = std::move(both); }
	}
	if (!best) return;
	const Seeker &s = best->second;
	m_match.players[0] = {m_address, m_wish.army, m_wish.name}; m_match.players[1] = {best->first, s.army, s.name};
	do m_match.number = (uint32_t)m_world.random(); while (!m_match.number);
	m_match.map = maps[m_world.random() % maps.size()]; m_match.rate = (std::min)(m_wish.rate, s.rate);
	m_offer = m_world.random();
	m_agreed.clear(); put(m_agreed, m_offer, 8); put(m_agreed, m_session, 8); put(m_agreed, s.session, 8);
	put(m_agreed, m_match.number, 4); put(m_agreed, m_match.map, 4); put(m_agreed, (uint64_t)m_match.rate, 1);
	for (const auto &p : m_match.players) { put(m_agreed, (uint64_t)(p.army + 1), 1); put(m_agreed, p.name); }
	m_leads = true; m_answered = m_made = false; m_state = COUNTING; m_heard = m_found = now; m_left = kCountDown; m_nextSend = now;
}

void QuickPairing::offer(int64_t now)
{
	m_nextSend = now + kSendEvery;
	Bytes b = message(kOffer); put(b, m_state == FINAL, 1); put(b, (uint64_t)m_left, 2); b.insert(b.end(), m_agreed.begin(), m_agreed.end());
	m_world.send(other(), b);
}

void QuickPairing::answer(int64_t now)
{
	m_nextSend = now + kSendEvery;
	Bytes b = message(kAnswer); put(b, m_offer, 8); put(b, m_state == FINAL, 1);
	m_world.send(other(), b);
}

void QuickPairing::receive(uint32_t from, const uint8_t *data, size_t size, int64_t now)
{
	if (!ours(data, size) || from == m_address || m_state == PLAY) return;
	Reader r{data + 9, data + size};
	switch (data[8])
	{
	case kSeek:
	{
		if (m_state == IDLE) return;
		Seeker s; const uint32_t build = (uint32_t)r.get(4), version = (uint32_t)r.get(4);
		s.session = r.get(8); s.waited = (uint32_t)(std::min)(r.get(2), (uint64_t)3600); s.busy = r.get(1) != 0; s.army = armyOf(r.get(1)); s.rate = (int)r.get(1); s.name = r.name();
		const size_t count = (size_t)r.get(1);
		if (!r.ok || count > kMaxMaps || (size_t)(r.end - r.p) != 4 * count || build != m_wish.build || version != m_wish.version || (s.rate != 30 && s.rate != 60) || !m_world.armyExists(s.army)) return;
		for (size_t i = 0; i < count; ++i) s.maps.push_back((uint32_t)r.get(4));
		std::sort(s.maps.begin(), s.maps.end());
		if (!m_people.count(from))
		{
			if (m_people.size() >= kMaxPeople) return;
			m_nextSeek = (std::min)(m_nextSeek, now + (int64_t)(m_world.random() % 300)); // so that a new one knows us soon
		}
		s.heard = now; m_people[from] = std::move(s);
		return;
	}
	case kGone: if (r.done()) m_people.erase(from); return;
	case kOffer:
	{
		const bool final = r.get(1) != 0; const int64_t left = (std::min)((int64_t)r.get(2), kCountDown);
		const Bytes agreed(r.p, r.end);
		QuickMatch m; const uint64_t offer = r.get(8), leader = r.get(8), guest = r.get(8);
		m.number = (uint32_t)r.get(4); m.map = (uint32_t)r.get(4); m.rate = (int)r.get(1);
		for (auto &p : m.players) { p.army = armyOf(r.get(1)); p.name = r.name(); }
		if (!r.done()) return;
		if ((m_state == COUNTING || m_state == FINAL) && !m_leads && offer == m_offer && from == other())
		{
			if (agreed != m_agreed) return; // it cannot change; without a right one this ends by itself
			m_heard = now;
			if (m_state == FINAL) return;
			m_left = left;
			if (final && now - m_found >= kSureCount) { m_state = FINAL; m_final = now; m_nextSend = now; }
			return;
		}
		if (m_state != SEARCHING || final || offer == m_ended || guest != m_session || leader >= guest || avoided(from, now)
			|| !m.number || !std::binary_search(m_wish.maps.begin(), m_wish.maps.end(), m.map) || (m.rate != 30 && m.rate != 60) || m.rate > m_wish.rate
			|| !m_world.armyExists(m.players[0].army) || m.players[1].army != m_wish.army || m.players[1].name != m_wish.name) { drop(from, offer); return; }
		m.players[0].address = from; m.players[1].address = m_address;
		m_match = m; m_offer = offer; m_agreed = agreed; m_leads = false; m_state = COUNTING; m_heard = m_found = now; m_left = left; m_nextSend = now;
		return;
	}
	case kAnswer:
	{
		const uint64_t offer = r.get(8); const bool final = r.get(1) != 0;
		if (!r.done()) return;
		if ((m_state != COUNTING && m_state != FINAL) || !m_leads || offer != m_offer || from != other()) { drop(from, offer); return; }
		m_heard = now;
		if (!m_answered) { m_answered = true; m_found = now; } // the count-down begins with the first yes
		if (final && m_state == FINAL && !m_made) { m_made = true; m_final = now; m_world.make(m_match); }
		return;
	}
	case kDrop:
	{
		const uint64_t offer = r.get(8);
		if (!r.done() || (m_state != COUNTING && m_state != FINAL) || offer != m_offer || from != other()) return;
		back(false, now);
		return;
	}
	}
}

void QuickPairing::step(int64_t now)
{
	if (m_state == IDLE || m_state == PLAY) return;
	for (auto p = m_people.begin(); p != m_people.end();) p = now - p->second.heard > kForgotten ? m_people.erase(p) : std::next(p);
	if (m_state == SEARCHING && now - m_since >= kListen) lead(now);
	if (m_state == COUNTING)
	{
		if (now - m_heard > kSilent) back(true, now);
		else if (m_leads && m_answered && (m_left = (std::max)((int64_t)0, kCountDown - (now - m_found))) == 0) { m_state = FINAL; m_final = m_nextSend = now; }
	}
	if (m_state == FINAL)
	{
		if (m_leads && !m_made) { if (now - m_final > kFinalWait) back(true, now); } // the server knows nothing of it yet, so this is safe
		else if (m_world.made(m_match)) { m_state = PLAY; m_world.send(kEverybody, message(kGone)); return; }
		// When the leader had no connection for so long, the server may still hear of the match. The guest gives up first and says so to every further offer.
		else if (now - m_final > kMadeWait + (m_leads ? kFinalWait : 0)) back(false, now);
	}
	if ((m_state == COUNTING || m_state == FINAL) && now >= m_nextSend) { if (m_leads) offer(now); else answer(now); }
	if (now >= m_nextSeek) seek(now);
}
