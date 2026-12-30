// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"
#include "Common/DamageFX.h"
#include "Common/INI.h"
#include "Common/MapUndo.h"
#include "GameClient/FXList.h"
#include "GameLogic/Object.h"

DamageFXStore *TheDamageFXStore = nullptr;

const DamageFX::Effect &DamageFX::of(DamageType t, const Object *source) const { return m_effects[t][source ? source->getVeterancyLevel() : LEVEL_REGULAR]; }

void DamageFX::doDamageFX(DamageType t, Real amount, const Object *source, const Object *victim) const
{
	const Effect &e = of(t, source);
	FXList::doFXObj(amount == 0.0f ? nullptr : amount >= e.amountForMajor ? e.major : e.minor, victim, source); // nothing for no damage: some weapons only pretend
}

/// [rank] kind-of-damage value, where Default is every kind
template<class Read> void DamageFX::parse(INI *ini, void *instance, const void *ranks, Read read)
{
	Int rank = LEVEL_FIRST, lastRank = LEVEL_LAST, kind = 0, lastKind = DAMAGE_NUM_TYPES - 1;
	if (ranks) rank = lastRank = INI::scanIndexList(ini->getNextToken(), (ConstCharPtrArray)ranks);
	const char *name = ini->getNextToken();
	if (stricmp(name, "Default") != 0) kind = lastKind = INI::scanIndexList(name, DamageTypeFlags::getBitNames());
	Effect value;
	const auto field = read(value);
	for (; kind <= lastKind; ++kind)
		for (Int r = rank; r <= lastRank; ++r) ((DamageFX *)instance)->m_effects[kind][r].*field = value.*field;
}

const FieldParse *DamageFX::getFieldParse() const
{
	constexpr INIFieldParseProc amount = [](INI *ini, void *me, void *, const void *ranks) { parse(ini, me, ranks, [ini](Effect &e) { e.amountForMajor = INI::scanReal(ini->getNextToken()); return &Effect::amountForMajor; }); };
	constexpr INIFieldParseProc major = [](INI *ini, void *me, void *, const void *ranks) { parse(ini, me, ranks, [ini](Effect &e) { INI::parseFXList(ini, nullptr, &e.major, nullptr); return &Effect::major; }); };
	constexpr INIFieldParseProc minor = [](INI *ini, void *me, void *, const void *ranks) { parse(ini, me, ranks, [ini](Effect &e) { INI::parseFXList(ini, nullptr, &e.minor, nullptr); return &Effect::minor; }); };
	constexpr INIFieldParseProc time = [](INI *ini, void *me, void *, const void *ranks) { parse(ini, me, ranks, [ini](Effect &e) { e.throttle.setMilliseconds((Real)INI::scanUnsignedInt(ini->getNextToken())); return &Effect::throttle; }); };
	static const FieldParse fields[] = {
		{"AmountForMajorFX", amount, nullptr, 0}, {"MajorFX", major, nullptr, 0}, {"MinorFX", minor, nullptr, 0}, {"ThrottleTime", time, nullptr, 0},
		{"VeterancyAmountForMajorFX", amount, TheVeterancyNames, 0}, {"VeterancyMajorFX", major, TheVeterancyNames, 0}, {"VeterancyMinorFX", minor, TheVeterancyNames, 0}, {"VeterancyThrottleTime", time, TheVeterancyNames, 0},
		{nullptr, nullptr, nullptr, 0}};
	return fields;
}

void DamageFXStore::parseDamageFXDefinition(INI *ini)
{
	const NameKeyType key = TheNameKeyGenerator->nameToKey(ini->getNextToken());
	if (ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES) MapUndo::entry(TheDamageFXStore->m_all, key);
	DamageFX &fx = TheDamageFXStore->m_all[key];
	fx = DamageFX();
	ini->initFromINI(&fx, fx.getFieldParse());
}
