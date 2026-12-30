// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: the settings of the whole game: what GameData.ini says, over it the player's options and the command line.
// Loading a map with a GameData.ini of its own makes a copy with the changes, which ends with the match.
#pragma once
#include <vector>
#include "Common/AsciiString.h"
#include "Common/GameCommon.h"
#include "Common/GameMemory.h"
#include "Common/GameType.h"
#include "Common/Money.h"
#include "Common/SimulationValue.h"
#include "Common/STLTypedefs.h"
#include "Common/SubsystemInterface.h"
#include "GameClient/Color.h"

class INI;
class WeaponBonusSet;
enum BodyDamageType CPP_11(: Int);
enum AIDebugOptions CPP_11(: Int);

constexpr const Int MAX_GLOBAL_LIGHTS = 3;

class GlobalData : public SubsystemInterface
{
public:
	GlobalData();
	~GlobalData() override;
	GlobalData(const GlobalData &) = delete;

	void init() override;
	void reset() override; ///< forgets what maps have changed
	void update() override {}

	Bool setTimeOfDay(TimeOfDay time);
	static void parseGameDataDefinition(INI *ini);
	void parseCustomDefinition(); ///< changes that an installed add-on wants
	const AsciiString &getPath_UserData() const { return m_userDataDir; } ///< ends with a separator
	Bool isExplosionDynamicLights() const { return m_advancedLighting && m_explosionDynamicLights; }
	Bool isVehicleHeadlights() const { return m_advancedLighting && m_vehicleHeadlights; }

	// the program and the screen
	Bool m_headless = FALSE, m_windowed = FALSE, m_useFpsLimit = TRUE; // headless: no window, input or sound
	Int m_xResolution = DEFAULT_DISPLAY_WIDTH, m_yResolution = DEFAULT_DISPLAY_HEIGHT;
	Int m_framesPerSecondLimit = 60, m_skirmishTickRate = BaseFps, m_chipSetType = 0, m_jpegQuality;
	UnsignedInt m_antiAliasLevel, m_textureFilteringMode, m_textureAnisotropyLevel;
	Real m_displayGamma = 1, m_viewportHeightScale = 0.8f; // below 1 the world ends above the control bar
	Bool m_disableRender = FALSE, m_loadScreenRender = FALSE, m_dumpAssetUsage = FALSE, m_buildMapCache = FALSE, m_shouldUpdateTGAToDDS = FALSE, m_TiVOFastMode = FALSE, m_breakTheMovie = FALSE;
	Bool m_preloadAssets, m_preloadEverything = FALSE;
	UnsignedInt m_iniCRC = 0, m_exeCRC = 0;
	AsciiString m_mapName, m_moveHintName, m_shellMapName = "Maps\\ShellMap1\\ShellMap1.map";
	Bool m_shellMapOn = TRUE, m_playIntro = TRUE, m_playSizzle = TRUE, m_animateWindows = TRUE;

	// given on the command line
	AsciiString m_initialFile, m_pendingFile, m_loadSaveGame, m_loadReplayGame, m_modDir, m_modBIG, m_assetPath, m_generalsAssetPath;
	std::vector<AsciiString> m_simulateReplays, m_modPaths, m_modDirs, m_dataDirs; // m_dataDirs: archives that come after those of the game
	Bool m_looseFilesWin = FALSE; // over archives of mods

