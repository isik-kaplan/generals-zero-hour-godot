// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Common/UnicodeString.h"
#include "Common/UserPreferences.h"
#include "GameClient/ClientInstance.h"

class GameWindow;
class Image;
class WinInstanceData;

class SkirmishBattleHonors : public UserPreferences ///< SkirmishStats.ini: what the player achieved against the computer
{
public:
	SkirmishBattleHonors()
	{
		const UnsignedInt instance = rts::ClientInstance::getInstanceId();
		AsciiString name = "SkirmishStats.ini";
		if (instance > 1u) name.format("SkirmishStats_Instance%.2u.ini", instance);
		load(name);
	}

	Int getWins() const { return getInt("Wins", 0); }
	void setWins(Int n) { setInt("Wins", n); }
	Int getLosses() const { return getInt("Losses", 0); }
	void setLosses(Int n) { setInt("Losses", n); }
	Int getWinStreak() const { return getInt("WinStreak", 0); }
	void setWinStreak(Int n) { setInt("WinStreak", n); }
	Int getBestWinStreak() const { return getInt("BestWinStreak", 0); }
	void setBestWinStreak(Int n) { setInt("BestWinStreak", n); }
	Int getChallengeMedals() const { return getInt("Challenge", 0); }
	void setChallengeMedals(Int bits) { setInt("Challenge", bits); }
	Int getHonors() const { return getInt("Honors", 0); }
	void setHonors(Int bits) { setInt("Honors", getHonors() | bits); }
	Int getNumGamesLoyal() const { return getInt("LoyalGames", 0); }
	void setNumGamesLoyal(Int n) { setInt("LoyalGames", n); }
	AsciiString getLastGeneral() const { return getAsciiString("LastHouse", ""); }
	void setLastGeneral(AsciiString name) { setAsciiString("LastHouse", name); }

	Bool builtSCUD() const { return getBool("SCUD", FALSE); }
	void setBuiltSCUD() { setBool("SCUD", TRUE); }
	Bool builtParticleCannon() const { return getBool("PPC", FALSE); }
	void setBuiltParticleCannon() { setBool("PPC", TRUE); }
	Bool builtNuke() const { return getBool("Nuke", FALSE); }
	void setBuiltNuke() { setBool("Nuke", TRUE); }

	Int getEnduranceMedal(AsciiString map, Int difficulty) const { return getInt(medal(map, difficulty), 0); }
	void setEnduranceMedal(AsciiString map, Int difficulty, Int computers) { setInt(medal(map, difficulty), computers); }

	Bool getUSACampaignComplete(GameDifficulty d) const { return getInt(campaign("USACampaign", d), 0) != 0; }
	void setUSACampaignComplete(GameDifficulty d) { setInt(campaign("USACampaign", d), 1); }
	Bool getCHINACampaignComplete(GameDifficulty d) const { return getInt(campaign("CHINACampaign", d), 0) != 0; }
	void setCHINACampaignComplete(GameDifficulty d) { setInt(campaign("CHINACampaign", d), 1); }
	Bool getGLACampaignComplete(GameDifficulty d) const { return getInt(campaign("GLACampaign", d), 0) != 0; }
	void setGLACampaignComplete(GameDifficulty d) { setInt(campaign("GLACampaign", d), 1); }
	Bool getChallengeCampaignComplete(Int general, GameDifficulty d) const { return getInt(challenge(general, d), 0) != 0; }
	void setChallengeCampaignComplete(Int general, GameDifficulty d) { setInt(challenge(general, d), 1); }

private:
	static AsciiString campaign(const char *name, GameDifficulty d) { AsciiString key; key.format("%s_%d", name, (Int)d); return key; }
	static AsciiString challenge(Int general, GameDifficulty d) { AsciiString key; key.format("ChallengeCampaign%d_%d", general, (Int)d); return key; }
	static AsciiString medal(const AsciiString &map, Int difficulty) ///< with \ on every computer
	{
		AsciiString key;
		for (const char *c = map.str(); *c; ++c) key.concat(*c == '/' ? '\\' : *c);
		AsciiString number;
		number.format("_%d", difficulty);
		key.concat(number);
		return key;
	}
};

void ResetBattleHonorInsertion();
void InsertBattleHonor(GameWindow *list, const Image *image, Bool enabled, Int itemData, Int &row, Int &column, UnicodeString text = UnicodeString::TheEmptyString, Int extra = 0);
void BattleHonorTooltip(GameWindow *window, WinInstanceData *instData, UnsignedInt mouse);
