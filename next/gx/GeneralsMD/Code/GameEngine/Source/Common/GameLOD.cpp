// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"
#include "Common/GameLOD.h"
#include "Common/OptionPreferences.h"
#include "GameClient/GameClient.h"
#include "GameClient/TerrainVisual.h"
#define DEFINE_PARTICLE_SYSTEM_NAMES
#include "GameClient/ParticleSys.h"

GameLODManager *TheGameLODManager = nullptr;

static const char *const levelNames[] = {"Low", "Medium", "High", "VeryHigh", "Custom"};
static_assert(ARRAY_SIZE(levelNames) == STATIC_GAME_LOD_COUNT);

static Int indexOf(const AsciiString &name, Int count)
{
	for (Int i = 0; i < count; ++i) if (name.compareNoCase(levelNames[i]) == 0) return i;
	return -1; // unknown
}

Int GameLODManager::getStaticGameLODIndex(AsciiString name) { return indexOf(name, STATIC_GAME_LOD_COUNT); }
Int GameLODManager::getDynamicGameLODIndex(AsciiString name) { return indexOf(name, DYNAMIC_GAME_LOD_COUNT); }
const char *GameLODManager::getStaticGameLODLevelName(StaticGameLODLevel level) { return levelNames[level]; }

#define FIELD(NAME, READ, MEMBER) {NAME, INI::READ, nullptr, offsetof(StaticGameLODInfo, MEMBER)}
static const FieldParse staticFields[] = {
	FIELD("MinimumFPS", parseInt, m_unused), FIELD("MinimumProcessorFps", parseInt, m_unused),
	FIELD("SampleCount2D", parseInt, m_unused), FIELD("SampleCount3D", parseInt, m_unused), FIELD("StreamCount", parseInt, m_unused),
	FIELD("UseEmissiveNightMaterials", parseBool, m_unused),
	FIELD("MaxParticleCount", parseInt, m_maxParticleCount),
	FIELD("UseShadowVolumes", parseBool, m_useShadowVolumes), FIELD("UseShadowDecals", parseBool, m_useShadowDecals),
	FIELD("UseCloudMap", parseBool, m_useCloudMap), FIELD("UseLightMap", parseBool, m_useLightMap),
	FIELD("ShowSoftWaterEdge", parseBool, m_showSoftWaterEdge),
	FIELD("MaxTankTrackEdges", parseInt, m_maxTankTrackEdges), FIELD("MaxTankTrackOpaqueEdges", parseInt, m_maxTankTrackOpaqueEdges), FIELD("MaxTankTrackFadeDelay", parseInt, m_maxTankTrackFadeDelay),
	FIELD("UseBuildupScaffolds", parseBool, m_useBuildupScaffolds), FIELD("UseTreeSway", parseBool, m_useTreeSway), FIELD("UseHeatEffects", parseBool, m_useHeatEffects),
	FIELD("TextureReductionFactor", parseInt, m_textureReduction),
	{nullptr, nullptr, nullptr, 0}};
#undef FIELD

static const FieldParse dynamicFields[] = {
	{"MinimumFPS", INI::parseInt, nullptr, offsetof(DynamicGameLODInfo, m_unused)},
	{"ParticleSkipMask", INI::parseInt, nullptr, offsetof(DynamicGameLODInfo, m_particleSkipMask)},
	{"DebrisSkipMask", INI::parseInt, nullptr, offsetof(DynamicGameLODInfo, m_debrisSkipMask)},
	{"SlowDeathScale", INI::parseReal, nullptr, offsetof(DynamicGameLODInfo, m_slowDeathScale)},
	{"MinParticlePriority", INI::parseIndexList, ParticlePriorityNames, offsetof(DynamicGameLODInfo, m_minParticlePriority)},
	{"MinParticleSkipPriority", INI::parseIndexList, ParticlePriorityNames, offsetof(DynamicGameLODInfo, m_minParticleSkipPriority)},
	{nullptr, nullptr, nullptr, 0}};

void INI::parseStaticGameLODDefinition(INI *ini)
{
	const Int i = GameLODManager::getStaticGameLODIndex(ini->getNextToken());
	if (TheGameLODManager && i >= 0) ini->initFromINI(&TheGameLODManager->m_staticInfo[i], staticFields);
}

void INI::parseDynamicGameLODDefinition(INI *ini)
{
	const Int i = GameLODManager::getDynamicGameLODIndex(ini->getNextToken());
	if (TheGameLODManager && i >= 0) ini->initFromINI(&TheGameLODManager->m_dynamicInfo[i], dynamicFields);
}

void INI::parseStaticGameLODLevel(INI *ini, void *, void *store, const void *)
{
	const Int i = GameLODManager::getStaticGameLODIndex(ini->getNextToken());
	if (i < 0) throw INI_INVALID_DATA;
	*(StaticGameLODLevel *)store = (StaticGameLODLevel)i;
}

GameLODManager::GameLODManager()
{
	StaticGameLODInfo &best = m_staticInfo[STATIC_GAME_LOD_VERY_HIGH]; // the files of the game do not know this level
	best.m_maxParticleCount = 5000;
	best.m_maxTankTrackFadeDelay = 60000;
}

