// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"
#include "Common/GlobalData.h"
#include <algorithm>
#include <filesystem>
#include <string>
#include <type_traits>
#include "WW3D2/ww3d.h"
#include "WW3D2/texturefilter.h"
#define DEFINE_TIME_OF_DAY_NAMES
#define DEFINE_WEATHER_NAMES
#define DEFINE_BODYDAMAGETYPE_NAMES
#include "Common/AddonCompat.h"
#include "Common/crc.h"
#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/INI.h"
#include "Common/OptionPreferences.h"
#include "Common/Registry.h"
#include "Common/version.h"
#include "GameLogic/AI.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameClient/Display.h"
#include "GameNetwork/FirewallHelper.h"
#ifdef __APPLE__
#include <mach-o/dyld.h>
#elif !defined(_WIN32)
#include <unistd.h>
#endif

GlobalData *TheWritableGlobalData = nullptr;

namespace
{
/// How a value is read follows from what it is.
template<class T> constexpr INIFieldParseProc reader()
{
	if constexpr (std::is_same_v<T, Bool>) return INI::parseBool;
	else if constexpr (std::is_same_v<T, Int> || std::is_same_v<T, UnsignedInt>) return INI::parseInt;
	else if constexpr (std::is_same_v<T, UnsignedByte>) return INI::parseUnsignedByte;
	else if constexpr (std::is_same_v<T, AsciiString>) return INI::parseAsciiString;
	else if constexpr (std::is_same_v<T, Coord2D>) return INI::parseCoord2D;
	else if constexpr (std::is_same_v<T, Coord3D>) return INI::parseCoord3D;
	else if constexpr (std::is_same_v<T, SimulationFrameValue<UnsignedInt>>) return INI::parseDurationUnsignedInt;
	else { static_assert(std::is_same_v<T, Real>); return INI::parseReal; }
}
void ignore(INI *, void *, void *, const void *) {}

#define AT(name, parse, names, member) {name, parse, names, offsetof(GlobalData, member)}
#define F(name, member) AT(#name, reader<decltype(GlobalData::member)>(), nullptr, member)
#define PERCENT(name, member) AT(#name, INI::parsePercentToReal, nullptr, member)
#define UNUSED(name) {#name, ignore, nullptr, 0} // still written in the files of the game and of mods
#define WATER(n, i) \
	AT("VertexWaterAvailableMaps" n, INI::parseAsciiString, nullptr, m_vertexWaterAvailableMaps[i]), AT("VertexWaterHeightClampLow" n, INI::parseReal, nullptr, m_vertexWaterHeightClampLow[i]), \
	AT("VertexWaterHeightClampHi" n, INI::parseReal, nullptr, m_vertexWaterHeightClampHi[i]), AT("VertexWaterAngle" n, INI::parseAngleReal, nullptr, m_vertexWaterAngle[i]), \
	AT("VertexWaterXPosition" n, INI::parseReal, nullptr, m_vertexWaterXPosition[i]), AT("VertexWaterYPosition" n, INI::parseReal, nullptr, m_vertexWaterYPosition[i]), \
	AT("VertexWaterZPosition" n, INI::parseReal, nullptr, m_vertexWaterZPosition[i]), AT("VertexWaterXGridCells" n, INI::parseInt, nullptr, m_vertexWaterXGridCells[i]), \
	AT("VertexWaterYGridCells" n, INI::parseInt, nullptr, m_vertexWaterYGridCells[i]), AT("VertexWaterGridSize" n, INI::parseReal, nullptr, m_vertexWaterGridSize[i]), \
	AT("VertexWaterAttenuationA" n, INI::parseReal, nullptr, m_vertexWaterAttenuationA[i]), AT("VertexWaterAttenuationB" n, INI::parseReal, nullptr, m_vertexWaterAttenuationB[i]), \
	AT("VertexWaterAttenuationC" n, INI::parseReal, nullptr, m_vertexWaterAttenuationC[i]), AT("VertexWaterAttenuationRange" n, INI::parseReal, nullptr, m_vertexWaterAttenuationRange[i])
#define LIGHT(name, member, n) AT(name "Ambient" n, INI::parseRGBColor, nullptr, member.ambient), AT(name "Diffuse" n, INI::parseRGBColor, nullptr, member.diffuse), AT(name "LightPos" n, INI::parseCoord3D, nullptr, member.lightPos)
#define LIGHTS(name, time, n, i) LIGHT("TerrainLighting" name, m_terrainLighting[time][i], n), LIGHT("TerrainObjectsLighting" name, m_terrainObjectsLighting[time][i], n)
#define DAY(n, i) LIGHTS("Morning", TIME_OF_DAY_MORNING, n, i), LIGHTS("Afternoon", TIME_OF_DAY_AFTERNOON, n, i), LIGHTS("Evening", TIME_OF_DAY_EVENING, n, i), LIGHTS("Night", TIME_OF_DAY_NIGHT, n, i)

const FieldParse s_fields[] = {
	F(Windowed, m_windowed), F(XResolution, m_xResolution), F(YResolution, m_yResolution), F(MapName, m_mapName), F(MoveHintName, m_moveHintName), F(UseTrees, m_useTrees), F(UseFPSLimit, m_useFpsLimit),
	F(DumpAssetUsage, m_dumpAssetUsage), F(FramesPerSecondLimit, m_framesPerSecondLimit), F(SkirmishTickRate, m_skirmishTickRate), F(TickRate, m_skirmishTickRate), F(ChipsetType, m_chipSetType),
	F(UseCloudMap, m_useCloudMap), F(UseLightMap, m_useLightMap), F(AdjustCliffTextures, m_adjustCliffTextures), F(Use3WayTerrainBlends, m_use3WayTerrainBlends), F(DrawEntireTerrain, m_drawEntireTerrain),
	F(UseWaterPlane, m_useWaterPlane), F(DownwindAngle, m_downwindAngle), F(UseShadowVolumes, m_useShadowVolumes), F(UseShadowDecals, m_useShadowDecals), F(AdvancedLighting, m_advancedLighting),
	F(ExplosionDynamicLights, m_explosionDynamicLights), F(VehicleHeadlights, m_vehicleHeadlights), F(TextureReductionFactor, m_textureReductionFactor), F(UseBehindBuildingMarker, m_enableBehindBuildingMarkers),
	F(WaterPositionZ, m_waterPositionZ), F(WaterExtentX, m_waterExtentX), F(WaterExtentY, m_waterExtentY), F(FeatherWater, m_featherWater), F(ShowSoftWaterEdge, m_showSoftWaterEdge),
	WATER("1", 0), WATER("2", 1), WATER("3", 2), WATER("4", 3),
	F(SkyBoxPositionZ, m_skyBoxPositionZ), F(SkyBoxScale, m_skyBoxScale), F(DrawSkyBox, m_drawSkyBox), F(ViewportHeightScale, m_viewportHeightScale), F(CameraPitch, m_cameraPitch), F(CameraYaw, m_cameraYaw),
	F(CameraHeight, m_cameraHeight), F(MaxCameraHeight, m_maxCameraHeight), F(MinCameraHeight, m_minCameraHeight), F(TerrainDrawDistanceScale, m_terrainDrawDistanceScale),
	F(UnitDamagedThreshold, m_unitDamagedThresh), F(UnitReallyDamagedThreshold, m_unitReallyDamagedThresh), F(GroundStiffness, m_groundStiffness), F(StructureStiffness, m_structureStiffness),
	AT("Gravity", INI::parseAccelerationReal, nullptr, m_gravity), PERCENT(StealthFriendlyOpacity, m_stealthFriendlyOpacity), F(DefaultOcclusionDelay, m_defaultOcclusionDelay), F(PartitionCellSize, m_partitionCellSize),
	F(AmmoPipScaleFactor, m_ammoPipScaleFactor), F(AmmoPipWorldOffset, m_ammoPipWorldOffset), F(ContainerPipWorldOffset, m_containerPipWorldOffset), F(AmmoPipScreenOffset, m_ammoPipScreenOffset),
	F(ContainerPipScreenOffset, m_containerPipScreenOffset), F(HistoricDamageLimit, m_historicDamageLimit), F(MaxTerrainTracks, m_maxTerrainTracks), AT("TimeOfDay", INI::parseIndexList, TimeOfDayNames, m_timeOfDay),
	AT("Weather", INI::parseIndexList, WeatherNames, m_weather), F(MakeTrackMarks, m_makeTrackMarks), F(HideGarrisonFlags, m_hideGarrisonFlags), F(ForceModelsToFollowTimeOfDay, m_forceModelsToFollowTimeOfDay),
	F(ForceModelsToFollowWeather, m_forceModelsToFollowWeather), F(LevelGainAnimationName, m_levelGainAnimationName), F(LevelGainAnimationTime, m_levelGainAnimationDisplayTimeInSeconds),
	F(LevelGainAnimationZRise, m_levelGainAnimationZRisePerSecond), F(GetHealedAnimationName, m_getHealedAnimationName), F(GetHealedAnimationTime, m_getHealedAnimationDisplayTimeInSeconds),
	F(GetHealedAnimationZRise, m_getHealedAnimationZRisePerSecond), F(NumberGlobalLights, m_numGlobalLights),
	DAY("", 0), DAY("2", 1), DAY("3", 2),
	AT("InfantryLightMorningScale", INI::parseReal, nullptr, m_infantryLightScale[TIME_OF_DAY_MORNING]), AT("InfantryLightAfternoonScale", INI::parseReal, nullptr, m_infantryLightScale[TIME_OF_DAY_AFTERNOON]),
	AT("InfantryLightEveningScale", INI::parseReal, nullptr, m_infantryLightScale[TIME_OF_DAY_EVENING]), AT("InfantryLightNightScale", INI::parseReal, nullptr, m_infantryLightScale[TIME_OF_DAY_NIGHT]),
	F(MaxTranslucentObjects, m_maxVisibleTranslucentObjects), F(OccludedColorLuminanceScale, m_occludedLuminanceScale), F(MaxRoadSegments, m_maxRoadSegments), F(MaxRoadVertex, m_maxRoadVertex), F(MaxRoadIndex, m_maxRoadIndex),
	F(MaxRoadTypes, m_maxRoadTypes), F(ValuePerSupplyBox, m_baseValuePerSupplyBox), F(AudioOn, m_audioOn), F(MusicOn, m_musicOn), F(SoundsOn, m_soundsOn), F(Sounds3DOn, m_sounds3DOn), F(SpeechOn, m_speechOn),
	F(DisableCameraMovements, m_disableCameraMovement), AT("DebugAI", INI::parseBool, nullptr, m_debugAI), F(ShowClientPhysics, m_showClientPhysics), F(ShowTerrainNormals, m_showTerrainNormals),
	F(ShowObjectHealth, m_showObjectHealth), F(ParticleScale, m_particleScale),
	F(AutoFireParticleSmallPrefix, m_autoFireParticleSmallPrefix), F(AutoFireParticleSmallSystem, m_autoFireParticleSmallSystem), F(AutoFireParticleSmallMax, m_autoFireParticleSmallMax),
	F(AutoFireParticleMediumPrefix, m_autoFireParticleMediumPrefix), F(AutoFireParticleMediumSystem, m_autoFireParticleMediumSystem), F(AutoFireParticleMediumMax, m_autoFireParticleMediumMax),
	F(AutoFireParticleLargePrefix, m_autoFireParticleLargePrefix), F(AutoFireParticleLargeSystem, m_autoFireParticleLargeSystem), F(AutoFireParticleLargeMax, m_autoFireParticleLargeMax),
	F(AutoSmokeParticleSmallPrefix, m_autoSmokeParticleSmallPrefix), F(AutoSmokeParticleSmallSystem, m_autoSmokeParticleSmallSystem), F(AutoSmokeParticleSmallMax, m_autoSmokeParticleSmallMax),
	F(AutoSmokeParticleMediumPrefix, m_autoSmokeParticleMediumPrefix), F(AutoSmokeParticleMediumSystem, m_autoSmokeParticleMediumSystem), F(AutoSmokeParticleMediumMax, m_autoSmokeParticleMediumMax),
	F(AutoSmokeParticleLargePrefix, m_autoSmokeParticleLargePrefix), F(AutoSmokeParticleLargeSystem, m_autoSmokeParticleLargeSystem), F(AutoSmokeParticleLargeMax, m_autoSmokeParticleLargeMax),
	F(AutoAflameParticlePrefix, m_autoAflameParticlePrefix), F(AutoAflameParticleSystem, m_autoAflameParticleSystem), F(AutoAflameParticleMax, m_autoAflameParticleMax),
	F(MinDistFromEdgeOfMapForBuild, m_MinDistFromEdgeOfMapForBuild), F(SupplyBuildBorder, m_SupplyBuildBorder), F(AllowedHeightVariationForBuilding, m_allowedHeightVariationForBuilding),
	F(MinLowEnergyProductionSpeed, m_MinLowEnergyProductionSpeed), F(MaxLowEnergyProductionSpeed, m_MaxLowEnergyProductionSpeed), F(LowEnergyPenaltyModifier, m_LowEnergyPenaltyModifier), F(MultipleFactory, m_MultipleFactory),
	F(StandardMinefieldDensity, m_standardMinefieldDensity), F(StandardMinefieldDistance, m_standardMinefieldDistance), F(MaxLineBuildObjects, m_maxLineBuildObjects), F(MaxTunnelCapacity, m_maxTunnelCapacity),
	F(MaxParticleCount, m_maxParticleCount), F(MaxFieldParticleCount, m_maxFieldParticleCount), F(HorizontalScrollSpeedFactor, m_horizontalScrollSpeedFactor), F(VerticalScrollSpeedFactor, m_verticalScrollSpeedFactor),
	F(ScrollAmountCutoff, m_scrollAmountCutoff), F(CameraAdjustSpeed, m_cameraAdjustSpeed), F(EnforceMaxCameraHeight, m_enforceMaxCameraHeight), F(KeyboardScrollSpeedFactor, m_keyboardScrollFactor),
	F(MouseScrollSpeedFactor, m_mouseScrollFactor), F(WheelZoomStepCount, m_wheelZoomStepCount), F(KeyboardDefaultScrollSpeedFactor, m_keyboardDefaultScrollFactor), F(KeyboardCameraRotateSpeed, m_keyboardCameraRotateSpeed),
	AT("MovementPenaltyDamageState", INI::parseIndexList, TheBodyDamageTypeNames, m_movementPenaltyDamageState),
	PERCENT(HealthBonus_Veteran, m_healthBonus[LEVEL_VETERAN]), PERCENT(HealthBonus_Elite, m_healthBonus[LEVEL_ELITE]), PERCENT(HealthBonus_Heroic, m_healthBonus[LEVEL_HEROIC]),
	PERCENT(HumanSoloPlayerHealthBonus_Easy, m_soloPlayerHealthBonusForDifficulty[PLAYER_HUMAN][DIFFICULTY_EASY]), PERCENT(HumanSoloPlayerHealthBonus_Normal, m_soloPlayerHealthBonusForDifficulty[PLAYER_HUMAN][DIFFICULTY_NORMAL]),
	PERCENT(HumanSoloPlayerHealthBonus_Hard, m_soloPlayerHealthBonusForDifficulty[PLAYER_HUMAN][DIFFICULTY_HARD]), PERCENT(AISoloPlayerHealthBonus_Easy, m_soloPlayerHealthBonusForDifficulty[PLAYER_COMPUTER][DIFFICULTY_EASY]),
	PERCENT(AISoloPlayerHealthBonus_Normal, m_soloPlayerHealthBonusForDifficulty[PLAYER_COMPUTER][DIFFICULTY_NORMAL]), PERCENT(AISoloPlayerHealthBonus_Hard, m_soloPlayerHealthBonusForDifficulty[PLAYER_COMPUTER][DIFFICULTY_HARD]),
	AT("WeaponBonus", WeaponBonusSet::parseWeaponBonusSetPtr, nullptr, m_weaponBonusSet), F(DefaultStructureRubbleHeight, m_defaultStructureRubbleHeight), F(ShellMapName, m_shellMapName), F(ShellMapOn, m_shellMapOn),
	F(PlayIntro, m_playIntro), F(FirewallBehavior, m_firewallBehavior), F(FirewallPortOverride, m_firewallPortOverride), F(FirewallPortAllocationDelta, m_firewallPortAllocationDelta),
	F(SelectionFlashSaturationFactor, m_selectionFlashSaturationFactor), F(SelectionFlashHouseColor, m_selectionFlashHouseColor), F(GroupMoveClickToGatherAreaFactor, m_groupMoveClickToGatherFactor),
	F(ShakeSubtleIntensity, m_shakeSubtleIntensity), F(ShakeNormalIntensity, m_shakeNormalIntensity), F(ShakeStrongIntensity, m_shakeStrongIntensity), F(ShakeSevereIntensity, m_shakeSevereIntensity),
	F(ShakeCineExtremeIntensity, m_shakeCineExtremeIntensity), F(ShakeCineInsaneIntensity, m_shakeCineInsaneIntensity), F(MaxShakeIntensity, m_maxShakeIntensity), F(MaxShakeRange, m_maxShakeRange),
	PERCENT(SellPercentage, m_sellPercentage), PERCENT(BaseRegenHealthPercentPerSecond, m_baseRegenHealthPercentPerSecond), F(BaseRegenDelay, m_baseRegenDelay), F(SpecialPowerViewObject, m_specialPowerViewObjectName),
	F(ObjectPlacementOpacity, m_objectPlacementOpacity), F(ObjectPlacementShadows, m_objectPlacementShadows), AT("StandardPublicBone", INI::parseAsciiStringVectorAppend, nullptr, m_standardPublicBones),
	F(ShowMetrics, m_showMetrics), AT("DefaultStartingCash", Money::parseMoneyAmount, nullptr, m_defaultStartingCash), F(ClearAlpha, m_clearAlpha), F(FogAlpha, m_fogAlpha), F(ShroudAlpha, m_shroudAlpha),
	AT("HotKeyTextColor", INI::parseColorInt, nullptr, m_hotKeyTextColor), F(PowerBarBase, m_powerBarBase), F(PowerBarIntervals, m_powerBarIntervals), F(PowerBarYellowRange, m_powerBarYellowRange),
	F(UnlookPersistDuration, m_unlookPersistDuration), F(PlayStats, m_playStats),
	UNUSED(CheckForUpdates), UNUSED(MaxShellScreens), UNUSED(BilinearTerrainTex), UNUSED(TrilinearTerrainTex), UNUSED(MultiPassTerrain), UNUSED(StretchTerrain), UNUSED(UseHalfHeightMap), UNUSED(TerrainLOD),
	UNUSED(TerrainLODTargetTimeMS), UNUSED(RightMouseAlwaysScrolls), UNUSED(UseCloudPlane), UNUSED(UseShadowVolumesForSkins), UNUSED(ShadowsForProjectiles), UNUSED(ShadowsForProps), UNUSED(AdvancedShadows),
	UNUSED(ExtendedShadowFrustumCulling), UNUSED(NaturalSunElevation), UNUSED(BridgeShadows), UNUSED(WaterReflections), UNUSED(EnablePostProcessing), UNUSED(PostProcessBloom), UNUSED(PostProcessHDR),
	UNUSED(PostProcessFXAA), UNUSED(ShowFPS), UNUSED(WaterPositionX), UNUSED(WaterPositionY), UNUSED(WaterType), UNUSED(TerrainHeightAtEdgeOfMap), UNUSED(ContainerPipScaleFactor), UNUSED(VideoOn),
	UNUSED(DebugAIObstacles), UNUSED(BuildSpeed), UNUSED(RefundPercent), UNUSED(CommandCenterHealRange), UNUSED(CommandCenterHealAmount), UNUSED(FixedSeed), UNUSED(GroupSelectMinSelectSize),
	UNUSED(GroupSelectVolumeBase), UNUSED(GroupSelectVolumeIncrement), UNUSED(MaxUnitSelectSounds), UNUSED(CameraAudibleRadius), UNUSED(ShroudColor), UNUSED(NetworkFPSHistoryLength),
	UNUSED(NetworkLatencyHistoryLength), UNUSED(NetworkRunAheadMetricsTime), UNUSED(NetworkCushionHistoryLength), UNUSED(NetworkRunAheadSlack), UNUSED(NetworkKeepAliveDelay), UNUSED(NetworkDisconnectTime),
	UNUSED(NetworkPlayerTimeoutTime), UNUSED(NetworkDisconnectScreenNotifyTime),
	{nullptr, nullptr, nullptr, 0}};
#undef AT
#undef F
#undef PERCENT
#undef UNUSED
#undef WATER
#undef LIGHT
#undef LIGHTS
#undef DAY

void addFile(CRC &sum, const char *path, Int blocks)
{
	File *file = TheFileSystem->openFile(path, File::READ | File::BINARY);
	if (!file) return;
	static unsigned char block[65536];
	for (Int size; blocks > 0 && (size = file->read(block, sizeof block)) > 0; --blocks) sum.computeCRC(block, size);
	file->close();
}

/// The number of this program. The scripts of the computer players count too: with others the match would differ.
UnsignedInt sumOfProgram()
{
	CRC sum;
	char path[_MAX_PATH] = "";
#ifdef _WIN32
	GetModuleFileName(nullptr, path, sizeof path);
#elif defined(__APPLE__)
	uint32_t size = sizeof path;
	if (_NSGetExecutablePath(path, &size) != 0) path[0] = 0;
#endif
	if (path[0]) addFile(sum, path, 1001); // not on Linux: 180 MB would be read at every start
	if (TheVersion) { UnsignedInt version = TheVersion->getVersionNumber(); sum.computeCRC(&version, sizeof version); }
	for (const char *scripts : {"Data\\Scripts\\SkirmishScripts.scb", "Data\\Scripts\\MultiplayerScripts.scb"}) addFile(sum, scripts, INT_MAX);
	return sum.get();
}

/// Where the player's options, maps, saved games and replays are. ZHE_USER_DATA names another place, for tests.
AsciiString folderOfUser()
{
	const auto variable = [](const char *name) { const char *v = getenv(name); return std::string(v ? v : ""); };
	std::string folder = variable("ZHE_USER_DATA");
#ifdef _WIN32
	if (!folder.empty()) std::replace(folder.begin(), folder.end(), '/', '\\'); // paths of maps are compared with this one letter by letter
	else
	{
		AsciiString documents;
		PWSTR path = nullptr;
		if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, &path)) && path) documents.translate(path); // also where OneDrive has moved them
		CoTaskMemFree(path);
		if (documents.isEmpty()) return documents;
		AsciiString name;
		if (!GetStringFromRegistry("", "UserDataLeafName", name)) name = "Command and Conquer Generals Zero Hour Data";
		folder = documents.str();
		if (folder.back() != '\\') folder += '\\';
		folder += name.str();
	}
	while (!folder.empty() && folder.back() == '\\') folder.pop_back();
	return (folder + '\\').c_str();
