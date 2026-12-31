// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>
#include <map>
#include <string>

// The keys that a player changed: the file keys.cfg. Lines "name=key". A name is an entry of CommandMap.ini without its BEGIN_
// (select_all), or the text of a command button (controlbar:constructamericabarracks), which all generals of an army share.
// A key is a place on the keyboard, called as on an American one: "b", "ctrl+f5", for keys that are held also "alt" alone, or "none".
// Only keys on this computer: what they do is an order like any click, so the match never asks for this.
struct KeySettings
{
	enum { LARGEST_TEXT = 100000, MOST = 2000, CODES = 256 };
	enum Mods { CTRL = 1, ALT = 2, SHIFT = 4 };
	struct Key
	{
		int code = 0, mods = 0; // code: scan code of a PC keyboard, extended keys plus 128. 0: only mods, or no key at all
		bool operator==(const Key &o) const { return code == o.code && mods == o.mods; }
		bool operator<(const Key &o) const { return code != o.code ? code < o.code : mods < o.mods; }
		bool none() const { return !code && !mods; }
	};
	std::map<std::string, Key> keys;
	bool byPlace = false; // the buttons of the commands have keys by their place in the bar

	const Key *find(const std::string &name) const { auto it = keys.find(lower(name)); return it == keys.end() ? nullptr : &it->second; }

	// The key of the button at this place, 0 to 13: they stand in seven columns of two.
	static Key ofPlace(int place)
	{
		Key k;
		if (place >= 0 && place < 14) k.code = (place % 2 ? 30 : 16) + place / 2; // A to J, Q to U
		return k;
	}

	// Which arrow key this one is for moving the view, 0 to 255: the player may move it with other keys.
	int arrow(int code) const
	{
		static const std::pair<const char *, int> all[] = { { "scroll_up", 200 }, { "scroll_down", 208 }, { "scroll_left", 203 }, { "scroll_right", 205 } };
		for (const auto &a : all) if (const Key *k = find(a.first)) if (k->code == code) return a.second;
		for (const auto &a : all) if (a.second == code && find(a.first)) return 0;
		return code;
	}

	static const char *codeName(int code) // nullptr: not a key that can be chosen. Escape is none, it always leaves things
	{
		static const char *const low[] = { nullptr, nullptr, "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "minus", "equal", "backspace", "tab",
			"q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "lbracket", "rbracket", "enter", nullptr, "a", "s",
			"d", "f", "g", "h", "j", "k", "l", "semicolon", "apostrophe", "tick", nullptr, "backslash", "z", "x", "c", "v",
			"b", "n", "m", "comma", "period", "slash", nullptr, "kpstar", nullptr, "space", nullptr, "f1", "f2", "f3", "f4", "f5",
			"f6", "f7", "f8", "f9", "f10", nullptr, nullptr, "kp7", "kp8", "kp9", "kpminus", "kp4", "kp5", "kp6", "kpplus", "kp1",
			"kp2", "kp3", "kp0", "kpdel", nullptr, nullptr, nullptr, "f11", "f12" };
		if (code >= 0 && code < (int)(sizeof low / sizeof *low)) return low[code];
		switch (code)
		{
			case 156: return "kpenter"; case 181: return "kpslash"; case 199: return "home"; case 200: return "up"; case 201: return "pgup"; case 203: return "left";
			case 205: return "right"; case 207: return "end"; case 208: return "down"; case 209: return "pgdn"; case 210: return "ins"; case 211: return "del";
			default: return nullptr;
		}
	}

	// The first of the keys for which is() says yes, or 0.
	template<class F> static int codeOf(const F &is) { for (int c = 1; c < CODES; ++c) if (codeName(c) && is(c)) return c; return 0; }

	static std::string keyText(const Key &k)
	{
		std::string t;
		for (int m : { CTRL, ALT, SHIFT }) if (k.mods & m) t += std::string(t.empty() ? "" : "+") + modName(m);
		if (const char *name = codeName(k.code)) t += std::string(t.empty() ? "" : "+") + name;
		return t.empty() ? "none" : t;
	}

	// One of the names in keys.cfg?
	static bool goodName(const std::string &s) { return !s.empty() && s.size() <= 100 && s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_:.-") == std::string::npos; }
	static std::string lower(std::string s) { for (char &c : s) c = c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; return s; }

	static bool readKey(const std::string &text, Key &out)
	{
		Key k;
		if (text == "none") { out = k; return true; }
		for (size_t from = 0, plus; from <= text.size(); from = plus + 1)
		{
			plus = std::min(text.find('+', from), text.size());
			const std::string part = text.substr(from, plus - from);
			if (k.code || part.empty()) return false; // nothing follows the key itself
			int mod = 0;
			for (int m : { CTRL, ALT, SHIFT }) if (part == modName(m)) mod = m;
			if (k.mods & mod) return false;
			k.mods |= mod;
			if (!mod) k.code = codeOf([&](int c) { return part == codeName(c); });
			if (!mod && !k.code) return false;
		}
		out = k;
		return true;
	}

	static KeySettings read(const std::string &text)
	{
		KeySettings s;
		std::string line;
		for (size_t i = 0; i <= text.size() && i <= LARGEST_TEXT; ++i)
		{
			const char c = i < text.size() ? text[i] : '\n';
			if (c != '\n' && c != '\r') { if (c != ' ' && c != '\t') line += c; continue; }
			const std::string name = lower(line.substr(0, line.find('='))), value = line.size() > name.size() ? lower(line.substr(name.size() + 1)) : "";
			line.clear();
			Key k;
			if (name == "place") s.byPlace = value == "on";
			else if (goodName(name) && readKey(value, k) && (s.keys.count(name) || s.keys.size() < MOST)) s.keys[name] = k; // the last one counts
		}
		return s;
	}

	// What read() makes of this is the same again.
	std::string text() const
	{
		std::string t = byPlace ? "place=on\n" : "";
		for (const auto &k : keys) t += k.first + "=" + keyText(k.second) + "\n";
		return t;
	}

private:
	static const char *modName(int mod) { return mod == CTRL ? "ctrl" : mod == ALT ? "alt" : "shift"; }
};
