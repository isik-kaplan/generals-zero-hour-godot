// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"
#include "Common/AcademyStats.h"
#include "Common/Energy.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/SpecialPower.h"
#include "Common/Upgrade.h"
#include "Common/Xfer.h"
#include "GameClient/GameText.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"
#include <algorithm>
#include <initializer_list>
#include <vector>

const char *const TheAcademyClassificationTypeNames[] = {"ACT_NONE", "ACT_UPGRADE_RADAR", "ACT_SUPERPOWER", nullptr};
static_assert(ARRAY_SIZE(TheAcademyClassificationTypeNames) == ACT_COUNT + 1);

static Bool isOf(const Player *player, const char *side) { const PlayerTemplate *t = player->getPlayerTemplate(); return t && t->getBaseSide().compareNoCase(side) == 0; }

void AcademyStats::init(const Player *player)
{
	s = Counts();
	if (!TheGameLogic) return; // the first players are made before it
	m_player = player;
	s.nextUpdateFrame = TheGameLogic->getFrame() + LOGICFRAMES_PER_SECOND;
	s.unknownSide = !isOf(player, "USA") && !isOf(player, "China") && !isOf(player, "GLA");
}

void AcademyStats::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (s.unknownSide || s.nextUpdateFrame < now) return;
	s.nextUpdateFrame = now + LOGICFRAMES_PER_SECOND;
	if (s.firstUpdate) m_player->iterateObjects([](Object *obj, void *me) { ((AcademyStats *)me)->recordProduction(obj, nullptr); }, this); // what the match starts with
	s.firstUpdate = FALSE;

	if (!s.supplyCentersBuilt && m_player->getMoney()->countMoney() < s.supplyCenterCost) s.poorBeforeSupplyCenter = TRUE;

	const Bool power = m_player->getEnergy()->hasSufficientPower();
	if (power == s.hadPower) return;
	if (power) s.longestPowerOut = std::max(s.longestPowerOut, now - s.powerOutFrame);
	else s.powerOutFrame = now;
	s.hadPower = power;
}

void AcademyStats::recordProduction(const Object *obj, const Object *constructor)
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const auto is = [obj](std::initializer_list<KindOfType> kinds) { return std::any_of(kinds.begin(), kinds.end(), [obj](KindOfType k) { return obj->isKindOf(k); }); };
	const auto within = [now](Int minutes) { return now <= (UnsignedInt)(minutes * 60 * LOGICFRAMES_PER_SECOND); };

	if (is({KINDOF_FS_SUPPLY_CENTER})) ++s.supplyCentersBuilt;
	if (is({KINDOF_DOZER})) ++s.peonsBuilt;
	if (is({KINDOF_INFANTRY, KINDOF_VEHICLE}) && !is({KINDOF_DOZER, KINDOF_HARVESTER})) { s.longestIdle = std::max(s.longestIdle, now - s.lastUnitFrame); s.lastUnitFrame = now; }
	if (is({KINDOF_HARVESTER})) ++s.gatherersBuilt;
	if (is({KINDOF_HERO})) ++s.heroesBuilt;
	if (is({KINDOF_FS_STRATEGY_CENTER})) s.hadStrategyCenter = TRUE;
	if (obj->getContain() && obj->getContain()->isTunnelContain()) s.hadTunnels = TRUE;
	if (is({KINDOF_MONEY_HACKER, KINDOF_FS_BLACK_MARKET, KINDOF_FS_SUPPLY_DROPZONE})) ++s.secondaryIncomeUnits;
	if (is({KINDOF_FS_BARRACKS}) && within(5)) s.barracksIn5Minutes = TRUE;
	if (is({KINDOF_FS_WARFACTORY}) && within(10)) s.warFactoryIn10Minutes = TRUE;
	if (is({KINDOF_FS_ADVANCED_TECH}) && within(15)) s.techIn15Minutes = TRUE;
	if (is({KINDOF_DISGUISER})) ++s.disguisersBuilt;
}

void AcademyStats::recordUpgrade(const UpgradeTemplate *upgrade, Bool granted)
{
	if (upgrade->getAcademyClassificationType() == ACT_UPGRADE_RADAR) s.researchedRadar = TRUE;
	if (!granted) ++s.upgradesPurchased;
}

void AcademyStats::recordSpecialPowerUsed(const SpecialPowerTemplate *power)
{
	if (power->getAcademyClassificationType() == ACT_SUPERPOWER) ++s.specialPowersUsed;
}

void AcademyStats::recordIncome()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	s.longestWithoutIncome = std::max(s.longestWithoutIncome, s.lastIncomeFrame - now); // the wrong way round, as in the original: a huge number, so everyone may be told so
	s.lastIncomeFrame = now;
}

