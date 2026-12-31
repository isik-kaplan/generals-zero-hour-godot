// SPDX-License-Identifier: GPL-3.0-or-later
#include "room.h"
#include "udp.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <deque>
#include <map>
#include <mutex>
#include <random>
#include <thread>

namespace lockstep
{
namespace
{
using Clock = std::chrono::steady_clock;
enum : uint8_t { kJoin = 0xC5, kHere, kSay, kSaid, kStart, kStarted, kGive, kGot, kProve, kTicket, kKnown, kWho, kIs, kSeats, kSeated };
constexpr size_t kMaxMembers = 2000, kMaxInRoom = 200, kMaxPerHome = 16, kMaxMatches = 600, kMaxMatchesPerHome = 8, kMaxFile = 16 << 20, kMaxStored = 256u << 20, kMaxOfMatch = 24u << 20, kMaxStoredPerHome = 48u << 20;
constexpr double kLobbyRate = 20000, kLobbyAtOnce = 150000; // bytes a second that one home may say; everybody in the room gets them
constexpr int kMaxChecks = 200; // of signatures a second, for everybody together
constexpr auto kMemberGone = std::chrono::seconds(60);
void put(Bytes &b, uint64_t v, int n) { for (int i = 0; i < n; ++i) b.push_back((uint8_t)(v >> (8 * i))); }
uint64_t get(const uint8_t *&p, int n) { uint64_t v = 0; for (int i = 0; i < n; ++i) v |= (uint64_t)*p++ << (8 * i); return v; }
uint64_t hashOf(const std::string &s) { uint64_t h = 14695981039346656037ull; for (unsigned char c : s) h = (h ^ c) * 1099511628211ull; return h; }
uint64_t seatToken(uint64_t secret, uint32_t match, uint32_t host) { return keyedHash(secret, 0x5EA7, match, host) | 1; } // both sides can work it out, so nobody else can take the seat
uint64_t connectionOf(uint64_t secret) { return keyedHash(secret, 0x71C4E7, 0, 0); }
void put(Bytes &b, const Person &p) { b.push_back((uint8_t)p.name.size()); if (p.name.empty()) return; b.insert(b.end(), p.id, p.id + 16); b.insert(b.end(), p.name.begin(), p.name.end()); }
bool get(const uint8_t *&p, const uint8_t *end, Person &who)
{
	who = Person();
	if (p >= end) return false;
	const size_t length = *p++;
	if (!length) return true;
	if (length > 20 || (size_t)(end - p) < 16 + length) return false;
	std::copy(p, p + 16, who.id); who.name.assign((const char *)p + 16, length); p += 16 + length;
	return true;
}
bool madeUp(uint32_t address) { return address >> 22 == (100u << 24 | 64u << 16) >> 22; }
} // namespace

// ---- server

struct RoomServer::Impl
{
	struct Member { uint64_t room; uint32_t address; sockaddr_in at; Clock::time_point heard; Person person; Clock::time_point checked; };
	struct Home { double bytes = kLobbyAtOnce; Clock::time_point when; };
	struct Started { uint32_t home; Clock::time_point when; std::vector<uint64_t> tokens; Bytes seated; };
	using Match = std::pair<uint64_t, uint32_t>; // the owner's secret and the number: nobody can take somebody else's number
	struct Upload { size_t size = 0; Bytes data; std::vector<bool> parts; size_t have = 0; Clock::time_point when; };
	std::map<uint64_t, Member> members; // by their secret
	std::map<Match, Started> matches;
	std::map<uint64_t, uint64_t> tokens; // of seats: whose they are
	std::map<uint32_t, Home> homes;
	std::map<std::pair<Match, uint16_t>, Upload> uploads;
	Clock::time_point cleaned = Clock::now();
	MatchHost host;
	uint64_t key[2]; // for the answers that prove an address, and the numbers of the matches
	uint8_t website[32]; bool accounts = false; // its public key
	uint64_t numbers = 0; Clock::time_point second; int checks = 0;
	Impl() { std::random_device r; for (uint64_t &k : key) k = (uint64_t)r() << 32 | r(); }