#else
	if (folder.empty())
	{
#ifdef __APPLE__
		if (variable("HOME").empty()) return "./";
		folder = variable("HOME") + "/Library/Application Support";
#else
		folder = !variable("XDG_DATA_HOME").empty() ? variable("XDG_DATA_HOME") : !variable("HOME").empty() ? variable("HOME") + "/.local/share" : ".";
#endif
		folder += "/GeneralsX/GeneralsZH";
		std::error_code failed;
		std::filesystem::create_directories(folder, failed);
	}
	return (folder.back() == '/' ? folder : folder + '/').c_str();
#endif
}
}

GlobalData::GlobalData()
{
	m_antiAliasLevel = WW3D::MultiSampleModeEnum::MULTISAMPLE_MODE_NONE;
	m_textureFilteringMode = TextureFilterClass::TextureFilterMode::TEXTURE_FILTER_BILINEAR;
	m_textureAnisotropyLevel = TextureFilterClass::AnisotropicFilterMode::TEXTURE_FILTER_ANISOTROPIC_2X;
	m_jpegQuality = DEFAULT_JPEG_QUALITY;
	m_preloadAssets = getenv("ZHE_NO_PRELOAD") == nullptr;
	m_defaultOcclusionDelay = LOGICFRAMES_PER_SECOND * 3;
	m_unlookPersistDuration = LOGICFRAMES_PER_SECOND;
	m_gravity = logicAccelerationFromBaseAcceleration(-1.0f);
	std::fill(m_infantryLightScale + TIME_OF_DAY_FIRST, std::end(m_infantryLightScale), 1.5f);
	std::fill(std::begin(m_healthBonus), std::end(m_healthBonus), 1.0f);
	for (auto &player : m_soloPlayerHealthBonusForDifficulty) std::fill(std::begin(player), std::end(player), 1.0f);
	m_weaponBonusSet = newInstance(WeaponBonusSet);
	m_movementPenaltyDamageState = BODY_REALLYDAMAGED;
	m_doubleClickTimeMS = GetDoubleClickTime();
	m_hotKeyTextColor = GameMakeColor(255, 255, 0, 255);
	m_firewallBehavior = FirewallHelperClass::FIREWALL_TYPE_UNKNOWN;
	setTimeOfDay(m_timeOfDay);
	m_userDataDir = folderOfUser();
	CreateDirectory(m_userDataDir.str(), nullptr);
}

