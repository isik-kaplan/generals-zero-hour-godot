/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// Coldwake: turns the words of INI files into values. Derived from EA's INI.cpp, the numbers from GeneralsX's additions to it.

#include "PreRTS.h"
#define DEFINE_DEATH_NAMES

#include "files/ini_compare.h"

#include "Common/DamageFX.h"
#include "Common/GameAudio.h"
#include "Common/Science.h"
#include "Common/SimulationValue.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/Anim2D.h"
#include "GameClient/Color.h"
#include "GameClient/FXList.h"
#include "GameClient/GameText.h"
#include "GameClient/Image.h"
#include "GameClient/ParticleSys.h"
#include "GameLogic/Armor.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/Weapon.h"

#include <cerrno>
#include <charconv>
#include <cmath>
#include <limits>

#define FIELD(name, T) \
	void INI::parse##name(INI *ini, void *instance, void *store, const void *data) \
	{ \
		ZHE_ASK_OLD(name, T); \
		T &value = *static_cast<T *>(store);
#define END }

// Numbers

template <typename T> static T outOfRange(const char *word, T limit)
{
	fprintf(stderr, "[INI] Numeric token '%s' out of range, saturating to limit\n", word);
	return limit;
}

[[noreturn]] static void notANumber(const char *word)
{
	fprintf(stderr, "[INI] Cannot parse numeric token '%s'\n", word);
	throw INI_INVALID_DATA;
}

// A number may be followed by anything, for example "1.0f". One that is too large becomes the largest one, as in EA's game.
template <typename T> static T wholeNumber(const char *word)
{
	const char *start = word + (*word == '+');
	if (start != word && *start == '-') throw INI_INVALID_DATA;
	Int64 value = 0;
	const std::errc error = std::from_chars(start, start + strlen(start), value).ec;
	using Limits = std::numeric_limits<T>;
	if (error == std::errc::result_out_of_range) return outOfRange(word, *start == '-' ? Limits::min() : Limits::max());
	if (error != std::errc{}) notANumber(word);
	if (value > (Int64)Limits::max()) return outOfRange(word, Limits::max());
	if (std::is_signed_v<T> && value < (Int64)Limits::min()) return outOfRange(word, Limits::min());
	return (T)value; // -1 for an unsigned number is the largest one
}

Int INI::scanInt(const char *word)
{
	if (files::mode == files::OLD) return oldScanInt(word);
	const Int value = wholeNumber<Int>(word);
	if (files::mode == files::COMPARE) files::sameNumber("whole number", word, value, oldScanInt(word));
	return value;
}

UnsignedInt INI::scanUnsignedInt(const char *word)
{
	if (files::mode == files::OLD) return oldScanUnsignedInt(word);
	const UnsignedInt value = wholeNumber<UnsignedInt>(word);
	if (files::mode == files::COMPARE) files::sameNumber("positive number", word, value, oldScanUnsignedInt(word));
	return value;
}

static Real realNumber(const char *word)
{
	const char *start = word + (*word == '+');
	if (start != word && *start == '-') throw INI_INVALID_DATA;
#if defined(__APPLE__) // its library cannot do this with from_chars
	char *end = nullptr;
	errno = 0;
	const double value = strtod(start, &end);
	if (end == start || (!std::isfinite(value) && errno != ERANGE)) throw INI_INVALID_DATA;
	const Real most = std::numeric_limits<Real>::max();
	return value > most ? outOfRange(word, most) : value < -most ? outOfRange(word, -most) : (Real)value;
#else
	Real value = 0;
	const std::errc error = std::from_chars(start, start + strlen(start), value).ec;
	if (error == std::errc::result_out_of_range) return strtof(word, nullptr);
	if (error != std::errc{}) notANumber(word);
	if (!std::isfinite(value)) throw INI_INVALID_DATA;
	return value;
#endif
}

Real INI::scanReal(const char *word)
{
	if (files::mode == files::OLD) return oldScanReal(word);
	const Real value = realNumber(word);
	if (files::mode == files::COMPARE) files::sameNumber("number", word, value, oldScanReal(word));
	return value;
}

Real INI::scanPercentToReal(const char *word) { return scanReal(word) / 100.0f; }
ScienceType INI::scanScience(const char *word) { return TheScienceStore->friend_lookupScience(word); }

Bool INI::scanBool(const char *word)
{
	if (stricmp(word, "yes") == 0) return TRUE;
	if (stricmp(word, "no") == 0) return FALSE;
	throw INI_INVALID_DATA;
}

Int INI::scanIndexList(const char *word, ConstCharPtrArray names)
{
	if (files::mode == files::OLD) return oldScanIndexList(word, names);
	if (!names || !names[0]) throw INI_INVALID_NAME_LIST;
	Int i = 0;
	while (names[i] && stricmp(names[i], word) != 0) ++i;
	if (!names[i]) throw INI_INVALID_DATA;
	if (files::mode == files::COMPARE) files::sameNumber("place in a list", word, i, oldScanIndexList(word, names));
	return i;
}

Int INI::scanLookupList(const char *word, ConstLookupListRecArray list)
{
	if (files::mode == files::OLD) return oldScanLookupList(word, list);
	if (!list || !list[0].name) throw INI_INVALID_NAME_LIST;
	while (list->name && stricmp(list->name, word) != 0) ++list;
	if (!list->name) throw INI_INVALID_DATA;
	return list->value;
}

static Int numberBetween(const char *word, Int least, Int most)
{
	const Int value = INI::scanInt(word);
	if (value < least || value > most) throw ERROR_BUG;
	return value;
}

FIELD(UnsignedByte, Byte) value = (Byte)numberBetween(ini->getNextToken(), 0, 255); END
FIELD(Short, Short) value = (Short)numberBetween(ini->getNextToken(), -32768, 32767); END
FIELD(UnsignedShort, UnsignedShort) value = (UnsignedShort)numberBetween(ini->getNextToken(), 0, 65535); END
FIELD(Int, Int) value = scanInt(ini->getNextToken()); END
FIELD(UnsignedInt, UnsignedInt) value = scanUnsignedInt(ini->getNextToken()); END
FIELD(Real, Real) value = scanReal(ini->getNextToken()); END
FIELD(PositiveNonZeroReal, Real)
	value = scanReal(ini->getNextToken());
	if (value <= 0.0f) throw INI_INVALID_DATA;
END
FIELD(PercentToReal, Real) value = scanPercentToReal(ini->getNextToken(getSepsPercent())); END

// Degrees become radians, seconds and milliseconds become steps of the game.
FIELD(AngleReal, Real)
	const Real radians = PI / 180.0f;
	value = scanReal(ini->getNextToken()) * radians;
END
FIELD(AngularVelocityReal, SimulationRateValue<Real>) value.setPerSecond(scanReal(ini->getNextToken()), PI / 180.0f); END
FIELD(VelocityReal, SimulationRateValue<Real>) value.setPerSecond(scanReal(ini->getNextToken())); END
FIELD(AccelerationReal, SimulationAccelerationValue<Real>) value.setPerSecond(scanReal(ini->getNextToken())); END
FIELD(DurationReal, SimulationFrameValue<Real>) value.setMilliseconds(scanReal(ini->getNextToken())); END
FIELD(DurationUnsignedInt, SimulationFrameValue<UnsignedInt>)
	// Some fields are SimulationFrameValue<Int>: the bytes are the same.
	SimulationFrameValue<UnsignedInt> duration;
	duration.setMilliseconds((Real)scanUnsignedInt(ini->getNextToken()));
	static_assert(sizeof(duration) == sizeof(SimulationFrameValue<Int>));
	memcpy(&value, &duration, sizeof(duration));
END
FIELD(DurationUnsignedShort, SimulationFrameValue<UnsignedShort>) value.setMilliseconds((Real)scanUnsignedInt(ini->getNextToken())); END

// Yes or No

FIELD(Bool, Bool) value = scanBool(ini->getNextToken()); END
FIELD(BitInInt32, UnsignedInt)
	const UnsignedInt mask = (UnsignedInt)(uintptr_t)data;
	if (scanBool(ini->getNextToken())) value |= mask; else value &= ~mask;
END

// Texts

// A text with blanks stands in quotes. EA's game has two ways to read it, and the data relies on what each does with odd cases.
AsciiString INI::getNextAsciiString()
{
	const char *word = getNextTokenOrNull();
	if (!word) return AsciiString::TheEmptyString;
	if (*word != '"') return word;
	std::string text = word + 1;
	word = getNextTokenOrNull(getSepsQuote());
	if (word)
	{
		if (word[0] && word[1] && word[1] != '\t') text += ' ';
		text += word;
	}
	else if (!text.empty() && text.back() == '"') text.pop_back();
	return text.c_str();
}

AsciiString INI::getNextQuotedAsciiString()
{
	const char *word = getNextTokenOrNull();
	if (!word) return AsciiString::TheEmptyString;
	if (*word != '"') return word;
	std::string text = word + 1;
	if (!text.empty() && text.back() == '"')
	{
		text.pop_back();
		return text.c_str();
	}
	word = getNextToken(getSepsQuote());
	if (word[0] && word[1] && word[1] != '\t') (text += ' ') += word;
	return text.c_str();
}

FIELD(AsciiString, AsciiString) value = ini->getNextAsciiString(); END
FIELD(QuotedAsciiString, AsciiString) value = ini->getNextQuotedAsciiString(); END

static void addWords(INI *ini, std::vector<AsciiString> &words, const char *seps)
{
	while (const char *word = ini->getNextTokenOrNull(seps)) words.push_back(word);
}

FIELD(AsciiStringVector, std::vector<AsciiString>) value.clear(); addWords(ini, value, getSeps()); END
FIELD(AsciiStringVectorAppend, std::vector<AsciiString>) addWords(ini, value, getSeps()); END
FIELD(SoundsList, std::vector<AsciiString>) value.clear(); addWords(ini, value, " \t,="); END

FIELD(AndTranslateLabel, UnicodeString)
	const UnicodeString text = TheGameText->fetch(ini->getNextToken());
	if (text.isEmpty()) throw INI_INVALID_DATA;
	value.set(text.str());
END

// Names from a list

FIELD(IndexList, Int) value = scanIndexList(ini->getNextToken(), (ConstCharPtrArray)data); END
FIELD(LookupList, Int) value = scanLookupList(ini->getNextToken(), (ConstLookupListRecArray)data); END
FIELD(ByteSizedIndexList, Byte)
	const Int i = scanIndexList(ini->getNextToken(), (ConstCharPtrArray)data);
	if (i > 255) throw ERROR_BUG;
	value = (Byte)i;
END

// Either "A B C", which replaces what was there, or "+A -B", which changes it, or "NONE"
static void readBits(INI *ini, UnsignedInt &bits, ConstCharPtrArray names)
{
	if (!names || !names[0]) throw INI_INVALID_NAME_LIST;
	enum { NOTHING, REPLACE, CHANGE } kind = NOTHING;
	while (const char *word = ini->getNextTokenOrNull())
	{
		if (stricmp(word, "NONE") == 0)
		{
			if (kind != NOTHING) throw INI_INVALID_NAME_LIST;
			bits = 0;
			return;
		}
		const bool changes = *word == '+' || *word == '-';
		if (kind == (changes ? REPLACE : CHANGE)) throw INI_INVALID_NAME_LIST;
		if (!changes && kind == NOTHING) bits = 0;
		kind = changes ? CHANGE : REPLACE;
		const UnsignedInt bit = 1u << INI::scanIndexList(word + changes, names);
		if (*word == '-') bits &= ~bit; else bits |= bit;
	}
}

FIELD(BitString32, UnsignedInt) readBits(ini, value, (ConstCharPtrArray)data); END
FIELD(BitString8, Byte)
	UnsignedInt bits = value;
	readBits(ini, bits, (ConstCharPtrArray)data);
	if (bits & 0xffffff00) throw ERROR_BUG;
	value = (Byte)bits;
END

// "ALL -A -B" or "NONE +A +B"
template <typename Flags, typename Change>
static Flags readFlags(INI *ini, Flags all, Flags none, ConstCharPtrArray names, Change change)
{
	Flags flags = all;
	for (const char *word = ini->getNextToken(); word; word = ini->getNextTokenOrNull())
	{
		if (stricmp(word, "ALL") == 0) flags = all;
		else if (stricmp(word, "NONE") == 0) flags = none;
		else if (*word == '+' || *word == '-') flags = change(flags, INI::scanIndexList(word + 1, names), *word == '+');
		else throw INI_UNKNOWN_TOKEN;
	}
	return flags;
}

FIELD(DamageTypeFlags, DamageTypeFlags)
	value = readFlags(ini, DAMAGE_TYPE_FLAGS_ALL, DAMAGE_TYPE_FLAGS_NONE, DamageTypeFlags::getBitNames(),
		[](DamageTypeFlags f, Int i, bool on) { return on ? setDamageTypeFlag(f, (DamageType)i) : clearDamageTypeFlag(f, (DamageType)i); });
END
FIELD(DeathTypeFlags, DeathTypeFlags)
	value = readFlags<DeathTypeFlags>(ini, DEATH_TYPE_FLAGS_ALL, DEATH_TYPE_FLAGS_NONE, TheDeathNames,
		[](DeathTypeFlags f, Int i, bool on) { return on ? setDeathTypeFlag(f, (DeathType)i) : clearDeathTypeFlag(f, (DeathType)i); });
END
FIELD(VeterancyLevelFlags, VeterancyLevelFlags)
	value = readFlags<VeterancyLevelFlags>(ini, VETERANCY_LEVEL_FLAGS_ALL, VETERANCY_LEVEL_FLAGS_NONE, TheVeterancyNames,
		[](VeterancyLevelFlags f, Int i, bool on) { return on ? setVeterancyLevelFlag(f, (VeterancyLevel)i) : clearVeterancyLevelFlag(f, (VeterancyLevel)i); });
END

// Colours and places: "R:255 G:0 B:10" and "X:1.5 Y:2 Z:0"

static Int colorPart(const char *word)
{
	const Int value = INI::scanInt(word);
	if (value < 0 || value > 255) throw INI_INVALID_DATA;
	return value;
}

static RGBAColorInt readColor(INI *ini) // without A it is 255
{
	Int parts[4] = {0, 0, 0, 255};
	static const char *const names[4] = {"R", "G", "B", "A"};
	for (Int i = 0; i < 4; ++i)
	{
		const char *word = ini->getNextTokenOrNull(INI::getSepsColon());
		if (!word && i == 3) break;
		if (!word || stricmp(word, names[i]) != 0) throw INI_INVALID_DATA;
		parts[i] = colorPart(ini->getNextToken(INI::getSepsColon()));
	}
	RGBAColorInt color;
	color.red = parts[0]; color.green = parts[1]; color.blue = parts[2]; color.alpha = parts[3];
	return color;
}

FIELD(RGBColor, RGBColor)
	const Int red = colorPart(ini->getNextSubToken("R")), green = colorPart(ini->getNextSubToken("G")), blue = colorPart(ini->getNextSubToken("B"));
	value.red = (Real)red / 255.0f;
	value.green = (Real)green / 255.0f;
	value.blue = (Real)blue / 255.0f;
END
FIELD(RGBAColorInt, RGBAColorInt) value = readColor(ini); END
FIELD(ColorInt, Color)
	const RGBAColorInt c = readColor(ini);
	value = GameMakeColor(c.red, c.green, c.blue, c.alpha);
END
FIELD(Coord3D, Coord3D)
	value.x = scanReal(ini->getNextSubToken("X"));
	value.y = scanReal(ini->getNextSubToken("Y"));
	value.z = scanReal(ini->getNextSubToken("Z"));
END
FIELD(Coord2D, Coord2D)
	value.x = scanReal(ini->getNextSubToken("X"));
	value.y = scanReal(ini->getNextSubToken("Y"));
END
FIELD(ICoord2D, ICoord2D)
	value.x = scanInt(ini->getNextSubToken("X"));
	value.y = scanInt(ini->getNextSubToken("Y"));
END

FIELD(GameClientRandomVariable, GameClientRandomVariable) // "low high [distribution]"
	const Real low = scanReal(ini->getNextToken()), high = scanReal(ini->getNextToken());
	const char *word = ini->getNextTokenOrNull();
	value.setRange(low, high, word ? (GameClientRandomVariable::DistributionType)scanIndexList(word, GameClientRandomVariable::DistributionTypeNames) : GameClientRandomVariable::UNIFORM);
END

// Names of other things. One that does not exist becomes "nothing".

FIELD(MappedImage, const Image *)
	const char *name = ini->getNextToken();
	if (TheMappedImageCollection) value = TheMappedImageCollection->findImageByName(name);
END
FIELD(Anim2DTemplate, Anim2DTemplate *)
	const char *name = ini->getNextToken();
	if (!TheAnim2DCollection) throw INI_UNKNOWN_ERROR;
	value = TheAnim2DCollection->findTemplate(name);
END
FIELD(ThingTemplate, const ThingTemplate *)
	const char *name = ini->getNextToken();
	if (!TheThingFactory) throw ERROR_BUG;
	value = stricmp(name, "None") == 0 ? nullptr : TheThingFactory->findTemplate(name);
END
FIELD(ArmorTemplate, const ArmorTemplate *)
	const char *name = ini->getNextToken();
	value = stricmp(name, "None") == 0 ? nullptr : TheArmorStore->findArmorTemplate(name);
END
FIELD(DamageFX, const DamageFX *)
	const char *name = ini->getNextToken();
	value = stricmp(name, "None") == 0 ? nullptr : TheDamageFXStore->findDamageFX(name);
END
FIELD(WeaponTemplate, const WeaponTemplate *) value = TheWeaponStore->findWeaponTemplate(ini->getNextToken()); END
FIELD(FXList, const FXList *) value = TheFXListStore->findFXList(ini->getNextToken()); END
FIELD(ParticleSystemTemplate, const ParticleSystemTemplate *) value = TheParticleSystemManager->findTemplate(ini->getNextToken()); END
FIELD(ObjectCreationList, const ObjectCreationList *) value = TheObjectCreationListStore->findObjectCreationList(ini->getNextToken()); END
FIELD(UpgradeTemplate, const UpgradeTemplate *)
	const char *name = ini->getNextToken();
	if (!TheUpgradeCenter) throw ERROR_BUG;
	value = TheUpgradeCenter->findUpgrade(name);
END
FIELD(SpecialPowerTemplate, const SpecialPowerTemplate *)
	const char *name = ini->getNextToken();
	if (!TheSpecialPowerStore) throw ERROR_BUG;
	value = TheSpecialPowerStore->findSpecialPowerTemplate(name);
END
FIELD(Science, ScienceType)
	const char *name = ini->getNextToken();
	if (!TheScienceStore) throw ERROR_BUG;
	value = scanScience(name);
END
FIELD(ScienceVector, ScienceVec)
	value.clear();
	while (const char *name = ini->getNextTokenOrNull())
	{
		if (stricmp(name, "None") == 0) { value.clear(); return; }
		value.push_back(scanScience(name));
	}
END

// Sounds. They are not compared as values, only their names, as words.

void INI::parseDynamicAudioEventRTS(INI *ini, void *instance, void *store, const void *data)
{
	if (files::mode == files::OLD) { oldParseDynamicAudioEventRTS(ini, instance, store, data); return; }
	RefCountPtr<DynamicAudioEventRTS> &sound = *static_cast<RefCountPtr<DynamicAudioEventRTS> *>(store);
	const char *name = ini->getNextToken();
	if (stricmp(name, "NoSound") == 0) { sound.Clear(); return; }
	if (!sound) sound = Create_No_Add_Ref(newInstance(DynamicAudioEventRTS));
	sound->setEventName(name);
	TheAudio->getInfoForAudioEvent(sound.Peek());
}

void INI::parseAudioEventRTS(INI *ini, void *instance, void *store, const void *data)
{
	if (files::mode == files::OLD) { oldParseAudioEventRTS(ini, instance, store, data); return; }
	AudioEventRTS *sound = static_cast<AudioEventRTS *>(store);
	const char *name = ini->getNextToken();
	if (stricmp(name, "NoSound") != 0) sound->setEventName(name);
	TheAudio->getInfoForAudioEvent(sound);
}