	void clean(Clock::time_point now)
	{
		if (now - cleaned < std::chrono::seconds(5)) return;
		cleaned = now;
		for (auto it = members.begin(); it != members.end();) it = now - it->second.heard > kMemberGone ? members.erase(it) : std::next(it);
		for (auto it = matches.begin(); it != matches.end();) if (host.has(it->first.second, it->first.first)) ++it; else { for (uint64_t t : it->second.tokens) tokens.erase(t); it = matches.erase(it); }
		for (auto it = homes.begin(); it != homes.end();) it = now - it->second.when > std::chrono::seconds(30) ? homes.erase(it) : std::next(it);
		for (auto it = uploads.begin(); it != uploads.end();) it = !matches.count(it->first.first) || (now - it->second.when > std::chrono::minutes(2) && it->second.have < it->second.parts.size()) ? uploads.erase(it) : std::next(it);
	}

	// May this home say that much more? What makes the server send counts.
	bool allowed(const sockaddr_in &from, double bytes, Clock::time_point now)
	{
		Home &h = homes[from.sin_addr.s_addr];
		if (h.when != Clock::time_point()) h.bytes = (std::min)(kLobbyAtOnce, h.bytes + kLobbyRate * std::chrono::duration<double>(now - h.when).count());
		h.when = now;
		if (h.bytes < bytes) return false;
		h.bytes -= bytes;
		return true;
	}

	// False: too many are being checked, the player asks again.
	bool identify(Member &m, uint64_t secret, const uint8_t *ticket, size_t size, Clock::time_point now)
	{
		if (!accounts || size < kMinTicket || size > kMaxTicket) { m.person = Person(); return true; }
		if (!m.person.name.empty() && std::equal(m.person.id, m.person.id + 16, ticket + 9)) return true; // it is repeated all the time
		if (now - second > std::chrono::seconds(1)) { second = now; checks = 0; }
		if (now - m.checked < std::chrono::seconds(1) || checks >= kMaxChecks) return false;
		++checks; m.checked = now;
		Person person;
		if (readTicket(ticket, size, connectionOf(secret), website, std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(), person))
			for (auto &o : members) if (!o.second.person.name.empty() && std::equal(person.id, person.id + 16, o.second.person.id)) o.second.person = Person(); // one place for each player: the newest
		m.person = person;
		return true;
	}