Bool AcademyStats::calculateAcademyAdvice(AcademyAdviceInfo *info)
{
	info->numTips = 0;
	if (s.unknownSide) return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame(), second = LOGICFRAMES_PER_SECOND;
	s.longestIdle = std::max(s.longestIdle, now - s.lastUnitFrame);
	if (!s.hadPower) s.longestPowerOut = std::max(s.longestPowerOut, now - s.powerOutFrame);
	s.longestWithoutIncome = std::max(s.longestWithoutIncome, s.lastIncomeFrame - now);

	const struct { int level; bool applies; const char *text; } all[] = {
		{1, (bool)s.poorBeforeSupplyCenter, "ACADEMY:BuildSupplyCenterEarlier"},
		{1, !s.researchedRadar, "ACADEMY:TryBuildingRadar"},
		{1, s.peonsBuilt < 2, "ACADEMY:BuildMorePeons"},
		{1, !s.structuresCaptured, "ACADEMY:TryCapturingStructures"},
		{1, !s.generalsPointsSpent, "ACADEMY:SpendGeneralsPoints"},
		{1, !s.specialPowersUsed, "ACADEMY:TryUsingSuperweapons"},
		{1, !s.structuresGarrisoned, "ACADEMY:TryGarrisoningAStructure"},
		{1, s.longestIdle > 300 * second || !s.lastUnitFrame, "ACADEMY:IdleBuildingUnits"},
		{1, !s.dragSelections, "ACADEMY:TryDragSelectingUnits"},
		{1, !s.upgradesPurchased, "ACADEMY:ResearchUpgrades"},
		{1, s.longestPowerOut > 600 * second, "ACADEMY:RanOutOfPower"},
		{1, !s.gatherersBuilt, "ACADEMY:BuildMoreGatherers"},
		{1, !s.heroesBuilt, "ACADEMY:BuildAHero"},
		{2, s.hadStrategyCenter && !s.choseBattlePlan, "ACADEMY:PickStrategyCenterPlan"},
		{2, s.hadTunnels && !s.unitsEnteredTunnels, "ACADEMY:UseTunnelNetwork"},
		{2, !s.controlGroupsUsed, "ACADEMY:UseControlGroups"},
		{2, !s.secondaryIncomeUnits, "ACADEMY:UseSecondaryIncomeMethods"},
		{2, !s.garrisonsCleared, "ACADEMY:ClearBuildings"},
		{2, isOf(m_player, "GLA") && !s.salvageCollected, "ACADEMY:PickUpSalvage"},
		{2, !s.guardOrders, "ACADEMY:UseGuardAbility"},
		{2, s.supplyCentersBuilt < 2, "ACADEMY:MultipleSupplyCenters"},
		{3, !TheGlobalData->m_useAlternateMouse, "ACADEMY:AlternateMouseInterface"},
		{3, !s.doubleClickOrders, "ACADEMY:DoubleClickAttackMoveGuard"},
		{3, !s.barracksIn5Minutes, "ACADEMY:BuildBarracksSooner"},
		{3, !s.warFactoryIn10Minutes, "ACADEMY:BuildWarFactorySooner"},
		{3, !s.techIn15Minutes, "ACADEMY:BuildTechStructureSooner"},
		{3, s.longestWithoutIncome > 120 * second || !s.lastIncomeFrame, "ACADEMY:NoIncome"},
		{3, ThePlayerList->getLocalPlayer()->getAcademyStats()->s.mines > 0 && !s.minesCleared, "ACADEMY:NoIncome"},
		{3, ThePlayerList->getNeutralPlayer()->getAcademyStats()->s.vehiclesSniped > 0 && !s.vehiclesRecovered, "ACADEMY:UnmannedVehicles"},
		{3, s.disguisersBuilt && !s.vehiclesDisguised, "ACADEMY:DisguisedUnits"},
		{3, isOf(m_player, "China") && !s.firestorms, "ACADEMY:Firestorm"},
	};
	for (int level = 1; level <= 3; ++level) // the simple things first
	{
		std::vector<const char *> fitting;
		for (const auto &a : all) if (a.level == level && a.applies) fitting.push_back(a.text);
		if (fitting.empty()) continue;
		info->advice[0] = L"\n\n";
		info->advice[0].concat(TheGameText->fetch(fitting[GameClientRandomValue(0, (Int)fitting.size() - 1)]));
		info->numTips = 1;
		return TRUE;
	}
	return FALSE;
}

static void io(Xfer *xfer, UnsignedInt &v) { xfer->xferUnsignedInt(&v); }
static void io(Xfer *xfer, Bool &v) { xfer->xferBool(&v); }
template<class... V> static void all(Xfer *xfer, V &...v) { (io(xfer, v), ...); }

void AcademyStats::xfer(Xfer *xfer)
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	all(xfer, s.nextUpdateFrame, s.firstUpdate, s.unknownSide, s.poorBeforeSupplyCenter, s.supplyCentersBuilt, s.supplyCenterCost, s.researchedRadar, s.peonsBuilt, s.structuresCaptured, s.generalsPointsSpent, s.specialPowersUsed,
		s.structuresGarrisoned, s.longestIdle, s.lastUnitFrame, s.dragSelections, s.upgradesPurchased, s.longestPowerOut, s.powerOutFrame, s.hadPower, s.gatherersBuilt, s.heroesBuilt, s.hadStrategyCenter, s.choseBattlePlan,
		s.unitsEnteredTunnels, s.hadTunnels, s.controlGroupsUsed, s.secondaryIncomeUnits, s.garrisonsCleared, s.salvageCollected, s.guardOrders, s.doubleClickOrders, s.barracksIn5Minutes, s.warFactoryIn10Minutes, s.techIn15Minutes,
		s.lastIncomeFrame, s.longestWithoutIncome, s.mines, s.minesCleared, s.vehiclesRecovered, s.vehiclesSniped, s.disguisersBuilt, s.vehiclesDisguised, s.firestorms);
}
