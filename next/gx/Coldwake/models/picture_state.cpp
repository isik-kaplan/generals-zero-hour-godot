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
// Coldwake: reads what the rules say about the pictures of units, finds the bones, and which situation fits. Derived from EA's W3DModelDraw.cpp.
#define DEFINE_W3DANIMMODE_NAMES
#define DEFINE_WEAPONSLOTTYPE_NAMES
#include <windows.h>
#include "models/models.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/ParticleSys.h"
#include "GameLogic/FPUControl.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/WeaponSet.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "WW3D2/hanim.h"
#include "WW3D2/hlod.h"
#include "Common/BitFlagsIO.h"

#if defined(RTS_DEBUG) || defined(DEBUG_CRASHING)
extern AsciiString TheThingTemplateBeingParsedName;
#endif

bool models::rulesRun()
{
	return (TheGameLogic && TheGameLogic->isInGameLogicUpdate()) || (TheGameState && TheGameState->isInLoadGame());
}

// ---- one situation

HAnimClass *W3DAnimationInfo::getAnimHandle() const
{
	HAnimClass *motion = W3DDisplay::m_assetManager->Get_HAnim(m_name.str());
	DEBUG_ASSERTCRASH(motion, ("*** ASSET ERROR: animation %s not found", m_name.str()));
	if (motion && m_naturalDurationInMsec < 0) m_naturalDurationInMsec = motion->Get_Num_Frames() * 1000.0f / motion->Get_Frame_Rate();
	return motion;
}

void ModelConditionInfo::addPublicBone(const AsciiString &boneName) const
{
	if (boneName.isEmpty() || boneName.isNone()) return;
	AsciiString name = boneName;
	name.toLower();
	for (const AsciiString &known : m_publicBones) if (known == name) return;
	m_publicBones.push_back(name);
}

Bool ModelConditionInfo::matchesMode(Bool night, Bool snowy) const
{
	for (const ModelConditionFlags &f : m_conditionsYesVec) if (f.test(MODELCONDITION_NIGHT) == night && f.test(MODELCONDITION_SNOW) == snowy) return TRUE;
	return FALSE;
}

const Matrix3D *ModelConditionInfo::findPristineBone(NameKeyType boneName, Int *boneIndex) const
{
	DEBUG_ASSERTCRASH(m_validStuff & PRISTINE_BONES_VALID, ("*** ASSET ERROR: bones are not valid"));
	if (boneIndex) *boneIndex = 0;
	if (!(m_validStuff & PRISTINE_BONES_VALID) || boneName == NAMEKEY_INVALID) return nullptr;
	const PristineBoneInfo *it = std::lower_bound(m_pristineBones.begin(), m_pristineBones.end(), boneName, [](const PristineBoneInfo &b, NameKeyType name) { return b.name < name; });
	if (it == m_pristineBones.end() || it->name != boneName) return nullptr;
	if (boneIndex) *boneIndex = it->boneIndex;
	return &it->mtx;
}

Bool ModelConditionInfo::findPristineBonePos(NameKeyType boneName, Coord3D &pos) const
{
	const Matrix3D *place = findPristineBone(boneName, nullptr);
	if (!place) { pos.zero(); return FALSE; }
	pos.set(place->Get_X_Translation(), place->Get_Y_Translation(), place->Get_Z_Translation());
	return TRUE;
}

// Would both find the same bones? The same model, in the same frame of the same animation, asked for the same names.
Bool ModelConditionInfo::sameModel(const ModelConditionInfo &other) const
{
	const auto motion = [](const ModelConditionInfo &i) { return i.m_animations.empty() ? AsciiString::TheEmptyString : i.m_animations.front().getName(); };
	if (m_modelName != other.m_modelName || ((m_flags ^ other.m_flags) >> models::PRISTINE_IN_LAST_FRAME & 1) || m_animations.empty() != other.m_animations.empty() || motion(*this) != motion(other)) return FALSE;
	return m_publicBones.shares(other.m_publicBones) || (m_publicBones.size() == other.m_publicBones.size() && std::equal(m_publicBones.begin(), m_publicBones.end(), other.m_publicBones.begin()));
}

const ModelConditionInfo *ModelConditionInfo::findTwin(Real scale, const W3DModelDrawModuleData &data) const
{
	const auto fits = [&](const ModelConditionInfo &other) { return &other != this && (other.m_validStuff & PRISTINE_BONES_VALID) && other.m_bonesPlain && other.m_bonesScale == scale && sameModel(other); };
	for (const ModelConditionInfo &other : data.m_conditionStates) if (fits(other)) return &other;
	for (const auto &other : data.m_transitionMap) if (fits(other.second)) return &other.second;
	return nullptr;
}

