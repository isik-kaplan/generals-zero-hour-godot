// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"
#include "Common/AudioSettings.h"
#include "Common/GameAudio.h"
#include "Common/GameLOD.h"
#include "Common/OptionPreferences.h"
#include "GameClient/ClientInstance.h"
#include "GameClient/Display.h"
#include "GameClient/LookAtXlat.h"
#include "GameClient/Mouse.h"
#include "GameLogic/ScriptEngine.h"
#include "GameNetwork/IPEnumeration.h"

OptionPreferences::OptionPreferences()
{
	const UnsignedInt instance = rts::ClientInstance::getInstanceId();
	if (instance > 1u)
	{
		AsciiString name;
		name.format("Options_Instance%.2u.ini", instance);
		load(name);
		return;
	}
	load("Options.ini");
	for (const auto &option : TheHostApp.borrowedOptions)
		if (emplace(option.first.c_str(), option.second.c_str()).second) // not where the player's own file names it
			m_borrowed.insert(option.first.c_str());
}

Bool OptionPreferences::write()
{
	const PreferenceMap all = *this;
	for (const auto &option : TheHostApp.borrowedOptions)
	{
		const iterator it = find(option.first.c_str());
		if (it != end() && m_borrowed.count(it->first) && it->second == option.second.c_str()) erase(it);
	}
	const Bool written = UserPreferences::write();
	static_cast<PreferenceMap &>(*this) = all;
	return written;
}

Bool OptionPreferences::flag(const char *key, Bool otherwise) const
{
	const char *v = value(key);
	if (!v) return otherwise;
	for (const char *word : {"yes", "true", "1"}) if (stricmp(v, word) == 0) return TRUE;
	for (const char *word : {"no", "false", "0"}) if (stricmp(v, word) == 0) return FALSE;
	return otherwise;
}

Bool OptionPreferences::notNo(const char *variable, const char *key, Bool otherwise) const
{
	const char *v = fromEnvironment(variable, key);
	if (!v) return otherwise;
	for (const char *word : {"no", "0", "false", "off"}) if (stricmp(v, word) == 0) return FALSE;
	return TRUE;
}

Real OptionPreferences::within(const char *key, Real least, Real most, Real otherwise) const
{
	if (!value(key)) return otherwise;
	const Real v = number(key, least);
	return isFinite(v) ? std::clamp(v, least, most) : least;
}

void OptionPreferences::getResolution(Int *xres, Int *yres) const
{
	const char *v = value("Resolution");
	Int x, y;
	const Bool chosen = v && sscanf(v, "%d%d", &x, &y) == 2;
	*xres = chosen ? x : TheGlobalData->m_xResolution;
	*yres = chosen ? y : TheGlobalData->m_yResolution;
}

WW3D::MultiSampleModeEnum OptionPreferences::getAntiAliasing() const
{
	return highestBit(std::clamp((WW3D::MultiSampleModeEnum)whole("AntiAliasing", WW3D::MULTISAMPLE_MODE_NONE), WW3D::MULTISAMPLE_MODE_NONE, WW3D::MULTISAMPLE_MODE_8X));
}

TextureFilterClass::TextureFilterMode OptionPreferences::getTextureFilterMode() const
{
	const char *v = value("TextureFilter");
	return v ? TextureFilterClass::getTextureFilterMode(v) : TextureFilterClass::TEXTURE_FILTER_BILINEAR;
}

TextureFilterClass::AnisotropicFilterMode OptionPreferences::getTextureAnisotropyLevel() const
{
	typedef TextureFilterClass T;
	return highestBit(std::clamp((T::AnisotropicFilterMode)whole("AnisotropyLevel", T::TEXTURE_FILTER_ANISOTROPIC_2X), T::TEXTURE_FILTER_ANISOTROPIC_2X, T::TEXTURE_FILTER_ANISOTROPIC_16X));
}

Int OptionPreferences::getIdealStaticGameDetail() const
{
	const char *v = value("IdealStaticGameLOD");
	return v ? TheGameLODManager->getStaticGameLODIndex(v) : STATIC_GAME_LOD_UNKNOWN;
}

Int OptionPreferences::getStaticGameDetail() const
{
	const char *v = value("StaticGameLOD");
	return v ? TheGameLODManager->getStaticGameLODIndex(v) : TheGameLODManager->getStaticLODLevel();
}

Int OptionPreferences::getJpegQuality() const { return std::clamp(whole("JpegQuality", DEFAULT_JPEG_QUALITY), 50, 95); }

Real OptionPreferences::getUltrawideMaxHorizontalFOV() const
{
	const char *v = fromEnvironment("GENERALSX_ULTRAWIDE_MAX_HFOV", "UltrawideMaxHorizontalFOV");
	const Real degrees = v ? (Real)atof(v) : TheGlobalData->m_ultrawideMaxHorizontalFOV;
	return degrees >= 50.0f ? std::min(degrees, 170.0f) : 50.0f;
}