GlobalData::~GlobalData()
{
	deleteInstance(m_weaponBonusSet);
	if (TheWritableGlobalData == this) TheWritableGlobalData = m_next;
}

void GlobalData::init() { m_exeCRC = sumOfProgram(); }

void GlobalData::reset()
{
	while (TheWritableGlobalData->m_next) delete TheWritableGlobalData; // maybe this very one: nothing of it is used after
}

void GlobalData::newOverride()
{
	GlobalData *copy = NEW GlobalData;
	WeaponBonusSet *bonuses = copy->m_weaponBonusSet; // each has its own: what a map sets ends with it
	*copy = *TheWritableGlobalData;
	*bonuses = *copy->m_weaponBonusSet;
	copy->m_weaponBonusSet = bonuses;
	copy->m_next = TheWritableGlobalData;
	TheWritableGlobalData = copy;
}

Bool GlobalData::setTimeOfDay(TimeOfDay time)
{
	if (time >= TIME_OF_DAY_COUNT || time < TIME_OF_DAY_FIRST) return FALSE;
	m_timeOfDay = time;
	for (Int i = 0; i < MAX_GLOBAL_LIGHTS; ++i)
	{
		const TerrainLighting &light = m_terrainLighting[time][i];
		m_terrainAmbient[i] = light.ambient;
		m_terrainDiffuse[i] = light.diffuse;
		m_terrainLightPos[i] = light.lightPos;
	}
	return TRUE;
}

