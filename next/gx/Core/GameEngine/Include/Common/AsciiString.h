// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: the game's two kinds of text, AsciiString (bytes, UTF-8 where it holds a player's words) and UnicodeString (wide characters).
// The names and what they answer are EA's; equal texts share one block of memory until one of them is changed.
#pragma once

#include <atomic>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <utility>
#include <Utility/stringex.h>
#include "Lib/BaseType.h"
#include "Common/Debug.h"
#include "Common/Errors.h"

class UnicodeString;

namespace gametext
{
inline size_t length(const char *s) { return strlen(s); }
inline size_t length(const WideChar *s) { return wcslen(s); }
inline int compare(const char *a, const char *b) { return strcmp(a, b); }
inline int compare(const WideChar *a, const WideChar *b) { return wcscmp(a, b); }
inline int compareNoCase(const char *a, const char *b) { return _stricmp(a, b); }
inline int compareNoCase(const WideChar *a, const WideChar *b) { return _wcsicmp(a, b); }
inline const char *find(const char *s, char c) { return strchr(s, c); }
inline const WideChar *find(const WideChar *s, WideChar c) { return wcschr(s, c); }
inline const char *findLast(const char *s, char c) { return strrchr(s, c); }
inline const WideChar *findLast(const WideChar *s, WideChar c) { return wcsrchr(s, c); }
bool isBlank(char c);
bool isBlank(WideChar c);
int print(char *to, size_t size, const char *format, va_list args); // below zero: not possible
int print(WideChar *to, size_t size, const WideChar *format, va_list args);

template<class Self, class C> class Shared
{
public:
	typedef C value_type;
	typedef C *pointer;
	typedef const C *const_pointer;

	enum
	{
		MAX_FORMAT_BUF_LEN = 2048, ///< longest text that format() makes, with its zero
		MAX_LEN = 32767
	};

	Shared() noexcept : m_data(nullptr) {}
	Shared(const Shared &other) noexcept : m_data(other.m_data) { if (m_data) m_data->users.fetch_add(1, std::memory_order_relaxed); }
	Shared(Shared &&other) noexcept : m_data(std::exchange(other.m_data, nullptr)) {}
	Shared(const C *s) : Shared(s, s ? (int)length(s) : 0) {}
	Shared(const C *s, int len) : m_data(nullptr) { set(s, len); }
	~Shared() { clear(); }

	Shared &operator=(const Shared &other) noexcept { Shared copy(other); std::swap(m_data, copy.m_data); return *this; }
	Shared &operator=(Shared &&other) noexcept { std::swap(m_data, other.m_data); return *this; }
	Self &operator=(const C *s) { set(s); return self(); }

	const C *str() const { static const C nothing = 0; return m_data ? m_data->text() : &nothing; }
	int getLength() const { return m_data ? (int)length(m_data->text()) : 0; } ///< up to the first zero
	Bool isEmpty() const { return !m_data || !*m_data->text(); }
	Bool isNotEmpty() const { return !isEmpty(); }
	C getCharAt(int index) const { return m_data ? m_data->text()[index] : 0; }
	C front() const { return getCharAt(0); }
	C back() const { return getCharAt(getLength() - 1); } ///< not of an empty text

	void clear()
	{
		if (m_data && m_data->users.fetch_sub(1, std::memory_order_acq_rel) == 1) free(m_data);
		m_data = nullptr;
	}

	/// Room for len characters and a zero, shared with nobody. What was in it is lost.
	C *getBufferForRead(Int len) { own(len + 1, nullptr, 0); return m_data->text(); }

	void set(const Self &other) { *static_cast<Shared *>(this) = other; }
	void set(const C *s) { set(s, s ? (int)length(s) : 0); }
	void set(const C *s, int len) ///< s may be a part of this text
	{
		if (m_data && s == m_data->text()) return;
		if (len <= 0) { clear(); return; }
		int n = 0; // up to a zero, if one comes earlier
		while (n < len && s[n]) ++n;
		own(len + 1, s, n);
	}

	void concat(const Self &other) { concat(other.str()); }
	void concat(C c) { const C s[2] = {c, 0}; concat(s); }
	void concat(const C *s)
	{
		const size_t more = length(s), old = getLength();
		if (!more) return;
		if (!m_data) { set(s, (int)more); return; }
		Shared before; // s may be a part of this text, so its memory stays until the end
		if (m_data->users.load(std::memory_order_acquire) != 1 || m_data->room < old + more + 1)
		{
			before = std::move(*this);
			own(old + more + 1, before.m_data->text(), old);
		}
		memmove(m_data->text() + old, s, more * sizeof(C));
		m_data->text()[old + more] = 0;
	}

	void trim() ///< no blanks before and after
	{
		if (!m_data) return;
		const C *s = m_data->text();
		while (isBlank(*s)) ++s;
		set(s);
		trimEnd();
	}
	void trimEnd()
	{
		int len = getLength();
		while (len > 0 && isBlank(getCharAt(len - 1))) --len;
		truncateTo(len);
	}
	void removeLastChar() { truncateBy(1); }
	void truncateBy(const Int count) { if (count > 0) truncateTo(count < getLength() ? getLength() - count : 0); }
	void truncateTo(const Int len)
	{
		const int now = getLength();
		if (len < 0 || now <= len) return;
		makeOwn(now);
		m_data->text()[len] = 0;
	}

	void format(Self format, ...) { va_list args; va_start(args, format); format_va(format.str(), args); va_end(args); }
	void format(const C *format, ...) { va_list args; va_start(args, format); format_va(format, args); va_end(args); }
	void format_va(const Self &format, va_list args) { format_va(format.str(), args); }
	void format_va(const C *format, va_list args)
	{
		C made[MAX_FORMAT_BUF_LEN];
		if (print(made, MAX_FORMAT_BUF_LEN, format, args) >= 0) set(made);
	}

	int compare(const Self &other) const { return gametext::compare(str(), other.str()); }
	int compare(const C *s) const { return gametext::compare(str(), s); }
	int compareNoCase(const Self &other) const { return gametext::compareNoCase(str(), other.str()); }
	int compareNoCase(const C *s) const { return gametext::compareNoCase(str(), s); }
	const C *find(C c) const { return gametext::find(str(), c); }
	const C *reverseFind(C c) const { return gametext::findLast(str(), c); }

	// A text that was never set starts and ends with nothing, not even with an empty one.
	Bool startsWith(const C *s) const { return m_data && ::startsWith(str(), s); }
	Bool startsWith(const Self &s) const { return startsWith(s.str()); }
	Bool startsWithNoCase(const C *s) const { return m_data && ::startsWithNoCase(str(), s); }
	Bool startsWithNoCase(const Self &s) const { return startsWithNoCase(s.str()); }
	Bool endsWith(const C *s) const { return m_data && ::endsWith(str(), s); }
	Bool endsWith(const Self &s) const { return endsWith(s.str()); }
	Bool endsWithNoCase(const C *s) const { return m_data && ::endsWithNoCase(str(), s); }
	Bool endsWithNoCase(const Self &s) const { return endsWithNoCase(s.str()); }

	/// Takes the first word off this text. False when there was none left.
	Bool nextToken(Self *token, const C *separators = nullptr)
	{
		static const C blanks[] = {' ', '\n', '\r', '\t', 0};
		if (!separators) separators = blanks;
		const C *start = str();
		while (*start && gametext::find(separators, *start)) ++start;
		const C *end = start;
		while (*end && !gametext::find(separators, *end)) ++end;
		if (end == start) { clear(); token->clear(); return false; }
		const Self word(start, (int)(end - start));
		set(end);
		token->set(word);
		return true;
	}

	friend Bool operator==(const Self &a, const Self &b) { return a.compare(b) == 0; }
	friend Bool operator!=(const Self &a, const Self &b) { return a.compare(b) != 0; }
	friend Bool operator<(const Self &a, const Self &b) { return a.compare(b) < 0; }
	friend Bool operator<=(const Self &a, const Self &b) { return a.compare(b) <= 0; }
	friend Bool operator>(const Self &a, const Self &b) { return a.compare(b) > 0; }
	friend Bool operator>=(const Self &a, const Self &b) { return a.compare(b) >= 0; }

protected:
	struct Data // the characters follow
	{
		std::atomic<int> users;
		unsigned room; // characters, with the zero
		C *text() { return reinterpret_cast<C *>(this + 1); }
	};
	Data *m_data;

	Self &self() { return static_cast<Self &>(*this); }

	void makeOwn(int len) { if (m_data->users.load(std::memory_order_acquire) != 1) own(len + 1, m_data->text(), len); }

	// Memory of this text alone, with room for so many characters. from may be a part of the memory it has now; null leaves the memory as it is.
	void own(size_t room, const C *from, size_t len)
	{
		Data *old = m_data;
		if (!old || old->users.load(std::memory_order_acquire) != 1 || old->room < room)
		{
			m_data = static_cast<Data *>(malloc(sizeof(Data) + room * sizeof(C)));
			if (!m_data) { m_data = old; throw ERROR_OUT_OF_MEMORY; }
			new (m_data) Data{{1}, (unsigned)room};
			m_data->text()[0] = 0;
		}
		if (from)
		{
			memmove(m_data->text(), from, len * sizeof(C));
			m_data->text()[len] = 0;
		}
		if (old && old != m_data) { Shared gone; gone.m_data = old; }
	}
};
}

class AsciiString : public gametext::Shared<AsciiString, char>
{
public:
	using Shared::Shared;
	using Shared::operator=;
	AsciiString() = default;

	static const AsciiString TheEmptyString;

	void translate(const UnicodeString &from); ///< to UTF-8; empty when that is longer than MAX_LEN
	void toLower();
	Bool isNone() const { return m_data && _stricmp(str(), "None") == 0; }

	friend Bool operator==(const AsciiString &a, const char *b) { return a.compare(b) == 0; }
	friend Bool operator!=(const AsciiString &a, const char *b) { return a.compare(b) != 0; }
};

class UnicodeString : public gametext::Shared<UnicodeString, WideChar>
{
public:
	using Shared::Shared;
	using Shared::operator=;
	UnicodeString() = default;

	static const UnicodeString TheEmptyString;

	void translate(const AsciiString &from); ///< from UTF-8, or byte by byte when it is not UTF-8
};