	// Called on the host's thread for everything that is not part of a match.
	void receive(const sockaddr_in &from, const uint8_t *data, size_t size)
	{
		const auto now = Clock::now();
		clean(now);
		if (size < 9) return;
		const uint8_t *p = data + 1, *end = data + size;
		const uint64_t secret = get(p, 8);
		if (data[0] == kJoin)
		{
			if (size != 29) return;
			const uint64_t room = get(p, 8); const uint32_t address = (uint32_t)get(p, 4);
			// Nobody gets in, and nobody is sent more than this short answer, before the sender has shown that packets reach it there.
			const uint64_t proof = keyedHash(key[0], key[1], secret, (uint64_t)from.sin_addr.s_addr << 16 | from.sin_port);
			if (get(p, 8) != proof) { Bytes b{kProve}; put(b, secret, 8); put(b, proof, 8); host.send(from, b); return; }
			auto it = members.find(secret);
			if (it == members.end())
			{
				if (members.size() >= kMaxMembers || !madeUp(address)) return;
				size_t others = 0, home = 0;
				for (const auto &m : members) home += m.second.at.sin_addr.s_addr == from.sin_addr.s_addr;
				if (home >= kMaxPerHome) return;
				for (const auto &m : members) if (m.second.room == room) { ++others; if (m.second.address == address) return; }
				if (others >= kMaxInRoom) return;
				it = members.emplace(secret, Member{room, address, from, now, {}, {}}).first;
			}
			else if (it->second.room != room || it->second.address != address) return;
			it->second.at = from; it->second.heard = now;
			Bytes b{kHere}; put(b, secret, 8);
			host.send(from, b);
			return;
		}
		const auto me = members.find(secret);
		if (me == members.end() || me->second.at.sin_addr.s_addr != from.sin_addr.s_addr) return;
		Member &m = me->second;
		if (data[0] == kSay)
		{
			if (size < 14 || size > 13 + kMaxLobby) return;
			if (!allowed(from, (double)size + 50, now)) return;
			const uint32_t to = (uint32_t)get(p, 4);
			for (const auto &o : members)
			{
				if (o.first == secret || o.second.room != m.room || (to != kEverybody && to != o.second.address)) continue;
				Bytes b{kSaid}; put(b, o.first, 8); put(b, m.address, 4); b.insert(b.end(), p, end);
				host.send(o.second.at, b);
			}
		}
		else if (data[0] == kStart)
		{
			if (size < 13 || (size - 13) % 4 || size > 13 + 4 * 8) return;
			const Match match{secret, (uint32_t)get(p, 4)};
			const auto old = matches.find(match);
			// The start is repeated until the answer arrives; an old number may come back in a later match.
			if (old == matches.end() || now - old->second.when > std::chrono::seconds(20))
			{
				size_t own = 0; for (const auto &x : matches) own += x.second.home == from.sin_addr.s_addr && x.first != match;
				if (matches.size() >= kMaxMatches || own >= kMaxMatchesPerHome) return;
				std::vector<MatchHost::Seat> seats; Started started{from.sin_addr.s_addr, now, {}, {}}; std::map<uint64_t, uint64_t> whose;
				for (int i = 0; i < 2; ++i) put(started.seated, keyedHash(key[1], key[0], ++numbers, secret), 8);
				while (p < end)
				{
					const uint32_t address = (uint32_t)get(p, 4); uint32_t real = 0; uint64_t token = 0; Person person;
					if (address)
					{
						for (const auto &o : members) if (o.second.room == m.room && o.second.address == address) { real = ntohl(o.second.at.sin_addr.s_addr); token = seatToken(o.first, match.second, m.address); whose[token] = o.first; person = o.second.person; }
						if (!real) return;
					}
					seats.push_back({real, token}); put(started.seated, person);
				}
				host.add(match.second, seats, 0, secret);
				if (old != matches.end()) for (uint64_t t : old->second.tokens) tokens.erase(t);
				for (const auto &w : whose) { started.tokens.push_back(w.first); tokens[w.first] = w.second; }
				matches[match] = std::move(started);
			}
			Bytes b{kStarted}; put(b, secret, 8); put(b, match.second, 4);
			host.send(from, b);
		}
		else if (data[0] == kTicket)
		{
			if (!allowed(from, 60, now) || !identify(m, secret, p, (size_t)(end - p), now)) return;
			Bytes b{kKnown}; put(b, secret, 8); b.push_back(!m.person.name.empty() ? RoomClient::SIGNED_IN : accounts && p < end ? RoomClient::REFUSED : RoomClient::GUEST);
			host.send(from, b);
		}
		else if (data[0] == kWho)
		{
			if (size != 13 || !allowed(from, 100, now)) return;
			const uint32_t address = (uint32_t)get(p, 4); Bytes b{kIs}; put(b, secret, 8); put(b, address, 4);
			Person person; for (const auto &o : members) if (o.second.room == m.room && o.second.address == address) person = o.second.person;
			put(b, person);
			host.send(from, b);
		}
		else if (data[0] == kSeats)
		{
			if (size != 17 || !allowed(from, 400, now)) return;
			const uint32_t match = (uint32_t)get(p, 4), owner = (uint32_t)get(p, 4);
			const uint64_t token = seatToken(secret, match, owner);
			for (const auto &x : matches) if (x.first.second == match && std::count(x.second.tokens.begin(), x.second.tokens.end(), token))
			{
				Bytes b{kSeated}; put(b, secret, 8); put(b, match, 4); put(b, owner, 4); b.insert(b.end(), x.second.seated.begin(), x.second.seated.end());
				host.send(from, b);
			}
		}
		else if (data[0] == kGive)
		{
			if (size < 24) return;
			const Match match{secret, (uint32_t)get(p, 4)}; const uint16_t file = (uint16_t)get(p, 2); const uint32_t whole = (uint32_t)get(p, 4), part = (uint32_t)get(p, 4);
			const auto owner = matches.find(match);
			if (owner == matches.end() || whole == 0 || whole > kMaxFile || file > 12) return;
			auto it = uploads.find({match, file});
			if (it == uploads.end())
			{
				size_t stored = whole, ofMatch = whole, ofHome = whole;
				for (const auto &u : uploads) { stored += u.second.size; if (u.first.first == match) ofMatch += u.second.size; const auto x = matches.find(u.first.first); if (x != matches.end() && x->second.home == owner->second.home) ofHome += u.second.size; }
				if (stored > kMaxStored || ofMatch > kMaxOfMatch || ofHome > kMaxStoredPerHome) return;
				it = uploads.emplace(std::make_pair(match, file), Upload()).first;
				it->second.size = whole; it->second.data.resize(whole); it->second.parts.resize((whole + kFilePart - 1) / kFilePart);
			}
			Upload &u = it->second; u.when = now;
			if (whole != u.size) return; // every part says how long the file is; the memory was made for what the first one said
			const size_t at = (size_t)part * kFilePart, length = (size_t)(end - p);
			if (part >= u.parts.size() || length != (std::min)(kFilePart, (size_t)whole - at)) return;
			if (!u.parts[part])
			{
				std::copy(p, end, u.data.begin() + at);
				u.parts[part] = true;
				if (++u.have == u.parts.size()) { host.offer(match.second, file, std::move(u.data), secret); u.data = Bytes(); }
			}
			Bytes b{kGot}; put(b, secret, 8); put(b, match.second, 4); put(b, file, 2); put(b, part, 4);
			host.send(from, b);
		}
	}
};

RoomServer::RoomServer() : m(new Impl)
{
	m->host.others([this](const sockaddr_in &from, const uint8_t *data, size_t size) { m->receive(from, data, size); });
	m->host.proven([this](uint64_t token, uint32_t address) { const auto t = m->tokens.find(token); if (t == m->tokens.end()) return false; const auto x = m->members.find(t->second); return x != m->members.end() && ntohl(x->second.at.sin_addr.s_addr) == address; });
}
void RoomServer::arrived(const sockaddr_in &from, const uint8_t *data, size_t size) { m->host.arrived(from, data, size); }
RoomServer::~RoomServer() { m->host.close(); }
bool RoomServer::open(uint16_t port)
{
	return m->host.open(port);
}
void RoomServer::tickets(const uint8_t key[32]) { std::copy(key, key + 32, m->website); m->accounts = true; }
void RoomServer::fixedKey(uint64_t a, uint64_t b) { m->key[0] = a; m->key[1] = b; }
std::string RoomServer::status()
{
	std::string s;
	m->host.locked([&] { size_t known = 0; for (const auto &p : m->members) known += !p.second.person.name.empty(); s = std::to_string(m->members.size()) + " people here (" + std::to_string(known) + " signed in), " + std::to_string(m->matches.size()) + " matches"; });
	return s + ", " + std::to_string(m->host.people()) + " playing";
}

// ---- client

struct RoomClient::Impl
{
	struct Give { uint32_t match; uint16_t file; Bytes data; std::vector<Clock::time_point> asked; std::vector<bool> got; size_t first = 0; double window = 32; };
	struct Start { uint32_t match; Bytes packet; Clock::time_point when; };
	Udp udp;
	sockaddr_in server{};
	bool found = false;
	uint64_t secret = 0;
	uint32_t address = 0;
	Bytes join; uint64_t proof = 0;
	std::mutex lock;
	std::deque<std::pair<uint32_t, Bytes>> inbox;
	std::deque<Start> starts;
	std::deque<Give> gives;
	Clock::time_point answered{}, joined{};
	Bytes ticket; Known known = NO_ANSWER; Clock::time_point shown{};
	struct Asked { Clock::time_point when{}; bool answered = false; Person person; };
	bool answers = false;
	std::map<uint32_t, Asked> people; unsigned peopleChanged = 0; // by their made-up address
	void askAgain() { for (auto &a : people) a.second.when = {}; }
	uint32_t match = 0, owner = 0; bool wanted = false, seated = false; Seats seats; Clock::time_point askedSeats{};
	std::atomic<bool> stop{false};
	std::thread thread;