CursorCaptureMode OptionPreferences::getCursorCaptureMode() const
{
	CursorCaptureMode mode = 0;
	const auto add = [&](const char *key, CursorCaptureMode bit) { if (yes(key, (CursorCaptureMode_Default & bit) != 0)) mode |= bit; };
	add("CursorCaptureEnabledInWindowedGame", CursorCaptureMode_EnabledInWindowedGame);
	add("CursorCaptureEnabledInWindowedMenu", CursorCaptureMode_EnabledInWindowedMenu);
	add("CursorCaptureEnabledInFullscreenGame", CursorCaptureMode_EnabledInFullscreenGame);
	add("CursorCaptureEnabledInFullscreenMenu", CursorCaptureMode_EnabledInFullscreenMenu);
	return mode;
}

ScreenEdgeScrollMode OptionPreferences::getScreenEdgeScrollMode() const
{
	ScreenEdgeScrollMode mode = 0;
	const auto add = [&](const char *key, ScreenEdgeScrollMode bit) { if (yes(key, (ScreenEdgeScrollMode_Default & bit) != 0)) mode |= bit; };
	add("ScreenEdgeScrollEnabledInWindowedApp", ScreenEdgeScrollMode_EnabledInWindowedApp);
	add("ScreenEdgeScrollEnabledInFullscreenApp", ScreenEdgeScrollMode_EnabledInFullscreenApp);
	return mode;
}

Real OptionPreferences::getSoundVolume() const // the game's setting makes either the sounds of the menus or those of the battle quieter
{
	const AudioSettings &a = *TheAudio->getAudioSettings();
	return volume("SFXVolume", a.m_defaultSoundVolume) * (value("SFXVolume") || a.m_relative2DVolume >= 0 ? 1.0f : 1.0f + a.m_relative2DVolume);
}

Real OptionPreferences::get3DSoundVolume() const
{
	const AudioSettings &a = *TheAudio->getAudioSettings();
	return volume("SFX3DVolume", a.m_default3DSoundVolume) * (value("SFX3DVolume") || a.m_relative2DVolume <= 0 ? 1.0f : 1.0f - a.m_relative2DVolume);
}

Real OptionPreferences::getSpeechVolume() const { return volume("VoiceVolume", TheAudio->getAudioSettings()->m_defaultSpeechVolume); }
Real OptionPreferences::getMusicVolume() const { return volume("MusicVolume", TheAudio->getAudioSettings()->m_defaultMusicVolume); }
Real OptionPreferences::getMoneyTransactionVolume() const { return volume("MoneyTransactionVolume", TheAudio->getAudioSettings()->m_defaultMoneyTransactionVolume); }
Bool OptionPreferences::getPlayAudioInBackground() const { return yes("PlayAudioInBackground", TheAudio->getAudioSettings()->m_playAudioInBackground); }

Int OptionPreferences::getCampaignDifficulty() const
{
	return value("CampaignDifficulty") ? std::clamp<Int>(whole("CampaignDifficulty", 0), DIFFICULTY_EASY, DIFFICULTY_HARD) : (Int)TheScriptEngine->getGlobalDifficulty();
}

Int OptionPreferences::getSkirmishTickRate() const
{
	for (const char *key : {"TickRate", "GameSpeed", "SkirmishTickRate"})
		if (value(key)) { const Int rate = whole(key, 0); return rate <= 0 ? BaseFps : std::clamp(rate, 5, 120); }
	return BaseFps;
}

Int OptionPreferences::getNativeSimulationRate() const
{
	const char *v = value("NativeSimulationRate");
	if (v && strcmp(v, "30") == 0) return 30;
	if (v && strcmp(v, "60") == 0) return 60;
	return TheHostApp.stepsPerSecond ? TheHostApp.stepsPerSecond : DefaultSimulationRate;
}

static AsciiString addressAsText(UnsignedInt IP) { AsciiString s; s.format("%d.%d.%d.%d", PRINTF_IP_AS_4_INTS(IP)); return s; }
void OptionPreferences::setLANIPAddress(UnsignedInt IP) { setLANIPAddress(addressAsText(IP)); }
void OptionPreferences::setOnlineIPAddress(UnsignedInt IP) { setOnlineIPAddress(addressAsText(IP)); }

UnsignedInt OptionPreferences::addressOfThisComputer(const char *key) const
{
	const char *chosen = value(key);
	IPEnumeration all;
	if (chosen)
		for (EnumeratedIP *ip = all.getAddresses(); ip; ip = ip->getNext())
			if (ip->getIPstring().compareNoCase(chosen) == 0) return ip->getIP();
	return TheGlobalData->m_defaultIP;
}
