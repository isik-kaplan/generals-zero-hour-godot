// SPDX-License-Identifier: GPL-3.0-or-later
// Quick match: two players of a room who look for a match of one against one find each other by themselves. No engine in here.
// The messages go through the room like those of the lobby; programs that do not know them (0.5.x) throw them away unread.
//   SEEK   to everybody, again and again: who is looking, with which game, army and maps
//   OFFER  from the one with the smaller number to one other: the whole match, first with the count-down, then as final
//   ANSWER back, also again and again: yes, and how far this side is
//   DROP   it does not happen; both go on looking. An ANSWER to an offer that no longer exists gets one too.
// After the final yes nobody can step back. The leader then has the server make the match, and each side begins when the SERVER says
// that the match exists. So no last message between the two can get lost and leave one of them alone.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

struct QuickWish // what a player looks for
{
	uint32_t build = 0, version = 0; // rules with game files, and the program: only equal ones play together
	int army = -1; // -1: random
	int rate = 30; // steps a second; the lower one of both counts
	std::u16string name;
	std::vector<uint32_t> maps; // checksums of those that are allowed
};
struct QuickMatch
{
	struct Player { uint32_t address = 0; int army = -1; std::u16string name; } players[2]; // the first one has the server make the match
	uint32_t number = 0, map = 0; // number: also the seed
	int rate = 30;
};

class QuickPairing
{
public:
	using Bytes = std::vector<uint8_t>;
	struct World
	{
		std::function<void(uint32_t to, const Bytes &)> send; // 0xFFFFFFFF: everybody
		std::function<uint64_t()> random;
		std::function<bool(int army)> armyExists;
		std::function<void(const QuickMatch &)> make;     // the server shall make this match; is repeated until it has answered
		std::function<bool(const QuickMatch &)> made;     // the server says that it exists, and that this player is in it
	};
	enum State { IDLE, SEARCHING, COUNTING, FINAL, PLAY };
	static constexpr size_t kMaxMaps = 200, kMaxName = 12, kMaxPeople = 200;
	static constexpr int64_t kCountDown = 5000;

	explicit QuickPairing(World world) : m_world(std::move(world)) {}
	void search(uint32_t address, const QuickWish &wish, int64_t now); // times in milliseconds, of any clock that never goes back
	bool cancel(); // false: too late, the match begins
	void receive(uint32_t from, const uint8_t *data, size_t size, int64_t now);
	void step(int64_t now);
	static bool ours(const uint8_t *data, size_t size);
	static std::u16string cleanName(std::u16string name); // one that everybody takes

	State state() const { return m_state; }
	const QuickMatch &match() const { return m_match; } // from COUNTING on
	int looking() const { return m_state == IDLE ? 0 : 1 + (int)m_people.size(); }
	int64_t since() const { return m_since; }
	int64_t left() const { return m_left; } // of the count-down

private:
	struct Seeker { uint64_t session = 0; uint32_t waited = 0; bool busy = false; int army = -1, rate = 30; std::u16string name; std::vector<uint32_t> maps; int64_t heard = 0; };
	struct Avoided { int64_t until = 0; int times = 0; };
	void seek(int64_t now);
	void lead(int64_t now);
	void offer(int64_t now);
	void answer(int64_t now);
	void back(bool tell, int64_t now); // to looking for others
	void avoid(uint32_t address, int64_t now);
	bool avoided(uint32_t address, int64_t now) const { const auto a = m_avoided.find(address); return a != m_avoided.end() && now < a->second.until; }
	uint32_t other() const { return m_match.players[m_leads ? 1 : 0].address; }
	void drop(uint32_t to, uint64_t offer) const;

	World m_world;
	State m_state = IDLE;
	uint32_t m_address = 0; QuickWish m_wish; uint64_t m_session = 0;
	int64_t m_since = 0, m_nextSeek = 0, m_nextSend = 0;
	std::map<uint32_t, Seeker> m_people; std::map<uint32_t, Avoided> m_avoided; // by address, which the server vouches for
	// the match being agreed on
	QuickMatch m_match; uint64_t m_offer = 0, m_ended = 0; Bytes m_agreed;
	bool m_leads = false, m_answered = false, m_made = false;
	int64_t m_heard = 0, m_found = 0, m_final = 0, m_left = 0;
};
