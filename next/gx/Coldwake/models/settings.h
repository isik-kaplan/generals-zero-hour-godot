// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: the settings text of a texture movement, lines of the form "UPerSec=0.5 ; comment". The first line with a name counts.
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace models
{
class Settings
{
public:
	explicit Settings(std::string text)
	{
		text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
		for (size_t at = 0, end; at < text.size(); at = end + 1)
		{
			end = std::min(text.find('\n', at), text.size());
			const std::string line = trimmed(text.substr(at, end - at).c_str());
			if (line[0] == '[' && line.find(']') != std::string::npos) break; // another part, which nothing asks for
			const size_t middle = line.find_first_of("=;");
			if (middle == std::string::npos || line[middle] == ';') continue;
			const std::string name = trimmed(line.substr(0, middle)), value = trimmed(line.substr(middle + 1, line.find(';') - middle - 1));
			if (!name.empty() && !value.empty() && !find(name.c_str())) m_values.emplace_back(name, value);
		}
	}

	float number(const char *name, float otherwise) const
	{
		const char *value = find(name);
		if (!value) return otherwise;
		sscanf(value, "%f", &otherwise);
		return strchr(value, '%') ? otherwise / 100.0f : otherwise;
	}

	int whole(const char *name, int otherwise) const // also as $1F or 1Fh
	{
		const char *value = find(name);
		if (!value) return otherwise;
		const bool hex = *value == '$' || tolower((unsigned char)value[strlen(value) - 1]) == 'h';
		if (!hex) return atoi(value);
		unsigned n = (unsigned)otherwise;
		sscanf(value + (*value == '$'), "%x", &n);
		return (int)n;
	}

	bool yes(const char *name, bool otherwise) const
	{
		const char *value = find(name);
		return !value ? otherwise : strchr("YyTt1", *value) ? true : strchr("NnFf0", *value) ? false : otherwise;
	}

private:
	static std::string trimmed(const std::string &s)
	{
		size_t from = 0, to = s.size();
		while (from < to && (unsigned char)s[from] <= 32) ++from;
		while (to > from && (unsigned char)s[to - 1] <= 32) --to;
		return s.substr(from, to - from);
	}

	const char *find(const char *name) const
	{
		for (const auto &v : m_values) if (v.first == name) return v.second.c_str();
		return nullptr;
	}

	std::vector<std::pair<std::string, std::string>> m_values;
};
}