// Bones with this name, with this name and 01, 02 ...; if there is none, parts of the model with such names.
static void findNamed(RenderObjClass *model, const AsciiString &wanted, std::vector<PristineBoneInfo> &found)
{
	const auto add = [&found](const AsciiString &name, Int bone, const Matrix3D &place)
	{
		const NameKeyType key = NAMEKEY(name);
		const auto at = std::lower_bound(found.begin(), found.end(), key, [](const PristineBoneInfo &b, NameKeyType k) { return b.name < k; });
		if (at != found.end() && at->name == key) *at = {key, bone, place}; else found.insert(at, {key, bone, place});
	};
	const auto addBone = [&](const AsciiString &name)
	{
		const Int bone = name.isEmpty() || name.isNone() ? 0 : model->Get_Bone_Index(name.str());
		if (bone) add(name, bone, model->Get_Bone_Transform(bone));
		return bone != 0;
	};
	const auto addPart = [&](const AsciiString &name)
	{
		int at = 0;
		RenderObjClass *part = name.isEmpty() || name.isNone() ? nullptr : model->Get_Sub_Object_By_Name(name.str(), &at);
		if (!part) return false;
		add(name, model->Get_Sub_Object_Bone_Index(0, at), part->Get_Transform());
		part->Release_Ref();
		return true;
	};
	AsciiString base = wanted, name;
	base.toLower();
	setFPMode();
	const auto addAll = [&](const auto &addOne)
	{
		bool any = addOne(base);
		for (Int i = 1; i <= 99; ++i)
		{
			name.format("%s%02d", base.str(), i);
			if (!addOne(name)) break;
			any = true;
		}
		return any;
	};
	if (!addAll(addBone)) addAll(addPart);
}

void ModelConditionInfo::findBones(RenderObjClass *robj, Real scale, const ModelConditionInfo *twin) const
{
	if (m_validStuff & PRISTINE_BONES_VALID) return;
	m_pristineBones.clear();
	if (!models::rulesRun()) return;
	setFPMode();
	m_validStuff |= PRISTINE_BONES_VALID;
	m_bonesPlain = !robj; m_bonesScale = scale;
	if (!robj && m_modelName.isEmpty()) return;
	if (twin)
	{
		if (!m_animations.empty()) if (HAnimClass *motion = m_animations.front().getAnimHandle()) motion->Release_Ref(); // its length is asked for later
		m_pristineBones = twin->m_pristineBones;
		return;
	}
	RenderObjClass *model = robj;
	if (!model)
	{
		model = W3DDisplay::m_assetManager->Create_Render_Obj(m_modelName.str(), scale, 0);
		DEBUG_ASSERTCRASH(model, ("*** ASSET ERROR: Model %s not found!", m_modelName.str()));
		if (!model) return;
	}

	const Matrix3D placeBefore = model->Get_Transform();
	HLodClass *figure = model->Class_ID() == RenderObjClass::CLASSID_HLOD ? (HLodClass *)model : nullptr;
	float frame = 0, speed = 1; int frames = 0, mode = 0;
	HAnimClass *before = figure ? figure->Peek_Animation_And_Info(frame, frames, mode, speed) : nullptr;
	HAnimClass *motion = m_animations.empty() ? before : m_animations.front().getAnimHandle();
	if (motion)
	{
		if (m_animations.empty()) motion->Add_Ref();
		model->Set_Animation(motion, m_flags >> models::PRISTINE_IN_LAST_FRAME & 1 ? motion->Get_Num_Frames() - 1 : 0, RenderObjClass::ANIM_MODE_MANUAL);
		motion->Release_Ref();
	}
	Matrix3D place(true);
	place.Scale(scale); // it is in the bones, not only in the size of the parts
	model->Set_Transform(place);

	std::vector<PristineBoneInfo> found;
	if (TheGlobalData) for (const AsciiString &name : TheGlobalData->m_standardPublicBones) findNamed(model, name, found);
	for (const AsciiString &name : m_publicBones) findNamed(model, name, found);
	if (!found.empty()) { found.shrink_to_fit(); m_pristineBones.change().swap(found); }

	model->Set_Transform(placeBefore);
	if (before) { model->Set_Animation(before, frame, mode); figure->Set_Animation_Frame_Rate_Multiplier(speed); }
	if (!robj) model->Release_Ref();
}