	// ground, water and sky
	Bool m_useCloudMap = FALSE, m_useLightMap = FALSE, m_adjustCliffTextures = FALSE, m_drawEntireTerrain = FALSE, m_useTrees = FALSE, m_useTreeSway = TRUE;
	Int m_use3WayTerrainBlends = 1, m_textureReductionFactor = -1, m_maxRoadSegments = 0, m_maxRoadVertex = 0, m_maxRoadIndex = 0, m_maxRoadTypes = 0;
	Real m_terrainDrawDistanceScale = 1, m_downwindAngle = -0.785f, m_skyBoxPositionZ = 0, m_skyBoxScale = 4.5f;
	Bool m_drawSkyBox = FALSE, m_useWaterPlane = FALSE, m_showSoftWaterEdge = TRUE;
	Int m_featherWater = 0;
	Real m_waterPositionZ = 0, m_waterExtentX = 0, m_waterExtentY = 0;
	enum { MAX_WATER_GRID_SETTINGS = 4 }; // water with waves that a map can place, one set for each map
	AsciiString m_vertexWaterAvailableMaps[MAX_WATER_GRID_SETTINGS];
	Real m_vertexWaterHeightClampLow[MAX_WATER_GRID_SETTINGS]{}, m_vertexWaterHeightClampHi[MAX_WATER_GRID_SETTINGS]{}, m_vertexWaterAngle[MAX_WATER_GRID_SETTINGS]{};
	Real m_vertexWaterXPosition[MAX_WATER_GRID_SETTINGS]{}, m_vertexWaterYPosition[MAX_WATER_GRID_SETTINGS]{}, m_vertexWaterZPosition[MAX_WATER_GRID_SETTINGS]{}, m_vertexWaterGridSize[MAX_WATER_GRID_SETTINGS]{};
	Int m_vertexWaterXGridCells[MAX_WATER_GRID_SETTINGS]{}, m_vertexWaterYGridCells[MAX_WATER_GRID_SETTINGS]{};
	Real m_vertexWaterAttenuationA[MAX_WATER_GRID_SETTINGS]{}, m_vertexWaterAttenuationB[MAX_WATER_GRID_SETTINGS]{}, m_vertexWaterAttenuationC[MAX_WATER_GRID_SETTINGS]{}, m_vertexWaterAttenuationRange[MAX_WATER_GRID_SETTINGS]{};

	// light and shadow
	struct TerrainLighting { RGBColor ambient{}, diffuse{}; Coord3D lightPos{0, 0, -1}; };
	TimeOfDay m_timeOfDay = TIME_OF_DAY_AFTERNOON;
	Weather m_weather = WEATHER_NORMAL;
	Int m_numGlobalLights = 3;
	TerrainLighting m_terrainLighting[TIME_OF_DAY_COUNT][MAX_GLOBAL_LIGHTS], m_terrainObjectsLighting[TIME_OF_DAY_COUNT][MAX_GLOBAL_LIGHTS];
	RGBColor m_terrainAmbient[MAX_GLOBAL_LIGHTS]{}, m_terrainDiffuse[MAX_GLOBAL_LIGHTS]{}; // those of the present time of day
	Coord3D m_terrainLightPos[MAX_GLOBAL_LIGHTS]{};
	Real m_infantryLightScale[TIME_OF_DAY_COUNT]{}, m_scriptOverrideInfantryLightScale = -1;
	Bool m_forceModelsToFollowTimeOfDay = TRUE, m_forceModelsToFollowWeather = TRUE, m_useShadowVolumes = FALSE, m_useShadowDecals = FALSE, m_advancedLighting = TRUE, m_explosionDynamicLights = TRUE, m_vehicleHeadlights = TRUE;
	Bool m_shroudOn = TRUE;
	UnsignedByte m_clearAlpha = 255, m_fogAlpha = 127, m_shroudAlpha = 0; // 255: seen perfectly

