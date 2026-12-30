// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"
#include "GameNetwork/MapRulesCheck.h"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <vector>

struct MapRulesKind { const char *name, *fields; };
struct MapRulesField { const char *name; double most; bool zero, minus, words; const char *only; };
#include "MapRulesList.inc"

// The words of a line as INI::readLine and strtok see them. A line that they would cut or change is refused before.
static std::vector<std::string> wordsOf(const char *line, size_t length)
{
	std::vector<std::string> words;
	bool inside = false;
	for (size_t i = 0; i < length && line[i] != ';'; ++i)
	{
		if (strchr(" \t\r=", line[i])) { inside = false; continue; }
		if (!inside) words.emplace_back();
		inside = true;
		words.back() += line[i];
	}
	return words;
}

static bool wordFits(const std::string &word, const MapRulesField *field)
{
	if (word.size() > 100 || word.find('\\') != std::string::npos || word.find("..") != std::string::npos || word.find('/', word.compare(0, 2, "//") ? 0 : 2) != std::string::npos)
		return false; // no places on the disk or in the network
	const std::string stem = word.substr(0, word.find('.'));
	for (const char *device : { "con", "prn", "aux", "nul", "com", "lpt" }) // CON.wav is the console on some versions of Windows
		if (strnicmp(stem.c_str(), device, 3) == 0 && (stem.size() == 3 ? device[2] != 'm' && device[0] != 'l' : stem.size() == 4 && isdigit((unsigned char)stem[3]) && (device[2] == 'm' || device[0] == 'l'))) return false;
	if (field && field->only) // one of these names and nothing else
	{
		for (const char *p = field->only; *p; p += strcspn(p, " "))
			if (strnicmp(p += strspn(p, " "), word.c_str(), word.size()) == 0 && p[word.size()] == ' ') return true;
		return false;
	}
	const size_t percent = word.find('%');
	if (percent != std::string::npos && (percent == 0 || percent + 1 != word.size() || !strchr("0123456789.", word[percent - 1])))
		return false; // 50% but no formats
	for (size_t at = word.find(':') + 1;;) // 12 or X:12
	{
		const char *part = word.c_str() + at;
		if (isdigit((unsigned char)*part) || *part == '-' || *part == '+' || *part == '.')
		{
			char *end = nullptr;
			const double x = strtod(part, &end);
			if (end != part && (!std::isfinite(x) || (field && (std::fabs(x) > field->most || (x == 0 && !field->zero) || (x < 0 && !field->minus))))) return false;
			if (end == part && field && !field->words) return false;
		}
		else if (field && !field->words) return false; // also nan and inf
		at = word.find(':', at);
		if (at == std::string::npos) return true;
		++at;
	}
}

bool MapRulesFit(const char *text, size_t size, std::string &why)
{
	static const std::unordered_map<std::string, const char *> kinds = [] { std::unordered_map<std::string, const char *> m; for (const MapRulesKind &k : s_kinds) m[k.name] = k.fields; return m; }();
	static const std::unordered_map<std::string, const MapRulesField *> fields = [] { std::unordered_map<std::string, const MapRulesField *> m; for (const MapRulesField &f : s_fields) m[f.name] = &f; return m; }();

	why = "it is too long";
	if (size > 2 * 1024 * 1024) return false;

	std::vector<const char *> open(1, kinds.at("")); // the fields of the blocks around this line
	size_t lines = 0, blocks = 0;
	for (size_t at = 0; at < size; ++lines)
	{
		const char *line = text + at;
		const char *end = static_cast<const char *>(memchr(line, '\n', size - at));
		const size_t length = end ? end - line : size - at;
		at += length + 1;
		why = "line " + std::to_string(lines + 1) + " cannot be right";
		if (length > 500 || lines >= 100000) return false;
		for (size_t i = 0; i < length && line[i] != ';'; ++i)
			if (line[i] != '\t' && line[i] != '\r' && (line[i] < 32 || line[i] > 126)) return false;
		if (memchr(line, 0, length)) return false;

		const std::vector<std::string> words = wordsOf(line, length);
		if (words.empty()) continue;
		if (open.size() > 1 && stricmp(words[0].c_str(), "End") == 0) { open.pop_back(); continue; }

		why = "line " + std::to_string(lines + 1) + " has something that is not allowed: ";
		for (char c : words[0].substr(0, 60)) why += c;
		const std::string wanted = " " + words[0]; // a field is " Name " or " Name> "
		const char *found = nullptr;
		for (const char *p = open.back(); (p = strstr(p, wanted.c_str())) != nullptr; ++p)
			if (p[wanted.size()] == ' ' || p[wanted.size()] == '>') { found = p + wanted.size(); break; }
		if (!found || words[0].find('>') != std::string::npos || words.size() > 100) return false;

		const auto f = fields.find(words[0]);
		for (size_t i = 1; i < words.size(); ++i)
			if (!wordFits(words[i], f == fields.end() ? nullptr : f->second)) { why += " " + words[i].substr(0, 60); return false; }

		if (*found == '>')
		{
			std::string kind = words[0];
			if (kind == "Behavior" || kind == "Draw" || kind == "Body" || kind == "ClientUpdate")
			{
				if (words.size() < 2) return false;
				kind = "=" + words[1];
				why += " " + words[1].substr(0, 60);
			}
			const auto k = kinds.find(kind);
			if (k == kinds.end() || open.size() > 5 || ++blocks > 20000) return false;
			open.push_back(k->second);
		}
	}
	why = open.size() > 1 ? "an End is missing" : "";
	return open.size() == 1;
}
