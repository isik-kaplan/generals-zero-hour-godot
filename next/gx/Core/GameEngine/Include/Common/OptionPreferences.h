// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: Options.ini, what the player chose. What is not in it comes from the game's own settings.
#pragma once

#include <algorithm>
#include <cstdlib>
#include <set>
#include "Common/GlobalData.h"
#include "Common/HostApp.h"
#include "Common/UserPreferences.h"
#include "WW3D2/texturefilter.h"
#include "WW3D2/ww3d.h"

typedef UnsignedInt CursorCaptureMode;
typedef UnsignedInt ScreenEdgeScrollMode;

class OptionPreferences : public UserPreferences
{
public:
	enum AntiAliasingMode : Int { AntiAliasingMode_OFF = 0, AntiAliasingMode_MSAA_2X, AntiAliasingMode_MSAA_4X, AntiAliasingMode_MSAA_8X, AntiAliasingMode_Count };

	OptionPreferences();
	Bool write() override; ///< without what is only borrowed, or it would count as chosen there

	// the picture
	void getResolution(Int *xres, Int *yres) const;
	WW3D::MultiSampleModeEnum getAntiAliasing() const;
	TextureFilterClass::TextureFilterMode getTextureFilterMode() const;
	TextureFilterClass::AnisotropicFilterMode getTextureAnisotropyLevel() const;
	Int getTextureReduction() const { return std::min(whole("TextureReduction", -1), 2); } ///< -1: unknown
	Int getIdealStaticGameDetail() const;
	Int getStaticGameDetail() const;
	Real getGammaValue() const { return (Real)whole("Gamma", 50); }
	Int getParticleCap() const { return value("MaxParticleCount") ? std::max(whole("MaxParticleCount", 0), 100) : TheGlobalData->m_maxParticleCount; }
	Real getTerrainDrawDistanceScale() const { return within("TerrainDrawDistanceScale", 1.0f, 2.0f, TheGlobalData->m_terrainDrawDistanceScale); }
	Bool get3DShadowsEnabled() const { return yes("UseShadowVolumes", TheGlobalData->m_useShadowVolumes); }
	Bool get2DShadowsEnabled() const { return yes("UseShadowDecals", TheGlobalData->m_useShadowDecals); }
	Bool getCloudShadowsEnabled() const { return yes("UseCloudMap", TheGlobalData->m_useCloudMap); }
	Bool getLightmapEnabled() const { return yes("UseLightMap", TheGlobalData->m_useLightMap); }
	Bool getSmoothWaterEnabled() const { return yes("ShowSoftWaterEdge", TheGlobalData->m_showSoftWaterEdge); }
	Bool getTreesEnabled() const { return yes("ShowTrees", TheGlobalData->m_useTrees); }
	Bool getExtraAnimationsDisabled() const { return value("ExtraAnimations") ? !yes("ExtraAnimations", TRUE) : TheGlobalData->m_useDrawModuleLOD; }
	Bool getUseHeatEffects() const { return yes("HeatEffects", TheGlobalData->m_useHeatEffects); }
	Bool getDynamicLODEnabled() const { return yes("DynamicLOD", TheGlobalData->m_enableDynamicLOD); }
	Bool getBuildingOcclusionEnabled() const { return yes("BuildingOcclusion", TheGlobalData->m_enableBehindBuildingMarkers); }
	Bool getFPSLimitEnabled() const { return yes("FPSLimit", TRUE); }
	Bool getAdvancedShadows(Bool otherwise = TRUE) const { return flag("AdvancedShadows", otherwise); }
	Bool getAdvancedLighting(Bool otherwise = TRUE) const { return flag("AdvancedLighting", otherwise); }
	Bool getUseShadowVolumesForSkins(Bool otherwise = TRUE) const { return flag("UseShadowVolumesForSkins", otherwise); }
	Bool getExtendedShadowFrustumCulling(Bool otherwise = TRUE) const { return flag("ExtendedShadowFrustumCulling", otherwise); }
	Bool getNaturalSunElevation(Bool otherwise = TRUE) const { return flag("NaturalSunElevation", otherwise); }
	Bool getShadowsForProjectiles(Bool otherwise = TRUE) const { return flag("ShadowsForProjectiles", otherwise); }
	Bool getShadowsForProps(Bool otherwise = TRUE) const { return flag("ShadowsForProps", otherwise); }
	Bool getBridgeShadows(Bool otherwise = TRUE) const { return flag("BridgeShadows", otherwise); }
	Bool getWaterReflections(Bool otherwise = TRUE) const { return flag("WaterReflections", otherwise); }
	Bool getExplosionDynamicLights(Bool otherwise = TRUE) const { return flag("ExplosionDynamicLights", otherwise); }
	Bool getVehicleHeadlights(Bool otherwise = TRUE) const { return flag("VehicleHeadlights", otherwise); }
	Bool getEnablePostProcessing(Bool otherwise = TRUE) const { return flag("EnablePostProcessing", otherwise); }
	Bool getPostProcessBloom(Bool otherwise = TRUE) const { return flag("PostProcessBloom", otherwise); }
	Bool getPostProcessHDR(Bool otherwise = TRUE) const { return flag("PostProcessHDR", otherwise); }
	Bool getPostProcessFXAA(Bool otherwise = FALSE) const { return flag("PostProcessFXAA", otherwise); }