void ModelConditionInfo::findTurrets() const
{
	if (m_validStuff & TURRETS_VALID) return;
	setFPMode();
	const bool may = models::rulesRun();
	for (TurretInfo &t : m_turrets)
	{
		t.m_turretAngleBone = t.m_turretPitchBone = 0;
		if (!may || m_modelName.isEmpty()) continue;
		if (t.m_turretAngleNameKey != NAMEKEY_INVALID) findPristineBone(t.m_turretAngleNameKey, &t.m_turretAngleBone);
		if (t.m_turretPitchNameKey != NAMEKEY_INVALID) findPristineBone(t.m_turretPitchNameKey, &t.m_turretPitchBone);
	}
	if (may) m_validStuff |= TURRETS_VALID;
}

void ModelConditionInfo::findBarrels(const ModelConditionInfo *twin) const
{
	if ((m_validStuff & BARRELS_VALID) || !models::rulesRun()) return;
	setFPMode();
	for (int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
	{
		const AsciiString &fx = m_weaponFireFXBoneName[slot], &recoil = m_weaponRecoilBoneName[slot], &flash = m_weaponMuzzleFlashName[slot], &launch = m_weaponProjectileLaunchBoneName[slot];
		if (twin && (twin->m_validStuff & BARRELS_VALID) && fx == twin->m_weaponFireFXBoneName[slot] && recoil == twin->m_weaponRecoilBoneName[slot] && flash == twin->m_weaponMuzzleFlashName[slot] && launch == twin->m_weaponProjectileLaunchBoneName[slot])
		{
			m_weaponBarrelInfoVec[slot] = twin->m_weaponBarrelInfoVec[slot];
			m_hasRecoilBonesOrMuzzleFlashes[slot] = twin->m_hasRecoilBonesOrMuzzleFlashes[slot];
			continue;
		}
		m_weaponBarrelInfoVec[slot].clear();
		m_hasRecoilBonesOrMuzzleFlashes[slot] = FALSE;
		if (fx.isEmpty() && recoil.isEmpty() && flash.isEmpty() && launch.isEmpty()) continue;

		// number 0: the names as they are. The order of the questions counts, each new name gets the next number for the whole game.
		const auto find = [this](const AsciiString &name, Int number, Int &bone) -> const Matrix3D *
		{
			bone = 0;
			if (name.isEmpty()) return nullptr;
			if (!number) return findPristineBone(NAMEKEY(name), &bone);
			char text[256];
			snprintf(text, ARRAY_SIZE(text), "%s%02d", name.str(), number);
			return findPristineBone(NAMEKEY(text), &bone);
		};
		const auto add = [this, slot](const WeaponBarrelInfo &barrel)
		{
			m_weaponBarrelInfoVec[slot].push_back(barrel);
			if (barrel.m_recoilBone || barrel.m_muzzleFlashBone) m_hasRecoilBonesOrMuzzleFlashes[slot] = TRUE;
		};
		Int fxBefore = 0, launchBone;
		for (Int i = 1; i <= 99; ++i)
		{
			WeaponBarrelInfo barrel;
			find(recoil, i, barrel.m_recoilBone);
			find(flash, i, barrel.m_muzzleFlashBone);
			find(fx, i, barrel.m_fxBone);
			if (fx.isNotEmpty() && !barrel.m_fxBone && barrel.m_muzzleFlashBone) barrel.m_fxBone = fxBefore; // several flashes can share one
			if (const Matrix3D *place = find(launch, i, launchBone)) barrel.m_projectileOffsetMtx = *place;
			if (!barrel.m_fxBone && !barrel.m_recoilBone && !barrel.m_muzzleFlashBone && !launchBone) break;
			add(barrel);
			fxBefore = barrel.m_fxBone;
		}
		if (!m_weaponBarrelInfoVec[slot].empty()) continue;
		WeaponBarrelInfo barrel;
		find(recoil, 0, barrel.m_recoilBone);
		find(flash, 0, barrel.m_muzzleFlashBone);
		const Matrix3D *place = find(launch, 0, launchBone);
		if (place) barrel.m_projectileOffsetMtx = *place;
		find(fx, 0, barrel.m_fxBone);
		if (barrel.m_fxBone || barrel.m_recoilBone || barrel.m_muzzleFlashBone || place) add(barrel);
		DEBUG_ASSERTCRASH(m_modelName.isEmpty() || !m_weaponBarrelInfoVec[slot].empty(), ("*** ASSET ERROR: No fx bone named '%s' found in model %s!", fx.str(), m_modelName.str()));
	}
	m_validStuff |= BARRELS_VALID;
}

void ModelConditionInfo::validate(RenderObjClass *robj, Real scale, const W3DModelDrawModuleData &data) const
{
	enum { ALL = PRISTINE_BONES_VALID | TURRETS_VALID | BARRELS_VALID | PUBLIC_BONES_VALID };
	if ((m_validStuff & ALL) == ALL) return;
	if (models::mode == models::OLD) { oldValidateStuff(robj, scale, data.m_extraPublicBones); return; }
	std::unique_ptr<ModelConditionInfo> old;
	if (models::mode == models::COMPARE) { old.reset(new ModelConditionInfo(*this)); old->oldValidateStuff(robj, scale, data.m_extraPublicBones); }
	const bool may = models::rulesRun();
	if (may && !(m_validStuff & PUBLIC_BONES_VALID))
	{
		for (const AsciiString &name : data.m_extraPublicBones) addPublicBone(name);
		m_validStuff |= PUBLIC_BONES_VALID;
	}
	const ModelConditionInfo *twin = may && !robj && !(m_validStuff & PRISTINE_BONES_VALID) ? findTwin(scale, data) : nullptr;
	findBones(robj, scale, twin);
	findTurrets();
	findBarrels(twin);
	if (old) sameAs(*old);
}

void ModelConditionInfo::sameAs(const ModelConditionInfo &old) const
{
	const char *name = m_modelName.str();
	if (m_validStuff != old.m_validStuff) models::differs("%s: what is known: %d, before %d", name, m_validStuff, old.m_validStuff);
	if (m_pristineBones.size() != old.m_pristineBones.size()) models::differs("%s: %d bones with names, before %d", name, (int)m_pristineBones.size(), (int)old.m_pristineBones.size());
	for (size_t i = 0; i < m_pristineBones.size(); ++i)
	{
		const PristineBoneInfo &a = m_pristineBones[i], &b = old.m_pristineBones[i];
		if (a.name != b.name || a.boneIndex != b.boneIndex || !models::sameBits(&a.mtx, &b.mtx, sizeof a.mtx)) models::differs("%s: bone %s", name, KEYNAME(b.name).str());
	}
	for (int t = 0; t < MAX_TURRETS; ++t) if (!models::sameBits(&m_turrets[t], &old.m_turrets[t], sizeof(TurretInfo))) models::differs("%s: turret %d", name, t);
	for (int s = 0; s < WEAPONSLOT_COUNT; ++s)
	{
		const WeaponBarrelInfoVec &a = m_weaponBarrelInfoVec[s], &b = old.m_weaponBarrelInfoVec[s];
		if (a.size() != b.size() || m_hasRecoilBonesOrMuzzleFlashes[s] != old.m_hasRecoilBonesOrMuzzleFlashes[s]) models::differs("%s: weapon %d has %d barrels, before %d", name, s, (int)a.size(), (int)b.size());
		for (size_t i = 0; i < a.size(); ++i) if (!models::sameBits(&a[i], &b[i], sizeof(WeaponBarrelInfo))) models::differs("%s: barrel %d of weapon %d", name, (int)i, s);
	}
	++models::compared[models::STATES];
}

// ---- all situations of a unit

void W3DModelDrawModuleData::validateStuffForTimeAndWeather(const Drawable *draw, Bool night, Bool snowy) const
{
	if (!models::rulesRun()) return;
	const Int mode = 1 << ((night ? 1 : 0) + (snowy ? 2 : 0));
	if (m_validated & mode) return;
	m_validated |= mode;
	for (const ModelConditionInfo &state : m_conditionStates)
		if (state.matchesMode(FALSE, FALSE) || state.matchesMode(night, snowy)) state.validate(nullptr, draw->getScale(), *this);
	for (const auto &change : m_transitionMap)
	{
		const auto reached = [&](NameKeyType key) { for (const ModelConditionInfo &state : m_conditionStates) if (state.m_transitionKey == key && state.matchesMode(night, snowy)) return true; return false; };
		if (reached(recoverSrcState(change.first)) && reached(recoverDstState(change.first))) change.second.validate(nullptr, draw->getScale(), *this);
	}
}

// Most of the wanted flags, and among equals the fewest that are not wanted. The first one wins, but its own list of flags is searched from the end.
const ModelConditionInfo *W3DModelDrawModuleData::findBestInfo(const ModelConditionFlags &c) const
{
	ModelConditionFlags wanted = c;
	wanted.clear(m_ignoreConditionStates);
	if (models::mode == models::OLD) return m_conditionStateMap.findBestInfo(m_conditionStates, wanted);
	const ModelConditionInfo *best = nullptr;
	const auto known = m_answers.find(wanted);
	if (known != m_answers.end()) best = &m_conditionStates[known->second];
	else
	{
		Int most = 0, least = 999;
		for (const ModelConditionInfo &state : m_conditionStates) for (Int i = state.getConditionsYesCount(); i-- > 0;)
		{
			const ModelConditionFlags &has = state.getNthConditionsYes(i);
			const Int fits = wanted.countIntersection(has), extra = wanted.countInverseIntersection(has);
			if (fits < most || (fits == most && extra >= least)) continue;
			best = &state; most = fits; least = extra;
		}
		DEBUG_ASSERTCRASH(best, ("no suitable match for criteria was found!"));
		if (best) m_answers[wanted] = (UnsignedInt)(best - m_conditionStates.data());
	}
	if (models::mode == models::COMPARE && best != m_conditionStateMap.findBestInfo(m_conditionStates, wanted)) models::differs("which situation fits, model %s", best ? best->m_modelName.str() : "none");
	return best;
}

void W3DModelDrawModuleData::preloadAssets(TimeOfDay, Real) const
{
	for (const ModelConditionInfo &state : m_conditionStates) if (state.m_modelName.isNotEmpty()) TheDisplay->preloadModelAssets(state.m_modelName);
}

AsciiString W3DModelDrawModuleData::getBestModelNameForWB(const ModelConditionFlags &c) const
{
	const ModelConditionInfo *info = findBestInfo(c);
	return info ? info->m_modelName : AsciiString::TheEmptyString;
}

const Vector3 *W3DModelDrawModuleData::getAttachToDrawableBoneOffset(const Drawable *draw) const
{
	if (m_attachToDrawableBone.isEmpty()) return nullptr;
	if (!m_attachToDrawableBoneOffsetValid)
	{
		Matrix3D place;
		if (draw->getPristineBonePositions(m_attachToDrawableBone.str(), 0, nullptr, &place, 1) == 1) m_attachToDrawableBoneOffset = place.Get_Translation();
		else m_attachToDrawableBoneOffset.Set(0, 0, 0);
		m_attachToDrawableBoneOffsetValid = true;
	}
	return &m_attachToDrawableBoneOffset;
}

// For the checksum of the rules.
void W3DModelDrawModuleData::xfer(Xfer *x)
{
	const XferVersion current = 1;
	XferVersion version = current;
	x->xferVersion(&version, current);
	for (ModelConditionInfo &info : m_conditionStates)
	{
		x->xferByte(&info.m_validStuff);
#if defined(RTS_DEBUG)
		x->xferAsciiString(&info.m_description);
#endif
		if (!info.m_validStuff) continue;
		for (PristineBoneInfo bone : info.m_pristineBones) { x->xferInt(&bone.boneIndex); x->xferUser(&bone.mtx, sizeof(Matrix3D)); }
		for (ModelConditionInfo::TurretInfo &t : info.m_turrets) { x->xferInt(&t.m_turretAngleBone); x->xferInt(&t.m_turretPitchBone); }
		for (const auto &slot : info.m_weaponBarrelInfoVec) for (ModelConditionInfo::WeaponBarrelInfo barrel : slot) x->xferUser(&barrel.m_projectileOffsetMtx, sizeof(Matrix3D));
	}
}

// ---- the text of the rules

namespace
{
enum Kind { NORMAL_STATE, DEFAULT_STATE, TRANSITION_STATE, ALIAS_STATE };
enum { FROM_DEFAULT = 1, HAS_NORMAL = 2, HAS_IDLE = 4 }; // m_iniReadFlags

const char *const s_flagNames[] = {"RANDOMSTART", "START_FRAME_FIRST", "START_FRAME_LAST", "ADJUST_HEIGHT_BY_CONSTRUCTION_PERCENT", "PRISTINE_BONE_POS_IN_FINAL_FRAME", "MAINTAIN_FRAME_ACROSS_STATES",
	"RESTART_ANIM_WHEN_COMPLETE", "MAINTAIN_FRAME_ACROSS_STATES2", "MAINTAIN_FRAME_ACROSS_STATES3", "MAINTAIN_FRAME_ACROSS_STATES4", nullptr};

AsciiString nextName(INI *ini) { AsciiString name = ini->getNextAsciiString(); name.toLower(); return name; }
AsciiString nextWord(INI *ini) { AsciiString name = ini->getNextToken(); name.toLower(); return name; }

void readName(INI *ini, void *, void *store, const void *) { *(AsciiString *)store = nextName(ini); }

void readAnimation(INI *ini, void *instance, void *, const void *idle)
{
	ModelConditionInfo &state = *(ModelConditionInfo *)instance;
	const AsciiString name = nextName(ini);
	const char *distance = ini->getNextTokenOrNull();
	const W3DAnimationInfo motion(name, idle != nullptr, distance ? INI::scanReal(distance) : 0);
	const char *times = ini->getNextTokenOrNull();
	if (state.m_iniReadFlags & FROM_DEFAULT)
	{
		state.m_iniReadFlags &= ~(FROM_DEFAULT | HAS_NORMAL | HAS_IDLE);
		state.m_animations.clear();
	}
	state.m_iniReadFlags |= idle ? HAS_IDLE : HAS_NORMAL;
	if (name.isEmpty() || name.isNone()) { if (times) INI::scanInt(times); return; }
	state.m_animations.insert(state.m_animations.end(), std::max(times ? INI::scanInt(times) : 1, 1), motion);
}

void readParts(INI *ini, void *, void *store, const void *hide)
{
	auto &parts = *(models::Few<ModelConditionInfo::HideShowSubObjInfo> *)store;
	AsciiString name = nextName(ini);
	if (name.isNone()) { parts.clear(); return; }
	for (; name.isNotEmpty(); name = nextName(ini))
	{
		size_t i = 0;
		while (i < parts.size() && stricmp(parts[i].subObjName.str(), name.str()) != 0) ++i;
		if (i < parts.size()) parts.change()[i].hide = hide != nullptr; else parts.push_back({name, hide != nullptr});
	}
}

void readWeaponBone(INI *ini, void *instance, void *store, const void *)
{
	AsciiString &name = ((AsciiString *)store)[INI::scanIndexList(ini->getNextToken(), TheWeaponSlotTypeNames)];
	name = nextName(ini);
	if (name.isNone()) name.clear();
	((ModelConditionInfo *)instance)->addPublicBone(name);
}

void readParticleBone(INI *ini, void *instance, void *, const void *)
{
	ParticleSysBoneInfo info;
	info.boneName = nextName(ini);
	ini->parseParticleSystemTemplate(ini, instance, &info.particleSystemTemplate, nullptr);
	((ModelConditionInfo *)instance)->m_particleSysBones.push_back(info);
}

void readSpeeds(INI *ini, void *instance, void *, const void *)
{
	ModelConditionInfo &state = *(ModelConditionInfo *)instance;
	state.m_animMinSpeedFactor = INI::scanReal(ini->getNextToken());
	state.m_animMaxSpeedFactor = INI::scanReal(ini->getNextToken());
}

void readKey(INI *ini, void *, void *store, const void *) { *(NameKeyType *)store = NAMEKEY(nextWord(ini).str()); }

void readBoneKey(INI *ini, void *instance, void *store, const void *)
{
	const AsciiString name = nextWord(ini);
	((ModelConditionInfo *)instance)->addPublicBone(name);
	*(NameKeyType *)store = name.isEmpty() || name.isNone() ? NAMEKEY_INVALID : NAMEKEY(name.str());
}

void fail(const char *why)
{
	(void)why;
	DEBUG_CRASH(("*** ASSET ERROR: %s (%s)", why, TheThingTemplateBeingParsedName.str()));
	throw INI_INVALID_DATA;
}
}

void W3DModelDrawModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	ModuleData::buildFieldParse(p);
	static const FieldParse fields[] =
	{
		{"InitialRecoilSpeed", INI::parseVelocityReal, nullptr, offsetof(W3DModelDrawModuleData, m_initialRecoil)},
		{"MaxRecoilDistance", INI::parseReal, nullptr, offsetof(W3DModelDrawModuleData, m_maxRecoil)},
		{"RecoilDamping", INI::parseReal, nullptr, offsetof(W3DModelDrawModuleData, m_recoilDamping)},
		{"RecoilSettleSpeed", INI::parseVelocityReal, nullptr, offsetof(W3DModelDrawModuleData, m_recoilSettle)},
		{"OkToChangeModelColor", INI::parseBool, nullptr, offsetof(W3DModelDrawModuleData, m_okToChangeModelColor)},
		{"AnimationsRequirePower", INI::parseBool, nullptr, offsetof(W3DModelDrawModuleData, m_animationsRequirePower)},
		{"ParticlesAttachedToAnimatedBones", INI::parseBool, nullptr, offsetof(W3DModelDrawModuleData, m_particlesAttachedToAnimatedBones)},
		{"MinLODRequired", INI::parseStaticGameLODLevel, nullptr, offsetof(W3DModelDrawModuleData, m_minLODRequired)},
		{"ProjectileBoneFeedbackEnabledSlots", INI::parseBitString32, TheWeaponSlotTypeNames, offsetof(W3DModelDrawModuleData, m_projectileBoneFeedbackEnabledSlots)},
		{"DefaultConditionState", parseConditionState, (void *)DEFAULT_STATE, 0},
		{"ConditionState", parseConditionState, (void *)NORMAL_STATE, 0},
		{"AliasConditionState", parseConditionState, (void *)ALIAS_STATE, 0},
		{"TransitionState", parseConditionState, (void *)TRANSITION_STATE, 0},
		{"TrackMarks", readName, nullptr, offsetof(W3DModelDrawModuleData, m_trackFile)},
		{"ExtraPublicBone", INI::parseAsciiStringVectorAppend, nullptr, offsetof(W3DModelDrawModuleData, m_extraPublicBones)},
		{"AttachToBoneInAnotherModule", readName, nullptr, offsetof(W3DModelDrawModuleData, m_attachToDrawableBone)},
		{"IgnoreConditionStates", ModelConditionFlags::parseFromINI, nullptr, offsetof(W3DModelDrawModuleData, m_ignoreConditionStates)},
		{"ReceivesDynamicLights", INI::parseBool, nullptr, offsetof(W3DModelDrawModuleData, m_receivesDynamicLights)},
		{nullptr, nullptr, nullptr, 0}
	};
	p.add(fields);
}