	void receive(const uint8_t *data, size_t size)
	{
		if (size < 9) return;
		const uint8_t *p = data + 1, *end = data + size;
		if (get(p, 8) != secret) return;
		if (data[0] == kProve) { if (size == 17) { proof = get(p, 8); joined = {}; } return; }
		answered = Clock::now();
		if (data[0] == kSaid && size > 13)
		{
			const uint32_t from = (uint32_t)get(p, 4);
			if (inbox.size() < 500) inbox.emplace_back(from, Bytes(p, end));
		}
		else if (data[0] == kStarted && size == 13)
		{
			const uint32_t match = (uint32_t)get(p, 4);
			for (auto it = starts.begin(); it != starts.end();) it = it->match == match ? starts.erase(it) : std::next(it);
		}
		else if (data[0] == kKnown && size == 10 && *p <= REFUSED && !ticket.empty()) { if (known != (Known)*p) askAgain(); known = (Known)*p; }
		else if (data[0] == kIs && size > 13)
		{
			answers = true;
			const auto of = people.find((uint32_t)get(p, 4)); Person person;
			if (of != people.end() && get(p, end, person)) { of->second.answered = true; peopleChanged += of->second.person.name != person.name; of->second.person = person; }
		}
		else if (data[0] == kSeated && size > 33 && wanted && !seated)
		{
			if ((uint32_t)get(p, 4) != match || (uint32_t)get(p, 4) != owner) return;
			std::copy(p, p + 16, seats.key); p += 16; seats.people.clear();
			for (Person person; p < end && seats.people.size() < 8; seats.people.push_back(person)) if (!get(p, end, person)) return;
			seated = true;
		}
		else if (data[0] == kGot && size == 19)
		{
			const uint32_t match = (uint32_t)get(p, 4); const uint16_t file = (uint16_t)get(p, 2); const uint32_t part = (uint32_t)get(p, 4);
			for (Give &g : gives) if (g.match == match && g.file == file && part < g.got.size() && !g.got[part]) { g.got[part] = true; g.window = (std::min)(g.window + 0.5, 256.0); }
		}
	}