	// things on the map
	Bool m_enableDynamicLOD = TRUE, m_enableStaticLOD = TRUE, m_useDrawModuleLOD = FALSE, m_useHeatEffects = TRUE, m_useFX = TRUE, m_makeTrackMarks = FALSE, m_hideGarrisonFlags = FALSE, m_enableBehindBuildingMarkers = TRUE;
	Int m_maxTerrainTracks = 0, m_maxTankTrackEdges = 100, m_maxTankTrackOpaqueEdges = 25, m_maxTankTrackFadeDelay = 300000;
	Int m_maxVisibleTranslucentObjects = 512, m_maxVisibleOccluderObjects = 512, m_maxVisibleOccludeeObjects = 512, m_maxVisibleNonOccluderOrOccludeeObjects = 512;
	Real m_occludedLuminanceScale = 0.5f, m_stealthFriendlyOpacity = 0.5f, m_objectPlacementOpacity = 0.45f;
	Bool m_objectPlacementShadows = TRUE;
	SimulationFrameValue<UnsignedInt> m_defaultOcclusionDelay;
	Coord3D m_ammoPipWorldOffset{}, m_containerPipWorldOffset{};
	Coord2D m_ammoPipScreenOffset{}, m_containerPipScreenOffset{};
	Real m_ammoPipScaleFactor = 1, m_levelGainAnimationDisplayTimeInSeconds = 0, m_levelGainAnimationZRisePerSecond = 0, m_getHealedAnimationDisplayTimeInSeconds = 0, m_getHealedAnimationZRisePerSecond = 0;
	AsciiString m_levelGainAnimationName, m_getHealedAnimationName, m_specialPowerViewObjectName;
	std::vector<AsciiString> m_standardPublicBones;
	Int m_maxParticleCount = 0, m_maxFieldParticleCount = 30;
	Real m_particleScale = 1;
	AsciiString m_autoFireParticleSmallPrefix, m_autoFireParticleSmallSystem, m_autoFireParticleMediumPrefix, m_autoFireParticleMediumSystem, m_autoFireParticleLargePrefix, m_autoFireParticleLargeSystem;
	AsciiString m_autoSmokeParticleSmallPrefix, m_autoSmokeParticleSmallSystem, m_autoSmokeParticleMediumPrefix, m_autoSmokeParticleMediumSystem, m_autoSmokeParticleLargePrefix, m_autoSmokeParticleLargeSystem;
	AsciiString m_autoAflameParticlePrefix, m_autoAflameParticleSystem;
	Int m_autoFireParticleSmallMax = 0, m_autoFireParticleMediumMax = 0, m_autoFireParticleLargeMax = 0, m_autoSmokeParticleSmallMax = 0, m_autoSmokeParticleMediumMax = 0, m_autoSmokeParticleLargeMax = 0, m_autoAflameParticleMax = 0;

	// the rules: equal on all computers of a match
	SimulationAccelerationValue<Real> m_gravity;
	Real m_partitionCellSize = 0, m_unitDamagedThresh = 0.5f, m_unitReallyDamagedThresh = 0.1f, m_groundStiffness = 0.5f, m_structureStiffness = 0.5f, m_defaultStructureRubbleHeight = 1;
	SimulationFrameValue<UnsignedInt> m_historicDamageLimit{}, m_baseRegenDelay{}, m_unlookPersistDuration;
	Int m_baseValuePerSupplyBox = 100, m_maxLineBuildObjects = 0, m_maxTunnelCapacity = 0;
	Real m_MinDistFromEdgeOfMapForBuild = 0, m_SupplyBuildBorder = 0, m_allowedHeightVariationForBuilding = 0, m_sellPercentage = 1, m_standardMinefieldDensity = 0.01f, m_standardMinefieldDistance = 40;
	Real m_MinLowEnergyProductionSpeed = 0, m_MaxLowEnergyProductionSpeed = 0, m_LowEnergyPenaltyModifier = 0, m_MultipleFactory = 0, m_baseRegenHealthPercentPerSecond = 0;
	Real m_healthBonus[LEVEL_COUNT], m_soloPlayerHealthBonusForDifficulty[PLAYERTYPE_COUNT][DIFFICULTY_COUNT];
	WeaponBonusSet *m_weaponBonusSet;
	BodyDamageType m_movementPenaltyDamageState; // from this damage on a unit is slower
	Real m_groupMoveClickToGatherFactor = 1; // a click within this part of the rectangle around a group makes it gather there; 0: it always keeps its formation
	Money m_defaultStartingCash;