void GameLODManager::init()
{
	INI ini;
	ini.loadFileDirectory("Data\\INI\\GameLOD", INI_LOAD_OVERWRITE, nullptr);
	takeCustomFromGlobalData();

	OptionPreferences chosen;
	const StaticGameLODLevel level = (StaticGameLODLevel)chosen.getStaticGameDetail();
	if (level == STATIC_GAME_LOD_CUSTOM)
	{
		GlobalData &g = *TheWritableGlobalData;
		g.m_textureReductionFactor = chosen.getTextureReduction();
		g.m_useShadowVolumes = chosen.get3DShadowsEnabled();
		g.m_useShadowDecals = chosen.get2DShadowsEnabled();
		g.m_enableBehindBuildingMarkers = chosen.getBuildingOcclusionEnabled();
		g.m_maxParticleCount = chosen.getParticleCap();
		g.m_enableDynamicLOD = chosen.getDynamicLODEnabled();
		g.m_useFpsLimit = chosen.getFPSLimitEnabled();
		g.m_useLightMap = chosen.getLightmapEnabled();
		g.m_useCloudMap = chosen.getCloudShadowsEnabled();
		g.m_showSoftWaterEdge = chosen.getSmoothWaterEnabled();
		g.m_useHeatEffects = chosen.getUseHeatEffects();
		g.m_useDrawModuleLOD = chosen.getExtraAnimationsDisabled();
		g.m_useTreeSway = !g.m_useDrawModuleLOD;
		g.m_useTrees = chosen.getTreesEnabled();
	}
	setStaticLODLevel(level);
}

void GameLODManager::takeCustomFromGlobalData()
{
	const GlobalData &g = *TheGlobalData;
	StaticGameLODInfo &custom = m_staticInfo[STATIC_GAME_LOD_CUSTOM];
	custom.m_maxParticleCount = g.m_maxParticleCount;
	custom.m_useShadowVolumes = g.m_useShadowVolumes;
	custom.m_useShadowDecals = g.m_useShadowDecals;
	custom.m_useCloudMap = g.m_useCloudMap;
	custom.m_useLightMap = g.m_useLightMap;
	custom.m_showSoftWaterEdge = g.m_showSoftWaterEdge;
	custom.m_maxTankTrackEdges = g.m_maxTankTrackEdges;
	custom.m_maxTankTrackOpaqueEdges = g.m_maxTankTrackOpaqueEdges;
	custom.m_maxTankTrackFadeDelay = g.m_maxTankTrackFadeDelay;
	custom.m_useBuildupScaffolds = custom.m_useTreeSway = !g.m_useDrawModuleLOD;
	custom.m_useHeatEffects = g.m_useHeatEffects;
	custom.m_textureReduction = g.m_textureReductionFactor;
	custom.m_useFpsLimit = g.m_useFpsLimit;
	custom.m_enableDynamicLOD = g.m_enableDynamicLOD;
	custom.m_useTrees = g.m_useTrees;
}

Bool GameLODManager::setStaticLODLevel(StaticGameLODLevel level)
{
	if (!TheGlobalData->m_enableStaticLOD) { m_static = STATIC_GAME_LOD_CUSTOM; return FALSE; }
	if (level == STATIC_GAME_LOD_UNKNOWN || (level != STATIC_GAME_LOD_CUSTOM && level == m_static)) return FALSE; // custom: single settings may have changed

	const bool first = m_static == STATIC_GAME_LOD_UNKNOWN;
	const StaticGameLODInfo before = first ? StaticGameLODInfo() : m_staticInfo[m_static];
	if (level == STATIC_GAME_LOD_CUSTOM) takeCustomFromGlobalData();
	const StaticGameLODInfo &info = m_staticInfo[level];

	GlobalData &g = *TheWritableGlobalData;
	g.m_maxParticleCount = info.m_maxParticleCount;
	g.m_useShadowVolumes = info.m_useShadowVolumes;
	g.m_useShadowDecals = info.m_useShadowDecals;
	g.m_textureReductionFactor = info.m_textureReduction;
	if (TheGameClient && (first || info.m_useShadowVolumes != before.m_useShadowVolumes || info.m_useShadowDecals != before.m_useShadowDecals))
	{
		TheGameClient->releaseShadows();
		TheGameClient->allocateShadows();
	}
	g.m_useCloudMap = info.m_useCloudMap;
	g.m_useLightMap = info.m_useLightMap;
	g.m_showSoftWaterEdge = info.m_showSoftWaterEdge;
	if (TheTerrainVisual && (first || info.m_showSoftWaterEdge != before.m_showSoftWaterEdge)) TheTerrainVisual->setShoreLineDetail();
	g.m_maxTankTrackEdges = info.m_maxTankTrackEdges;
	g.m_maxTankTrackOpaqueEdges = info.m_maxTankTrackOpaqueEdges;
	g.m_maxTankTrackFadeDelay = info.m_maxTankTrackFadeDelay;
	g.m_useTreeSway = info.m_useTreeSway;
	g.m_useDrawModuleLOD = !info.m_useBuildupScaffolds;
	g.m_useHeatEffects = info.m_useHeatEffects;
	g.m_enableDynamicLOD = info.m_enableDynamicLOD;
	g.m_useFpsLimit = info.m_useFpsLimit;
	g.m_useTrees = level != STATIC_GAME_LOD_CUSTOM || info.m_useTrees;
	if (TheTerrainVisual) TheTerrainVisual->setTerrainTracksDetail();
	if (TheGameClient) TheGameClient->setTextureLOD(info.m_textureReduction);
	m_static = level;
	return TRUE;
}

Bool GameLODManager::setDynamicLODLevel(DynamicGameLODLevel level)
{
	if (level == DYNAMIC_GAME_LOD_UNKNOWN || level == m_dynamic) return FALSE;
	m_dynamic = level;
	m_now = m_dynamicInfo[level];
	m_particles = m_debris = 0;
	return TRUE;
}
