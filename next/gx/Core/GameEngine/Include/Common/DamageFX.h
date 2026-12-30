// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <unordered_map>
#include "Common/GameCommon.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SimulationValue.h"
#include "Common/STLTypedefs.h"
#include "GameLogic/Damage.h"

class FXList;
class INI;
typedef const FXList *ConstFXListPtr;

class DamageFX ///< what is seen and heard when something is hit, for each kind of damage and each rank of the attacker. Shared by many units
{
public:
	void doDamageFX(DamageType t, Real amount, const Object *source, const Object *victim) const; ///< both may be null
	UnsignedInt getDamageFXThrottleTime(DamageType t, const Object *source) const { return of(t, source).throttle; } ///< steps until the next one
	const FieldParse *getFieldParse() const;

private:
	struct Effect
	{
		Real amountForMajor = 0.0f; ///< from this much damage on the major one
		ConstFXListPtr major = nullptr, minor = nullptr;
		SimulationFrameValue<UnsignedInt> throttle{};
	};

	const Effect &of(DamageType t, const Object *source) const;
	template<class Read> static void parse(INI *ini, void *instance, const void *ranks, Read read);

	Effect m_effects[DAMAGE_NUM_TYPES][LEVEL_COUNT];
};

class DamageFXStore : public SubsystemInterface
{
public:
	void init() override {}
	void reset() override {}
	void update() override {}

	const DamageFX *findDamageFX(NameKeyType key) const { const auto it = m_all.find(key); return it == m_all.end() ? nullptr : &it->second; }
	const DamageFX *findDamageFX(const char *name) const { return findDamageFX(TheNameKeyGenerator->nameToKey(name)); }
	static void parseDamageFXDefinition(INI *ini);

private:
	std::unordered_map<NameKeyType, DamageFX> m_all;
};

extern DamageFXStore *TheDamageFXStore;
