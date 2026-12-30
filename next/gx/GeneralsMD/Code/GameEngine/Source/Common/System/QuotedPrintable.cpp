// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: text for the settings files. Everything but the letters and digits of ASCII is _ and two hex digits; wide text is written as UTF-16, the low byte first.
#include "PreRTS.h"
#include "Common/QuotedPrintable.h"
#include <algorithm>
#include <string>

namespace
{
const size_t longest = 1023; // as always, and other programs read these files

std::string coded(unsigned char c)
{
	if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) return std::string(1, (char)c);
	const char *digits = "0123456789ABCDEF";
	return {'_', digits[c >> 4], digits[c & 15]};
}

int digit(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

int decoded(const char *&s) ///< -1: the end, or no hex digits
{
	if (*s != '_') return *s ? (unsigned char)*s++ : -1;
	const int high = digit(s[1]), low = high < 0 ? -1 : digit(s[2]);
	if (low < 0) return -1;
	s += 3;
	return high << 4 | low;
}
}

AsciiString UnicodeStringToQuotedPrintable(UnicodeString original)
{
	std::string to;
	for (const WideChar *s = original.str(); *s; ++s)
	{
		const std::string next = coded((unsigned char)(*s & 0xff)) + coded((unsigned char)(*s >> 8 & 0xff));
		if (to.size() + next.size() > longest) break;
		to += next;
	}
	return to.c_str();
}

AsciiString AsciiStringToQuotedPrintable(AsciiString original)
{
	std::string to;
	for (const char *s = original.str(); *s && to.size() + 2 < longest; ++s) to += coded((unsigned char)*s);
	return to.c_str();
}

UnicodeString QuotedPrintableToUnicodeString(AsciiString original)
{
	std::basic_string<WideChar> to;
	const char *s = original.str();
	while (to.size() < longest)
	{
		const int low = decoded(s), high = low < 0 ? -1 : decoded(s);
		if (high < 0) break;
		to += (WideChar)(high << 8 | low);
	}
	return to.c_str();
}

AsciiString QuotedPrintableToAsciiString(AsciiString original) // of maps: does its best with what is not right
{
	std::string to;
	for (const char *s = original.str(); *s && to.size() < longest; ++s)
	{
		if (*s != '_') { to += *s; continue; }
		if (!s[1]) break;
		int c = std::max(digit(*++s), 0);
		if (s[1]) c = c << 4 | std::max(digit(*++s), 0);
		to += (char)c;
	}
	return to.c_str();
}
