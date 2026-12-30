// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: what the game's two kinds of text do not share.
#include "PreRTS.h"
#include "Common/AsciiString.h"
#include "ICU/utf8.h"
#include <cctype>
#include <cwctype>
#include <string>
#ifdef __APPLE__
#include <xlocale.h>
#endif
#include <locale.h>

const AsciiString AsciiString::TheEmptyString;
const UnicodeString UnicodeString::TheEmptyString;

namespace gametext
{
bool isBlank(char c) { return isspace(c) != 0; }
bool isBlank(WideChar c) { return iswspace(c) != 0; }

int print(char *to, size_t size, const char *format, va_list args) { return vsnprintf(to, size, format, args); }

#ifdef _WIN32
int print(WideChar *to, size_t size, const WideChar *format, va_list args) { return vswprintf(to, size, format, args); }
#else
// Texts of the game are written for Windows, where %s in a wide text means a wide one and %S a narrow one. Elsewhere these are %ls and %hs.
static std::wstring formatOfHere(const WideChar *f)
{
	std::wstring made;
	while (*f)
	{
		made += *f;
		if (*f++ != L'%') continue;
		if (*f == L'%') { made += *f++; continue; }
		while (*f && wcschr(L"0123456789$-+ #'*.", *f)) made += *f++;
		const bool sized = *f && wcschr(L"hljztL", *f);
		while (*f && wcschr(L"hljztL", *f)) made += *f++;
		if (!sized && (*f == L's' || *f == L'S')) { made += *f++ == L's' ? L"ls" : L"hs"; continue; }
		if (*f) made += *f++;
	}
	return made;
}

int print(WideChar *to, size_t size, const WideChar *format, va_list args)
{
	static const locale_t mac = newlocale(LC_CTYPE_MASK, "UTF-8", (locale_t)0), utf8 = mac ? mac : newlocale(LC_CTYPE_MASK, "C.UTF-8", (locale_t)0); // the plain locale refuses letters like Cyrillic ones
	const locale_t before = uselocale(utf8);
	const int length = vswprintf(to, size, formatOfHere(format).c_str(), args);
	uselocale(before);
	return length;
}
#endif
}

void AsciiString::toLower()
{
	bool upper = false;
	for (const char *s = str(); *s && !upper; ++s) upper = isupper((unsigned char)*s) != 0;
	if (!upper) return;
	makeOwn(getLength());
	for (char *s = m_data->text(); *s; ++s) *s = (char)tolower((unsigned char)*s);
}

void AsciiString::translate(const UnicodeString &from)
{
	const size_t wide = wcslen(from.str()), len = Wide_To_Utf8_Len(from.str(), wide);
	if (len == 0 || len >= MAX_LEN) clear();
	else Wide_To_Utf8(getBufferForRead((Int)len), len + 1, from.str(), wide);
}

void UnicodeString::translate(const AsciiString &from)
{
	const char *s = from.str();
	const size_t bytes = strlen(s), len = Utf8_To_Wide_Len(s, bytes);
	if (len == 0) { clear(); return; }
	if (len != UTF8_INVALID) { Utf8_To_Wide(getBufferForRead((Int)len), len + 1, s, bytes); return; }
	WideChar *to = getBufferForRead((Int)bytes);
	for (size_t i = 0; i <= bytes; ++i) to[i] = (WideChar)(unsigned char)s[i];
}
