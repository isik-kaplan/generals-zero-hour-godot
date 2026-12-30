// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: values by name, as maps keep them for objects, teams and players. Sorted by key; copies share their values until one is changed.
#pragma once

#include <algorithm>
#include <memory>
#include <variant>
#include <vector>
#include "Common/AsciiString.h"
#include "Common/NameKeyGenerator.h"

class Dict
{
public:
	enum DataType // written to maps and saves; the same order as in Value
	{
		DICT_NONE = -1, ///< no such key or number
		DICT_BOOL = 0,
		DICT_INT,
		DICT_REAL,
		DICT_ASCIISTRING,
		DICT_UNICODESTRING,
		DICT_TYPE_COUNT
	};

	Dict(Int pairs = 0) { if (pairs) own().reserve(pairs); }

	void clear() { m_pairs.reset(); }
	Int getPairCount() const { return m_pairs ? (Int)m_pairs->size() : 0; }
	NameKeyType getNthKey(Int n) const { const Pair *p = nth(n); return p ? p->key : NAMEKEY_INVALID; }
	DataType getNthType(Int n) const { return type(nth(n)); }
	DataType getType(NameKeyType key) const { return type(find(key)); }
	Bool known(NameKeyType key, DataType d) const { return getType(key) == d; }

	// Nothing (false, 0, "") when the key is missing or holds another type.
	Bool getBool(NameKeyType key, Bool *exists = nullptr) const { return get<DICT_BOOL>(find(key), exists); }
	Int getInt(NameKeyType key, Bool *exists = nullptr) const { return get<DICT_INT>(find(key), exists); }
	Real getReal(NameKeyType key, Bool *exists = nullptr) const { return get<DICT_REAL>(find(key), exists); }
	AsciiString getAsciiString(NameKeyType key, Bool *exists = nullptr) const { return get<DICT_ASCIISTRING>(find(key), exists); }
	UnicodeString getUnicodeString(NameKeyType key, Bool *exists = nullptr) const { return get<DICT_UNICODESTRING>(find(key), exists); }
	Bool getNthBool(Int n) const { return get<DICT_BOOL>(nth(n)); }
	Int getNthInt(Int n) const { return get<DICT_INT>(nth(n)); }
	Real getNthReal(Int n) const { return get<DICT_REAL>(nth(n)); }
	AsciiString getNthAsciiString(Int n) const { return get<DICT_ASCIISTRING>(nth(n)); }
	UnicodeString getNthUnicodeString(Int n) const { return get<DICT_UNICODESTRING>(nth(n)); }

	void setBool(NameKeyType key, Bool value) { set<DICT_BOOL>(key, value); }
	void setInt(NameKeyType key, Int value) { set<DICT_INT>(key, value); }
	void setReal(NameKeyType key, Real value) { set<DICT_REAL>(key, value); }
	void setAsciiString(NameKeyType key, const AsciiString &value) { set<DICT_ASCIISTRING>(key, value); }
	void setUnicodeString(NameKeyType key, const UnicodeString &value) { set<DICT_UNICODESTRING>(key, value); }

	Bool remove(NameKeyType key) ///< false when there was none
	{
		const Pair *p = find(key);
		if (!p) return false;
		const size_t n = p - m_pairs->data();
		std::vector<Pair> &pairs = own();
		pairs.erase(pairs.begin() + n);
		return true;
	}

private:
	using Value = std::variant<Bool, Int, Real, AsciiString, UnicodeString>;
	struct Pair { NameKeyType key; Value value; };
	std::shared_ptr<std::vector<Pair>> m_pairs;

	static bool before(const Pair &p, NameKeyType key) { return p.key < key; }
	static DataType type(const Pair *p) { return p ? (DataType)p->value.index() : DICT_NONE; }
	const Pair *nth(Int n) const { return n >= 0 && n < getPairCount() ? &(*m_pairs)[n] : nullptr; }
	const Pair *find(NameKeyType key) const
	{
		if (!m_pairs) return nullptr;
		const auto p = std::lower_bound(m_pairs->begin(), m_pairs->end(), key, before);
		return p != m_pairs->end() && p->key == key ? &*p : nullptr;
	}
	std::vector<Pair> &own() // shared with no other Dict
	{
		if (!m_pairs) m_pairs = std::make_shared<std::vector<Pair>>();
		else if (m_pairs.use_count() != 1) m_pairs = std::make_shared<std::vector<Pair>>(*m_pairs);
		return *m_pairs;
	}
	template<DataType T> static std::variant_alternative_t<(size_t)T, Value> get(const Pair *p, Bool *exists = nullptr)
	{
		const auto *value = p ? std::get_if<(size_t)T>(&p->value) : nullptr;
		if (exists) *exists = value != nullptr;
		return value ? *value : std::variant_alternative_t<(size_t)T, Value>();
	}
	template<DataType T, class V> void set(NameKeyType key, V value)
	{
		std::vector<Pair> &pairs = own();
		auto p = std::lower_bound(pairs.begin(), pairs.end(), key, before);
		if (p == pairs.end() || p->key != key) p = pairs.insert(p, Pair{key, {}});
		p->value.template emplace<(size_t)T>(std::move(value));
	}
};