	// camera, mouse and keys
	Real m_cameraPitch = 0, m_cameraYaw = 0, m_cameraHeight = 0, m_minCameraHeight = 100, m_maxCameraHeight = 300, m_cameraAdjustSpeed = 0.1f, m_keyboardCameraRotateSpeed = 0.1f, m_ultrawideMaxHorizontalFOV = 70;
	Bool m_ultrawideHorPlus = FALSE, m_ultrawideUI = FALSE, m_enforceMaxCameraHeight = TRUE, m_disableCameraMovement = FALSE;
	Real m_horizontalScrollSpeedFactor = 1, m_verticalScrollSpeedFactor = 1, m_scrollAmountCutoff = 10, m_keyboardScrollFactor = 0.5f, m_keyboardDefaultScrollFactor = 0.5f, m_mouseScrollFactor = 1;
	Int m_wheelZoomStepCount = 6;
	Bool m_drawScrollAnchor = FALSE, m_moveScrollAnchor = FALSE, m_useAlternateMouse = FALSE, m_useRightMouseScrollWithAlternateMouse = TRUE, m_useCommandDragScroll = TRUE, m_clientRetaliationModeEnabled = TRUE, m_doubleClickAttackMove = FALSE;
	UnsignedInt m_doubleClickTimeMS;
	Real m_shakeSubtleIntensity = 0.5f, m_shakeNormalIntensity = 1, m_shakeStrongIntensity = 2.5f, m_shakeSevereIntensity = 5, m_shakeCineExtremeIntensity = 8, m_shakeCineInsaneIntensity = 12, m_maxShakeIntensity = 10, m_maxShakeRange = 150;
	Bool m_saveCameraInReplay = FALSE, m_useCameraInReplay = FALSE, m_enablePlayerObserver = FALSE;

	// what is written on the screen; size 0: not at all
	Int m_networkLatencyFontSize = 8, m_renderFpsFontSize = 8, m_systemTimeFontSize = 8, m_gameTimeFontSize = 8, m_playerInfoListFontSize = 8;
	Bool m_showMoneyPerMinute = FALSE, m_allowMoneyPerMinuteForPlayer = FALSE, m_languageFilterPref = TRUE, m_selectionFlashHouseColor = FALSE;
	Real m_gameWindowTransitionSpeedMultiplier = 1, m_selectionFlashSaturationFactor = 0.5f, m_powerBarIntervals = 3;
	Int m_powerBarBase = 7, m_powerBarYellowRange = 5;
	Color m_hotKeyTextColor;

	Bool m_audioOn = TRUE, m_musicOn = TRUE, m_soundsOn = TRUE, m_sounds3DOn = TRUE, m_speechOn = TRUE;

	Int m_netMinPlayers = 1, m_firewallPortAllocationDelta = 0;
	UnsignedInt m_defaultIP = 0, m_firewallBehavior, m_firewallPortOverride = 0;

	// for tests
	UnsignedInt m_noDraw = 0;
	AIDebugOptions m_debugAI{};
	Bool m_debugSupplyCenterPlacement = FALSE, m_showClientPhysics = TRUE, m_showTerrainNormals = FALSE, m_showObjectHealth = FALSE, m_showMetrics = FALSE, m_debugShowGraphicalFramerate = FALSE, m_constantDebugUpdate = FALSE;
	Bool m_scriptDebug = FALSE, m_particleEdit = FALSE, m_winCursors = TRUE;
	Int m_playStats = -1; // seconds between two lines of statistics

private:
	GlobalData &operator=(const GlobalData &) = default;
	void newOverride();
	void takeOptions(Bool isMap);

	AsciiString m_userDataDir;
	GlobalData *m_next = nullptr; ///< what was there before this map
};

extern GlobalData *TheWritableGlobalData;
#define TheGlobalData ((const GlobalData *)TheWritableGlobalData) // for reading
