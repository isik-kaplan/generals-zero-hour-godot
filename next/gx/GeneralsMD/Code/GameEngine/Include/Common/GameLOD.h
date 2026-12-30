// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: how much detail is drawn. The player chooses a level, or sets everything alone (custom); GameLOD.ini says what each level means.
#pragma once

#include "Common/AsciiString.h"

enum ParticlePriorityType CPP_11(: Int);

enum StaticGameLODLevel CPP_11(: Int)
{
	STATIC_GAME_LOD_UNKNOWN = -1,
	STATIC_GAME_LOD_LOW,
	STATIC_GAME_LOD_MEDIUM,
	STATIC_GAME_LOD_HIGH,
	STATIC_GAME_LOD_VERY_HIGH,
	STATIC_GAME_LOD_CUSTOM,
	STATIC_GAME_LOD_COUNT
};

enum DynamicGameLODLevel CPP_11(: Int)
{
	DYNAMIC_GAME_LOD_UNKNOWN = -1,
	DYNAMIC_GAME_LOD_LOW,
	DYNAMIC_GAME_LOD_MEDIUM,
	DYNAMIC_GAME_LOD_HIGH,
	DYNAMIC_GAME_LOD_VERY_HIGH,
	DYNAMIC_GAME_LOD_COUNT
};

// Only for W3DShaderManager.cpp, which nothing calls any more.
enum CpuType CPP_11(: Int) { XX, P3, P4, K7 };
enum ChipsetType CPP_11(: Int) { DC_UNKNOWN };

struct StaticGameLODInfo
{
	Int m_unused = 0; ///< fields of EA's files that nothing asks for
	Int m_maxParticleCount = 2500;
	Bool m_useShadowVolumes = TRUE;
	Bool m_useShadowDecals = TRUE;
	Bool m_useCloudMap = TRUE;
	Bool m_useLightMap = TRUE;        ///< a pattern over the ground that hides the repeating tiles
	Bool m_showSoftWaterEdge = TRUE;
	Int m_maxTankTrackEdges = 100;
	Int m_maxTankTrackOpaqueEdges = 25;
	Int m_maxTankTrackFadeDelay = 300000;
	Bool m_useBuildupScaffolds = TRUE;
	Bool m_useTreeSway = TRUE;
	Bool m_useHeatEffects = TRUE;
	Int m_textureReduction = 0;       ///< how often the size of textures is halved
	Bool m_useFpsLimit = TRUE;
	Bool m_enableDynamicLOD = TRUE;
	Bool m_useTrees = TRUE;
};

struct DynamicGameLODInfo
{
	Int m_unused = 0;
	UnsignedInt m_particleSkipMask = 0;
	UnsignedInt m_debrisSkipMask = 0;
	Real m_slowDeathScale = 1.0f; ///< below 1: wrecks vanish faster
	ParticlePriorityType m_minParticlePriority = (ParticlePriorityType)1;     ///< lower ones are not drawn (1: the lowest)
	ParticlePriorityType m_minParticleSkipPriority = (ParticlePriorityType)1; ///< from this one on none is left out
};

class GameLODManager
{
public:
	GameLODManager();
	void init(); ///< reads the files and the choice of the player

	static Int getStaticGameLODIndex(AsciiString name);
	static Int getDynamicGameLODIndex(AsciiString name);
	static const char *getStaticGameLODLevelName(StaticGameLODLevel level);
	static const char *getDynamicGameLODLevelName(DynamicGameLODLevel level) { return getStaticGameLODLevelName((StaticGameLODLevel)level); }

	StaticGameLODLevel getStaticLODLevel() const { return m_static; }
	Bool setStaticLODLevel(StaticGameLODLevel level); ///< false: it was so already, or levels are switched off
	StaticGameLODLevel getRecommendedStaticLODLevel() const { return STATIC_GAME_LOD_VERY_HIGH; } ///< every computer that runs this can do it
	Int getRecommendedTextureReduction() const { return m_static == STATIC_GAME_LOD_UNKNOWN ? 0 : m_staticInfo[m_static].m_textureReduction; }
	Bool didMemPass() const { return TRUE; } ///< 256 MB, in EA's time not a given

	Bool setDynamicLODLevel(DynamicGameLODLevel level);
	Bool isParticleSkipped() { return (++m_particles & m_now.m_particleSkipMask) != m_now.m_particleSkipMask; }
	Bool isDebrisSkipped() { return (++m_debris & m_now.m_debrisSkipMask) != m_now.m_debrisSkipMask; }
	Real getSlowDeathScale() const { return m_now.m_slowDeathScale; }
	ParticlePriorityType getMinDynamicParticlePriority() const { return m_now.m_minParticlePriority; }
	ParticlePriorityType getMinDynamicParticleSkipPriority() const { return m_now.m_minParticleSkipPriority; }

	StaticGameLODInfo m_staticInfo[STATIC_GAME_LOD_COUNT];
	DynamicGameLODInfo m_dynamicInfo[DYNAMIC_GAME_LOD_COUNT];

private:
	void takeCustomFromGlobalData();

	StaticGameLODLevel m_static = STATIC_GAME_LOD_UNKNOWN;
	DynamicGameLODLevel m_dynamic = DYNAMIC_GAME_LOD_HIGH;
	DynamicGameLODInfo m_now{0, 0, 0, 1.0f, (ParticlePriorityType)0, (ParticlePriorityType)0}; ///< all are drawn until a dynamic level is set
	UnsignedInt m_particles = 0, m_debris = 0;
};

extern GameLODManager *TheGameLODManager;
