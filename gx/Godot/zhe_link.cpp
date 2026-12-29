// SPDX-License-Identifier: GPL-3.0-or-later
#include "zhe_link.h"
#include "lockstep.h"
#include "udp.h"
#include "match_host.h"
#include <chrono>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <map>
#include <mutex>
#include <random>
#include <thread>

namespace
{
class LocalLink : public ZheLink
{
public:
	explicit LocalLink(uint8_t slot) : m_slot(slot) {}
	bool submit(const std::vector<uint8_t> &order) override { m_orders.push_back({m_slot, order}); return true; }
	void poll() override {}
	int turnsToRun() override { return 1; }
	bool nextTurn(std::vector<ZheOrder> &out) override { out = std::move(m_orders); m_orders.clear(); return true; }
	void reportChecksum(uint32_t, uint32_t) override {}
	void send() override {}
	uint32_t waited() const override { return 0; }

private:
	uint8_t m_slot;
	std::vector<ZheOrder> m_orders;
};

// Everything about the connection happens on its own thread, so it does not matter how busy the game is: what arrives is
// confirmed at once, and lost orders are repeated while a map loads or a picture takes long.
class RelayLink : public ZheLink
{
public:
	RelayLink(uint64_t token, int loss) : m_token(token), m_session((uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count()), m_client(token, m_session), m_loss(loss), m_random((unsigned)token) {}
	~RelayLink() override { m_stop = true; if (m_thread.joinable()) m_thread.join(); }
	bool open(const std::string &host, const std::string &port) { return m_udp.open(0) && Udp::resolve(host.c_str(), port.c_str(), m_relay) && begin(); }
	bool open(uint32_t address, uint16_t port, uint32_t match, uint8_t seat, uint32_t build)
	{
		m_relay.sin_family = AF_INET; m_relay.sin_port = htons(port); m_relay.sin_addr.s_addr = htonl(address);
		m_hello = lockstep::helloPacket(m_token, m_session, match, seat, build);
		return m_udp.open(0) && begin();
	}
	bool submit(const std::vector<uint8_t> &order) override
	{
		Hold hold(m_lock);
		if (!m_client.submit(order)) return false;
		const int64_t now = lockstep::microseconds();
		if (m_client.wantsToSend(now)) pack(now);
		return true;
	}
	size_t pending() const override { Hold hold(m_lock); return m_client.pending(); }
	int lateMs() const override { Hold hold(m_lock); return (int)(m_client.late() / 1000); }
	Answer answer() const override { Hold hold(m_lock); return m_hello.empty() ? ACCEPTED : m_refused ? REFUSED : NONE; }
	size_t buffered() const override { Hold hold(m_lock); return m_client.buffered(); }
	uint64_t token() const override { return m_token; }
	int silentMs() const override { Hold hold(m_lock); return (int)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - m_heard).count(); }
	void poll() override { m_polled = lockstep::microseconds(); }
	int turnsToRun() override { Hold hold(m_lock); return m_client.turnsToRun(lockstep::microseconds()); }
	bool nextTurn(std::vector<ZheOrder> &out) override
	{
		lockstep::Turn turn;
		{ Hold hold(m_lock); if (!m_client.nextTurn(turn)) return false; }
		out.clear();
		for (lockstep::Command &c : turn) out.push_back({c.player, std::move(c.data)});
		return true;
	}
	void reportChecksum(uint32_t turn, uint32_t crc) override { Hold hold(m_lock); m_client.reportChecksum(turn, crc); }
	void send() override { Hold hold(m_lock); const int64_t now = lockstep::microseconds(); if (now - m_sent > 15000) pack(now); }
	uint32_t waited() const override { Hold hold(m_lock); return m_client.starvedTicks(); }
	std::string state() const override
	{
		Hold hold(m_lock);
		char text[160]; snprintf(text, sizeof text, "reserve=%.0fms late=%dms loss=%.0f%% up=%zu down=%zu behind=%zu", m_client.targetBuffer() * lockstep::kTurnUs / 1000, (int)(m_client.late() / 1000), m_client.loss() * 100, m_up, m_down, m_client.buffered());
		return text;
	}
	void fetch(uint16_t file, uint32_t size) override
	{
		Hold hold(m_lock);
		Download &d = m_downloads[file];
		d = Download(); d.data.resize(size); d.parts.resize((size + lockstep::kFilePart - 1) / lockstep::kFilePart);
	}
	int fetched(uint16_t file, std::vector<uint8_t> &data) override
	{
		Hold hold(m_lock);
		const auto f = m_downloads.find(file);
		if (f == m_downloads.end() || f->second.parts.empty()) return 0;
		Download &d = f->second;
		if (d.have < d.parts.size()) return (int)(d.have * 99 / d.parts.size());
		data = std::move(d.data); m_downloads.erase(f);
		return 100;
	}

private:
	using Clock = std::chrono::steady_clock;
	using Hold = std::lock_guard<std::mutex>;