void GlobalData::parseGameDataDefinition(INI *ini)
{
	const Bool isMap = ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES;
	if (!TheWritableGlobalData) TheWritableGlobalData = NEW GlobalData;
	else if (isMap) TheWritableGlobalData->newOverride();
	ini->initFromINI(TheWritableGlobalData, s_fields);
	TheWritableGlobalData->takeOptions(isMap);
}

/// What the player has chosen counts more than the files.
void GlobalData::takeOptions(Bool isMap)
{
	OptionPreferences o;
	const auto chosen = [&o](const char *name) { return o.find(name) != o.end(); };
	const auto within = [](Real value, Real low, Real high) { return isFinite(value) ? std::clamp(value, low, high) : low; };

	o.getResolution(&m_xResolution, &m_yResolution);
	m_antiAliasLevel = o.getAntiAliasing();
	m_textureFilteringMode = o.getTextureFilterMode();
	m_textureAnisotropyLevel = o.getTextureAnisotropyLevel();
	m_jpegQuality = o.getJpegQuality();
	const Int gamma = o.getGammaValue(); // 0 to 100, 50 changes nothing
	if (gamma <= 0) m_displayGamma = 0.6f;
	else if (gamma < 50) m_displayGamma = 1.0f - (0.4f) * (Real)(50 - gamma) / 50.0f;
	else if (gamma > 50) m_displayGamma = 1.0f + (1.0f) * (Real)(gamma - 50) / 50.0f;
	m_advancedLighting = o.getAdvancedLighting(m_advancedLighting);
	m_explosionDynamicLights = o.getExplosionDynamicLights(m_explosionDynamicLights);
	m_vehicleHeadlights = o.getVehicleHeadlights(m_vehicleHeadlights);

	m_useAlternateMouse = o.getAlternateMouseModeEnabled();
	m_useRightMouseScrollWithAlternateMouse = o.getRightMouseScrollWithAlternateMouseEnabled();
	m_useCommandDragScroll = o.getCommandDragScrollEnabled();
	m_clientRetaliationModeEnabled = o.getRetaliationModeEnabled();
	m_doubleClickAttackMove = o.getDoubleClickAttackMoveEnabled();
	m_keyboardScrollFactor = o.getScrollFactor();
	m_drawScrollAnchor = o.getDrawScrollAnchor();
	m_moveScrollAnchor = o.getMoveScrollAnchor();

	m_ultrawideHorPlus = o.getUltrawideHorPlusEnabled();
	m_ultrawideMaxHorizontalFOV = o.getUltrawideMaxHorizontalFOV();
	if (!isMap) m_ultrawideUI = o.getUltrawideUIEnabled(); // not while there are menus, they were laid out with the other value
	if (chosen("MaxCameraHeight")) m_maxCameraHeight = within(o.getMaxCameraHeight(), 100.0f, 1000.0f);
	if (chosen("TerrainDrawDistanceScale")) m_terrainDrawDistanceScale = within(o.getTerrainDrawDistanceScale(), 1.0f, 2.0f);
	if (chosen("WheelZoomStepCount")) m_wheelZoomStepCount = o.getWheelZoomStepCount();
	m_wheelZoomStepCount = std::clamp(m_wheelZoomStepCount, 1, 20);

	m_networkLatencyFontSize = o.getNetworkLatencyFontSize();
	m_renderFpsFontSize = o.getRenderFpsFontSize();
	m_systemTimeFontSize = o.getSystemTimeFontSize();
	m_gameTimeFontSize = o.getGameTimeFontSize();
	m_playerInfoListFontSize = o.getPlayerInfoListFontSize();
	m_showMoneyPerMinute = o.getShowMoneyPerMinute();
	m_gameWindowTransitionSpeedMultiplier = o.getGameWindowTransitionSpeedMultiplier();

	m_defaultIP = o.getLANIPAddress();
	m_firewallBehavior = o.getFirewallBehavior();
	m_firewallPortAllocationDelta = o.getFirewallPortAllocationDelta();
	m_firewallPortOverride = o.getFirewallPortOverride();
	m_skirmishTickRate = o.getSkirmishTickRate();
	m_saveCameraInReplay = o.saveCameraInReplays();
	m_useCameraInReplay = o.useCameraInReplays();
	m_enablePlayerObserver = o.getPlayerObserverEnabled();
}

void GlobalData::parseCustomDefinition()
{
	if (addon::HasFullviewportDat()) m_viewportHeightScale = 1.0f; // Control Bar Pro
}