void W3DModelDrawModuleData::parseConditionState(INI *ini, void *instance, void *, const void *userData)
{
	static const FieldParse fields[] =
	{
		{"Model", readName, nullptr, offsetof(ModelConditionInfo, m_modelName)},
		{"Turret", readBoneKey, nullptr, offsetof(ModelConditionInfo, m_turrets[0].m_turretAngleNameKey)},
		{"TurretArtAngle", INI::parseAngleReal, nullptr, offsetof(ModelConditionInfo, m_turrets[0].m_turretArtAngle)},
		{"TurretPitch", readBoneKey, nullptr, offsetof(ModelConditionInfo, m_turrets[0].m_turretPitchNameKey)},
		{"TurretArtPitch", INI::parseAngleReal, nullptr, offsetof(ModelConditionInfo, m_turrets[0].m_turretArtPitch)},
		{"AltTurret", readBoneKey, nullptr, offsetof(ModelConditionInfo, m_turrets[1].m_turretAngleNameKey)},
		{"AltTurretArtAngle", INI::parseAngleReal, nullptr, offsetof(ModelConditionInfo, m_turrets[1].m_turretArtAngle)},
		{"AltTurretPitch", readBoneKey, nullptr, offsetof(ModelConditionInfo, m_turrets[1].m_turretPitchNameKey)},
		{"AltTurretArtPitch", INI::parseAngleReal, nullptr, offsetof(ModelConditionInfo, m_turrets[1].m_turretArtPitch)},
		{"ShowSubObject", readParts, nullptr, offsetof(ModelConditionInfo, m_hideShowVec)},
		{"HideSubObject", readParts, (void *)1, offsetof(ModelConditionInfo, m_hideShowVec)},
		{"WeaponFireFXBone", readWeaponBone, nullptr, offsetof(ModelConditionInfo, m_weaponFireFXBoneName[0])},
		{"WeaponRecoilBone", readWeaponBone, nullptr, offsetof(ModelConditionInfo, m_weaponRecoilBoneName[0])},
		{"WeaponMuzzleFlash", readWeaponBone, nullptr, offsetof(ModelConditionInfo, m_weaponMuzzleFlashName[0])},
		{"WeaponLaunchBone", readWeaponBone, nullptr, offsetof(ModelConditionInfo, m_weaponProjectileLaunchBoneName[0])},
		{"WeaponHideShowBone", readWeaponBone, nullptr, offsetof(ModelConditionInfo, m_weaponProjectileHideShowName[0])},
		{"Animation", readAnimation, nullptr, 0},
		{"IdleAnimation", readAnimation, (void *)1, 0},
		{"AnimationMode", INI::parseIndexList, TheAnimModeNames, offsetof(ModelConditionInfo, m_mode)},
		{"TransitionKey", readKey, nullptr, offsetof(ModelConditionInfo, m_transitionKey)},
		{"WaitForStateToFinishIfPossible", readKey, nullptr, offsetof(ModelConditionInfo, m_allowToFinishKey)},
		{"Flags", INI::parseBitString32, s_flagNames, offsetof(ModelConditionInfo, m_flags)},
		{"ParticleSysBone", readParticleBone, nullptr, 0},
		{"AnimationSpeedFactorRange", readSpeeds, nullptr, 0},
		{nullptr, nullptr, nullptr, 0}
	};
	if (models::mode == models::OLD) { oldParseConditionState(ini, instance, nullptr, userData); return; }

	W3DModelDrawModuleData &self = *(W3DModelDrawModuleData *)instance;
	ModelConditionVector &states = self.m_conditionStates;
	const Kind kind = (Kind)(uintptr_t)userData;
	ModelConditionInfo state;
	const auto fromDefault = [&] { if (self.m_defaultState < 0) return; state = states[self.m_defaultState]; state.m_iniReadFlags |= FROM_DEFAULT; };

	if (kind == DEFAULT_STATE)
	{
		if (self.m_defaultState >= 0) fail("you may have only one default state");
		if (ini->getNextTokenOrNull()) fail("unknown keyword");
		if (!states.empty()) fail("DefaultConditionState must be the first state");
		self.m_defaultState = 0;
		state.m_conditionsYesVec.assign(1, ModelConditionFlags());
	}
	else if (kind == TRANSITION_STATE)
	{
		const AsciiString from = nextWord(ini), to = nextWord(ini);
		const NameKeyType fromKey = NAMEKEY(from), toKey = NAMEKEY(to);
		if (fromKey == toKey) fail("a transition between two identical states");
		fromDefault();
		state.m_transitionKey = state.m_allowToFinishKey = NAMEKEY_INVALID;
		state.m_transitionSig = buildTransitionSig(fromKey, toKey);
	}
	else
	{
		if (kind == ALIAS_STATE && states.empty()) fail("AliasConditionState must refer to the previous state");
		if (kind == NORMAL_STATE) fromDefault();
		ModelConditionFlags when;
#if defined(RTS_DEBUG) || defined(DEBUG_CRASHING)
		when.parse(ini, &state.m_description);
#else
		when.parse(ini, nullptr);
#endif
		if (when.anyIntersectionWith(self.m_ignoreConditionStates)) fail("flags that are in IgnoreConditionStates");
		if (kind == NORMAL_STATE && states.empty() && when.any()) fail("without DefaultConditionState the first ConditionState must be for NONE");
		if (!when.any() && self.m_defaultState >= 0) fail("both a Default state and a Conditions=None state");
		for (const ModelConditionInfo &other : states) for (const ModelConditionFlags &f : other.m_conditionsYesVec) if (f == when) fail("the same state twice");
		if (kind == ALIAS_STATE) { std::vector<ModelConditionFlags> &all = states.back().m_conditionsYesVec; all.reserve(all.size() + 1); all.push_back(when); return; }
		state.m_conditionsYesVec.assign(1, when);
	}

	ini->initFromINI(&state, fields);

	if (state.m_modelName.isEmpty()) fail("you must specify a model name");
	if (state.m_modelName.isNone()) state.m_modelName.clear();
	const bool once = state.m_mode == RenderObjClass::ANIM_MODE_ONCE || state.m_mode == RenderObjClass::ANIM_MODE_ONCE_BACKWARDS, idle = state.m_iniReadFlags & HAS_IDLE;
	if (idle && (state.m_iniReadFlags & HAS_NORMAL)) fail("both Animations and IdleAnimations for the same state");
	if (idle && !once) fail("Idle Anims should always use ONCE or ONCE_BACKWARDS");
	state.m_validStuff &= ~ModelConditionInfo::HAS_PROJECTILE_BONES;
	for (const AsciiString &name : state.m_weaponProjectileLaunchBoneName) if (name.isNotEmpty()) state.m_validStuff |= ModelConditionInfo::HAS_PROJECTILE_BONES;
	state.m_animations.shrink_to_fit();
	if (kind == TRANSITION_STATE)
	{
		if (idle) fail("Transition States should not specify Idle anims");
		if (!once) fail("Transition States should always use ONCE or ONCE_BACKWARDS");
		if (state.m_transitionKey != NAMEKEY_INVALID || state.m_allowToFinishKey != NAMEKEY_INVALID) fail("Transition States must not have transition keys");
		self.m_transitionMap[state.m_transitionSig] = std::move(state);
		return;
	}
	if (states.size() == states.capacity()) states.reserve(states.size() + 1 + states.size() / 8);
	states.push_back(std::move(state));
}