	bool begin() { m_polled = lockstep::microseconds(); m_thread = std::thread([this] { run(); }); return true; }
	void pack(int64_t now)
	{
		// Nothing else before the relay has answered: it would count for the program that had this seat before, and make the greeting look old.
		if (!m_hello.empty()) { m_sent = now; if (!lost()) m_udp.send(m_relay, m_hello.data(), m_hello.size()); return; }
		const lockstep::Bytes b = m_client.packet(now);
		m_sent = now; m_up += b.size() + 28;
		if (!lost()) m_udp.send(m_relay, b.data(), b.size());
	}
	void run()
	{
		uint8_t buffer[2048]; sockaddr_in from; int size;
		while (!m_stop)
		{
			m_udp.wait(5);
			Hold hold(m_lock);
			for (int n = 0; n < 2000 && (size = m_udp.receive(from, buffer, sizeof buffer)) >= 0; ++n)
			{
				if (size == 0 || from.sin_addr.s_addr != m_relay.sin_addr.s_addr || from.sin_port != m_relay.sin_port || lost()) continue;
				if (m_client.receive(buffer, (size_t)size, lockstep::microseconds())) { m_down += size + 28; m_heard = std::chrono::steady_clock::now(); m_hello.clear(); continue; }
				if (!m_hello.empty() && lockstep::refused(buffer, (size_t)size, m_token)) { m_refused = true; continue; }
				uint16_t file; uint32_t part; const uint8_t *content; size_t length;
				if (lockstep::readPart(buffer, (size_t)size, m_token, file, part, content, length)) arrived(file, part, content, length);
			}
			const int64_t now = lockstep::microseconds();
			if (now - m_polled > 30000000) continue; // the game itself hangs: then the relay may give this player up
			for (auto &d : m_downloads) ask(d.first, d.second);
			if (now - m_sent >= lockstep::kTurnUs || (m_hello.empty() && m_client.wantsToSend(now))) pack(now);
		}
	}

	struct Part { bool here = false, asked = false; Clock::time_point when; };
	// window: how many parts may be on their way. It grows with every part that arrives and shrinks when parts get lost.
	struct Download { std::vector<uint8_t> data; std::vector<Part> parts; size_t have = 0, first = 0, onTheWay = 0; double window = 32, trip = 0.1; Clock::time_point shrunk; };
	std::map<uint16_t, Download> m_downloads;

	void arrived(uint16_t file, uint32_t part, const uint8_t *content, size_t length)
	{
		const auto f = m_downloads.find(file);
		if (f == m_downloads.end() || part >= f->second.parts.size()) return;
		Download &d = f->second; Part &p = d.parts[part];
		const size_t at = (size_t)part * lockstep::kFilePart;
		if (p.here || length != (std::min)(lockstep::kFilePart, d.data.size() - at)) return;
		std::copy(content, content + length, d.data.begin() + at);
		if (p.asked) { --d.onTheWay; d.trip = d.trip * 0.9 + std::chrono::duration<double>(Clock::now() - p.when).count() * 0.1; }
		p.here = true; ++d.have;
		d.window = (std::min)(d.window + 0.5, 512.0);
	}
	void ask(uint16_t file, Download &d)
	{
		const auto now = Clock::now();
		const double patience = (std::max)(0.15, d.trip * 3);
		while (d.first < d.parts.size() && d.parts[d.first].here) ++d.first;
		std::vector<uint32_t> want;
		const auto flush = [&] { if (!want.empty() && !lost()) { const lockstep::Bytes b = lockstep::askPacket(m_token, file, want); m_udp.send(m_relay, b.data(), b.size()); } want.clear(); };
		const size_t end = (std::min)(d.parts.size(), d.first + 2048);
		for (size_t i = d.first; i < end; ++i)
		{
			Part &p = d.parts[i];
			if (p.here || !p.asked || std::chrono::duration<double>(now - p.when).count() < patience) continue;
			p.asked = false; --d.onTheWay;
			if (std::chrono::duration<double>(now - d.shrunk).count() > d.trip) { d.window = (std::max)(32.0, d.window * 0.75); d.shrunk = now; }
		}
		for (size_t i = d.first; i < end && d.onTheWay < (size_t)d.window; ++i)
		{
			Part &p = d.parts[i];
			if (p.here || p.asked) continue;
			p.asked = true; p.when = now; ++d.onTheWay;
			want.push_back((uint32_t)i);
			if (want.size() == 64) flush();
		}
		flush();
	}

	bool lost() { return m_loss > 0 && (int)(m_random() % 100) < m_loss; }
	mutable std::mutex m_lock;
	std::thread m_thread;
	std::atomic<bool> m_stop{false};
	std::atomic<int64_t> m_polled{0};
	int64_t m_sent = 0; size_t m_up = 0, m_down = 0;
	const uint64_t m_token, m_session;
	lockstep::Bytes m_hello; // until the relay answers
	bool m_refused = false;
	std::chrono::steady_clock::time_point m_heard = std::chrono::steady_clock::now();
	lockstep::Client m_client;
	int m_loss;
	std::mt19937 m_random;
	Udp m_udp;
	sockaddr_in m_relay{};
};
} // namespace

std::unique_ptr<ZheLink> zheLocalLink(uint8_t slot) { return std::unique_ptr<ZheLink>(new LocalLink(slot)); }

std::unique_ptr<ZheLink> zheLobbyLink(uint32_t address, uint16_t port, uint32_t match, uint8_t seat, int loss, uint64_t token, uint32_t build)
{
	std::random_device random;
	std::unique_ptr<RelayLink> link(new RelayLink(token ? token : ((uint64_t)random() << 32) | random() | 1, loss));
	return link->open(address, port, match, seat, build) ? std::move(link) : nullptr;
}

std::unique_ptr<ZheLink> zheRelayLink(const std::string &host, const std::string &port, uint64_t token, int loss, std::string &error)
{
	std::unique_ptr<RelayLink> link(new RelayLink(token, loss));
	if (link->open(host, port)) return link;
	error = "cannot reach the relay address " + host + ":" + port;
	return nullptr;
}
