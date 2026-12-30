// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Common/Snapshot.h"
#include "Common/UnicodeString.h"

class Object;
class Player;
class SpecialPowerTemplate;
class UpgradeTemplate;

#define MAX_ADVICE_TIPS 1

struct AcademyAdviceInfo
{
	UnicodeString advice[MAX_ADVICE_TIPS];
	UnsignedInt numTips;
};

enum AcademyClassificationType : Int { ACT_NONE, ACT_UPGRADE_RADAR, ACT_SUPERPOWER, ACT_COUNT };
extern const char *const TheAcademyClassificationTypeNames[];

class AcademyStats : public Snapshot ///< what a player did in this match, for a piece of advice after it
{
public:
	void init(const Player *player);
	void update();

	void recordProduction(const Object *obj, const Object *constructor);
	void recordUpgrade(const UpgradeTemplate *upgrade, Bool granted);
	void recordSpecialPowerUsed(const SpecialPowerTemplate *power);
	void recordIncome();
	void recordBuildingCapture() { ++s.structuresCaptured; }
	void recordGeneralsPointsSpent(Int points) { s.generalsPointsSpent += points; }
	void recordBuildingGarrisoned() { ++s.structuresGarrisoned; }
	void recordDragSelection() { ++s.dragSelections; }
	void recordBattlePlanSelected() { s.choseBattlePlan = TRUE; }
	void recordUnitEnteredTunnelNetwork() { ++s.unitsEnteredTunnels; }
	void recordControlGroupsUsed() { ++s.controlGroupsUsed; }
	void recordClearedGarrisonedBuilding() { ++s.garrisonsCleared; }
	void recordVehicleDisguised() { ++s.vehiclesDisguised; }
	void recordFirestormCreated() { ++s.firestorms; }
	void recordGuardAbilityUsed() { ++s.guardOrders; }
	void recordSalvageCollected() { ++s.salvageCollected; }
	void recordDoubleClickAttackMoveOrderGiven() { ++s.doubleClickOrders; }
	void recordMineCleared() { ++s.minesCleared; }
	void recordVehicleSniped() { ++s.vehiclesSniped; } ///< counted by the neutral player, as are mines
	void recordMine() { ++s.mines; }

	Bool calculateAcademyAdvice(AcademyAdviceInfo *info); ///< FALSE: nothing to say

protected:
	void crc(Xfer *xfer) override {}
	void xfer(Xfer *xfer) override;
	void loadPostProcess() override {}

private:
	const Player *m_player;
	struct Counts
	{
		UnsignedInt nextUpdateFrame = 0;
		Bool firstUpdate = TRUE, unknownSide = FALSE, poorBeforeSupplyCenter = FALSE, researchedRadar = FALSE, hadPower = FALSE, hadStrategyCenter = FALSE, choseBattlePlan = FALSE, hadTunnels = FALSE,
			barracksIn5Minutes = FALSE, warFactoryIn10Minutes = FALSE, techIn15Minutes = FALSE;
		UnsignedInt supplyCentersBuilt = 0, supplyCenterCost = 1000, peonsBuilt = 0, structuresCaptured = 0, generalsPointsSpent = 0, specialPowersUsed = 0, structuresGarrisoned = 0, longestIdle = 0, lastUnitFrame = 0,
			dragSelections = 0, upgradesPurchased = 0, longestPowerOut = 0, powerOutFrame = 0, gatherersBuilt = 0, heroesBuilt = 0, unitsEnteredTunnels = 0, controlGroupsUsed = 0, secondaryIncomeUnits = 0, garrisonsCleared = 0,
			salvageCollected = 0, guardOrders = 0, doubleClickOrders = 0, lastIncomeFrame = 0, longestWithoutIncome = 0, mines = 0, minesCleared = 0, vehiclesRecovered = 0, vehiclesSniped = 0, disguisersBuilt = 0,
			vehiclesDisguised = 0, firestorms = 0;
	} s;
};