	// menus and what is written over the battle
	Bool getUltrawideHorPlusEnabled() const { return notNo("GENERALSX_ULTRAWIDE_HORPLUS", "UltrawideHorPlus", TheGlobalData->m_ultrawideHorPlus); } ///< screens wider than 16:9 show more of the ground
	Real getUltrawideMaxHorizontalFOV() const;
	Bool getUltrawideUIEnabled() const { return notNo("GENERALSX_ULTRAWIDE_UI", "UltrawideUI", TheGlobalData->m_ultrawideUI); } ///< menus as on 16:9, in the middle
	Real getGameWindowTransitionSpeedMultiplier() const { return std::clamp(number("GameWindowTransitionSpeedMultiplier", 1.0f), 1.0f, 1000.0f); }
	Real getResolutionFontAdjustment() const { const Real percent = number("ResolutionFontAdjustment", -1.0f); return percent < 0.0f ? -1.0f : percent / 100.0f; }
	Int getNetworkLatencyFontSize() const { return fontSize("NetworkLatencyFontSize"); }
	Int getRenderFpsFontSize() const { return fontSize("RenderFpsFontSize"); }
	Int getSystemTimeFontSize() const { return fontSize("SystemTimeFontSize"); }
	Int getGameTimeFontSize() const { return fontSize("GameTimeFontSize"); }
	Int getPlayerInfoListFontSize() const { return fontSize("PlayerInfoListFontSize"); }
	Bool getShowMoneyPerMinute() const { return yes("ShowMoneyPerMinute", TheGlobalData->m_showMoneyPerMinute); }
	Bool getShowFPS(Bool otherwise = FALSE) const { return flag("ShowFPS", otherwise); }
	Int getJpegQuality() const; ///< more makes large files, less ugly ones

	// mouse, camera and orders
	Bool getAlternateMouseModeEnabled() const { return yes("UseAlternateMouse", TheGlobalData->m_useAlternateMouse); }
	Bool getRightMouseScrollWithAlternateMouseEnabled() const { return yes("UseRightMouseScrollWithAlternateMouse", TheGlobalData->m_useRightMouseScrollWithAlternateMouse); }
	Bool getCommandDragScrollEnabled() const { return yes("UseCommandDragScroll", TheGlobalData->m_useCommandDragScroll); } ///< on a Mac
	Bool getDoubleClickAttackMoveEnabled() const { return yes("UseDoubleClickAttackMove", TheGlobalData->m_doubleClickAttackMove); }
	Bool getRetaliationModeEnabled() const { return yes("Retaliation", TheGlobalData->m_clientRetaliationModeEnabled); }
	Real getScrollFactor() const { return value("ScrollFactor") ? std::max(whole("ScrollFactor", 0), 1) / 100.0f : TheGlobalData->m_keyboardDefaultScrollFactor; }
	Bool getDrawScrollAnchor() const { return yes("DrawScrollAnchor", FALSE); }
	Bool getMoveScrollAnchor() const { return yes("MoveScrollAnchor", TRUE); }
	CursorCaptureMode getCursorCaptureMode() const;
	ScreenEdgeScrollMode getScreenEdgeScrollMode() const;
	Real getMaxCameraHeight() const { return within("MaxCameraHeight", 100.0f, 1000.0f, TheGlobalData->m_maxCameraHeight); }
	Int getWheelZoomStepCount() const { return value("WheelZoomStepCount") ? std::clamp(whole("WheelZoomStepCount", 0), 1, 20) : TheGlobalData->m_wheelZoomStepCount; }