	void tick()
	{
		const auto now = Clock::now();
		const bool lost = now - answered > std::chrono::seconds(5);
		if (now - joined > (lost ? std::chrono::milliseconds(500) : std::chrono::milliseconds(3000))) { joined = now; Bytes b = join; put(b, proof, 8); udp.send(server, b.data(), b.size()); }
		if (!lost && !ticket.empty() && now - shown > std::chrono::seconds(3)) { shown = now; Bytes b{kTicket}; put(b, secret, 8); b.insert(b.end(), ticket.begin(), ticket.end()); udp.send(server, b.data(), b.size()); } // again and again: the server may have been started anew
		int asked = 0;
		if (!lost) for (auto &a : people) if (now - a.second.when > std::chrono::seconds(a.second.answered ? 30 : 2) && asked++ < 3) { a.second.when = now; Bytes b{kWho}; put(b, secret, 8); put(b, a.first, 4); udp.send(server, b.data(), b.size()); }
		if (wanted && !seated && now - askedSeats > std::chrono::seconds(1)) { askedSeats = now; Bytes b{kSeats}; put(b, secret, 8); put(b, match, 4); put(b, owner, 4); udp.send(server, b.data(), b.size()); }
		if (!starts.empty() && now - starts.front().when > std::chrono::milliseconds(150)) { starts.front().when = now; udp.send(server, starts.front().packet.data(), starts.front().packet.size()); }
		if (gives.empty() || !starts.empty()) return; // the server takes files only for a match that it knows
		Give &g = gives.front();
		while (g.first < g.got.size() && g.got[g.first]) ++g.first;
		if (g.first == g.got.size()) { gives.pop_front(); return; }
		size_t onTheWay = 0;
		for (size_t i = g.first; i < g.got.size() && onTheWay < (size_t)g.window; ++i)
		{
			if (g.got[i]) continue;
			++onTheWay;
			if (g.asked[i] != Clock::time_point() && now - g.asked[i] < std::chrono::milliseconds(400)) continue;
			if (g.asked[i] != Clock::time_point()) g.window = (std::max)(16.0, g.window - 1); // got lost
			g.asked[i] = now;
			const size_t at = i * kFilePart;
			Bytes b{kGive}; put(b, secret, 8); put(b, g.match, 4); put(b, g.file, 2); put(b, g.data.size(), 4); put(b, i, 4);
			b.insert(b.end(), g.data.begin() + at, g.data.begin() + (std::min)(at + kFilePart, g.data.size()));
			udp.send(server, b.data(), b.size());
		}
	}

	void run()
	{
		uint8_t buffer[2048]; sockaddr_in from; int size;
		while (!stop)
		{
			{
				std::lock_guard<std::mutex> hold(lock);
				for (int n = 0; n < 2000 && (size = udp.receive(from, buffer, sizeof buffer)) >= 0; ++n)
					if (size > 0 && from.sin_addr.s_addr == server.sin_addr.s_addr && from.sin_port == server.sin_port) receive(buffer, (size_t)size);
				tick();
			}
			udp.wait(10);
		}
	}
};

RoomClient::RoomClient(const std::string &host, const std::string &port, const std::string &room) : m(new Impl)
{
	std::random_device random;
	m->secret = ((uint64_t)random() << 32) | random();
	m->address = 100u << 24 | 64u << 16 | (1 + random() % ((1u << 22) - 2));
	m->join.push_back(kJoin); put(m->join, m->secret, 8); put(m->join, hashOf(room), 8); put(m->join, m->address, 4);
	m->found = m->udp.open(0) && Udp::resolve(host.c_str(), port.c_str(), m->server);
	if (m->found) m->thread = std::thread([this] { m->run(); });
}
RoomClient::~RoomClient() { m->stop = true; if (m->thread.joinable()) m->thread.join(); }
bool RoomClient::found() const { return m->found; }
bool RoomClient::here() { std::lock_guard<std::mutex> hold(m->lock); return m->answered != Clock::time_point() && Clock::now() - m->answered < std::chrono::seconds(10); }
uint32_t RoomClient::address() const { return m->address; }
uint64_t RoomClient::token(uint32_t match, uint32_t host) const { return seatToken(m->secret, match, host); }
uint32_t RoomClient::server() const { return ntohl(m->server.sin_addr.s_addr); }
uint16_t RoomClient::port() const { return ntohs(m->server.sin_port); }

uint64_t RoomClient::connection() const { return connectionOf(m->secret); }
void RoomClient::ticket(Bytes ticket)
{
	std::lock_guard<std::mutex> hold(m->lock);
	if (ticket.empty() && !m->ticket.empty()) { Bytes b{kTicket}; put(b, m->secret, 8); m->udp.send(m->server, b.data(), b.size()); }
	m->ticket = std::move(ticket); m->known = NO_ANSWER; m->shown = {}; m->askAgain();
}
RoomClient::Known RoomClient::known() { std::lock_guard<std::mutex> hold(m->lock); return m->known; }
bool RoomClient::answers()
{
	{ std::lock_guard<std::mutex> hold(m->lock); if (m->answers) return true; }
	Person person; who(address(), person);
	return false;
}
bool RoomClient::who(uint32_t address, Person &person)
{
	std::lock_guard<std::mutex> hold(m->lock);
	if (m->people.size() >= 400 && !m->people.count(address)) m->people.clear(); // more than a room holds: most of them have left
	person = m->people[address].person;
	return !person.name.empty();
}
unsigned RoomClient::peopleChanged() { std::lock_guard<std::mutex> hold(m->lock); return m->peopleChanged; }
bool RoomClient::seats(uint32_t match, uint32_t host, Seats &seats)
{
	std::lock_guard<std::mutex> hold(m->lock);
	if (!m->wanted || m->match != match || m->owner != host) { m->wanted = true; m->seated = false; m->match = match; m->owner = host; m->askedSeats = {}; }
	if (m->seated) seats = m->seats;
	return m->seated;
}

void RoomClient::send(uint32_t to, const uint8_t *data, size_t size)
{
	if (!m->found || size == 0 || size > kMaxLobby) return;
	Bytes b{kSay}; put(b, m->secret, 8); put(b, to, 4); b.insert(b.end(), data, data + size);
	std::lock_guard<std::mutex> hold(m->lock);
	m->udp.send(m->server, b.data(), b.size());
}

int RoomClient::receive(uint32_t &from, uint8_t *data, size_t size)
{
	std::lock_guard<std::mutex> hold(m->lock);
	if (m->inbox.empty()) return 0;
	const auto message = std::move(m->inbox.front());
	m->inbox.pop_front();
	from = message.first;
	const size_t n = (std::min)(size, message.second.size());
	std::copy(message.second.begin(), message.second.begin() + n, data);
	return (int)n;
}

void RoomClient::startMatch(uint32_t match, const std::vector<uint32_t> &people)
{
	Impl::Start s{match, Bytes{kStart}, {}};
	put(s.packet, m->secret, 8); put(s.packet, match, 4);
	for (uint32_t a : people) put(s.packet, a, 4);
	std::lock_guard<std::mutex> hold(m->lock);
	m->gives.clear(); m->starts.clear(); m->starts.push_back(std::move(s));
}

void RoomClient::offer(uint32_t match, uint16_t file, Bytes data)
{
	Impl::Give g; g.match = match; g.file = file; g.data = std::move(data);
	const size_t parts = (g.data.size() + kFilePart - 1) / kFilePart;
	g.asked.resize(parts); g.got.resize(parts);
	std::lock_guard<std::mutex> hold(m->lock);
	m->gives.push_back(std::move(g));
}
} // namespace lockstep