	// sound, 0 to 100
	Real getSoundVolume() const;
	Real get3DSoundVolume() const;
	Real getSpeechVolume() const;
	Real getMusicVolume() const;
	Real getMoneyTransactionVolume() const;
	Bool getPlayAudioInBackground() const;
	AsciiString getAudioDriver() const { const char *v = value("AudioDriver"); return v && *v ? v : "auto"; }

	// matches
	Int getCampaignDifficulty() const;
	void setCampaignDifficulty(Int difficulty) { setInt("CampaignDifficulty", difficulty); }
	Int getSkirmishTickRate() const; ///< 30 is the normal speed
	Int getNativeSimulationRate() const; ///< 30 or 60 steps a second for new matches against the computer
	Bool usesSystemMapDir() const { return yes("UseSystemMapDir", TRUE); }
	Bool getArchiveReplaysEnabled() const { return yes("ArchiveReplays", FALSE); }
	Bool saveCameraInReplays() const { return yes("SaveCameraInReplays", TRUE); }
	Bool useCameraInReplays() const { return yes("UseCameraInReplays", TRUE); }
	Bool getPlayerObserverEnabled() const { return yes("PlayerObserverEnabled", TRUE); }

	// network
	UnsignedInt getLANIPAddress() const { return addressOfThisComputer("IPAddress"); }
	UnsignedInt getOnlineIPAddress() const { return addressOfThisComputer("GameSpyIPAddress"); }
	void setLANIPAddress(AsciiString IP) { setAsciiString("IPAddress", IP); }
	void setOnlineIPAddress(AsciiString IP) { setAsciiString("GameSpyIPAddress", IP); }
	void setLANIPAddress(UnsignedInt IP);
	void setOnlineIPAddress(UnsignedInt IP);
	AsciiString getLANDiscoveryPeers() const { const char *v = fromEnvironment("GENERALSX_LAN_PEERS", "LANDiscoveryPeers"); return v ? v : ""; } ///< who also gets the messages of the lobby: tunnels such as WireGuard carry no broadcasts
	Int getFirewallBehavior() const { return value("FirewallBehavior") ? std::max(whole("FirewallBehavior", 0), 0) : TheGlobalData->m_firewallBehavior; }
	Short getFirewallPortAllocationDelta() const { return (Short)whole("FirewallPortAllocationDelta", TheGlobalData->m_firewallPortAllocationDelta); }
	UnsignedShort getFirewallPortOverride() const { const Int port = whole("FirewallPortOverride", TheGlobalData->m_firewallPortOverride); return port < 0 || port > 65535 ? 0 : (UnsignedShort)port; }

private:
	const char *value(const char *key) const { const const_iterator it = find(key); return it == end() ? nullptr : it->second.str(); }
	Bool yes(const char *key, Bool otherwise) const { const char *v = value(key); return v ? stricmp(v, "yes") == 0 : otherwise; }
	Bool flag(const char *key, Bool otherwise) const; ///< also true, false, 1 and 0
	Int whole(const char *key, Int otherwise) const { const char *v = value(key); return v ? atoi(v) : otherwise; }
	Real number(const char *key, Real otherwise) const { const char *v = value(key); return v ? (Real)atof(v) : otherwise; }
	Real within(const char *key, Real least, Real most, Real otherwise) const; ///< only what the player chose is limited
	Real volume(const char *key, Real otherwise) const { return value(key) ? std::max(number(key, 0.0f), 0.0f) : otherwise * 100.0f; }
	Int fontSize(const char *key) const { return std::max(whole(key, TheHostApp.runsUi ? 0 : 8), 0); }
	const char *fromEnvironment(const char *variable, const char *key) const { const char *v = getenv(variable); return v && *v ? v : value(key); }
	Bool notNo(const char *variable, const char *key, Bool otherwise) const;
	UnsignedInt addressOfThisComputer(const char *key) const;

	std::set<AsciiString> m_borrowed; ///< keys that came from TheHostApp.borrowedOptions
};
