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
// Coldwake: what the rules say about the picture of a unit in one situation: model, animations, parts to hide, bones of turrets and barrels.
// Included by W3DModelDraw.h. The names are those of EA's code, because others use them.
#pragma once

#include "Common/INI.h"
#include "Common/ModelState.h"
#include "Common/NameKeyGenerator.h"
#include "Common/STLTypedefs.h"
#include "WW3D2/rendobj.h"
#include "WWMath/matrix3d.h"
#include <memory>
#include <unordered_map>
#include <vector>

class HAnimClass;
class ParticleSystemTemplate;
class W3DModelDrawModuleData;

typedef UnsignedInt64 TransitionSig; // from one situation to another
const TransitionSig NO_TRANSITION = 0;
inline TransitionSig buildTransitionSig(NameKeyType src, NameKeyType dst) { return ((UnsignedInt64)src << 32) | (UnsignedInt64)dst; }
inline NameKeyType recoverSrcState(TransitionSig sig) { return (NameKeyType)(sig >> 32 & 0xffffffff); }
inline NameKeyType recoverDstState(TransitionSig sig) { return (NameKeyType)(sig & 0xffffffff); }

namespace models
{
// A list that its copies share until one of them changes it. Most situations of a unit have the same bones and hide the same parts.
template<class T> class Few
{
public:
	typedef const T *const_iterator;
	const T *begin() const { return m_list ? m_list->data() : nullptr; }
	const T *end() const { return begin() + size(); }
	size_t size() const { return m_list ? m_list->size() : 0; }
	bool empty() const { return size() == 0; }
	const T &operator[](size_t i) const { return (*m_list)[i]; }
	void clear() { m_list.reset(); }
	void push_back(const T &t) { std::vector<T> &v = change(); if (v.size() == v.capacity()) v.reserve(v.size() + 1 + v.size() / 4); v.push_back(t); }
	std::vector<T> &change() { if (!m_list || m_list.use_count() > 1) m_list = std::make_shared<std::vector<T>>(m_list ? *m_list : std::vector<T>()); return *m_list; }
	bool shares(const Few &other) const { return m_list == other.m_list; }
private:
	std::shared_ptr<std::vector<T>> m_list;
};
}

class W3DAnimationInfo
{
public:
	W3DAnimationInfo(const AsciiString &name, Bool isIdle, Real distanceCovered) : m_name(name), m_distanceCovered(distanceCovered), m_isIdleAnim(isIdle) {}
	HAnimClass *getAnimHandle() const; // to be released
	const AsciiString &getName() const { return m_name; }
	Bool isIdleAnim() const { return m_isIdleAnim; }
	Real getDistanceCovered() const { return m_distanceCovered; }
	Real getNaturalDurationInMsec() const { return m_naturalDurationInMsec; }
private:
	AsciiString m_name;
	Real m_distanceCovered; // by one run of it; 0: it does not follow the speed of the unit
	mutable Real m_naturalDurationInMsec = -1; // known after the animation was asked for
	Bool m_isIdleAnim;
};
typedef std::vector<W3DAnimationInfo> W3DAnimationVector;

struct ParticleSysBoneInfo { AsciiString boneName; const ParticleSystemTemplate *particleSystemTemplate; };

// Where a bone is in the model as it was made, or in the first frame of its first animation. The rules use it: only computed in their time.
struct PristineBoneInfo { NameKeyType name; Int boneIndex; Matrix3D mtx; };

struct ModelConditionInfo
{
	struct HideShowSubObjInfo { AsciiString subObjName; Bool hide; };
	struct TurretInfo
	{
		NameKeyType m_turretAngleNameKey = NAMEKEY_INVALID, m_turretPitchNameKey = NAMEKEY_INVALID;
		Real m_turretArtAngle = 0, m_turretArtPitch = 0; // how it stands in the model
		Int m_turretAngleBone = 0, m_turretPitchBone = 0;
	};
	struct WeaponBarrelInfo
	{
		Int m_recoilBone = 0, m_fxBone = 0, m_muzzleFlashBone = 0;
		Matrix3D m_projectileOffsetMtx{true};
		Bool setMuzzleFlashHidden(RenderObjClass *fullObject, Bool hide) const; // yes: that changed something
	};
	typedef models::Few<WeaponBarrelInfo> WeaponBarrelInfoVec;

#if defined(RTS_DEBUG) || defined(DEBUG_CRASHING)
	AsciiString m_description;
#endif
	std::vector<ModelConditionFlags> m_conditionsYesVec;
	AsciiString m_modelName;
	models::Few<HideShowSubObjInfo> m_hideShowVec;
	mutable models::Few<AsciiString> m_publicBones; // names, small letters
	AsciiString m_weaponFireFXBoneName[WEAPONSLOT_COUNT];
	AsciiString m_weaponRecoilBoneName[WEAPONSLOT_COUNT];
	AsciiString m_weaponMuzzleFlashName[WEAPONSLOT_COUNT];
	AsciiString m_weaponProjectileLaunchBoneName[WEAPONSLOT_COUNT];
	AsciiString m_weaponProjectileHideShowName[WEAPONSLOT_COUNT];
	W3DAnimationVector m_animations;
	NameKeyType m_transitionKey = NAMEKEY_INVALID;
	NameKeyType m_allowToFinishKey = NAMEKEY_INVALID;
	Int m_flags = 0;
	Int m_iniReadFlags = 0;
	RenderObjClass::AnimMode m_mode = RenderObjClass::ANIM_MODE_ONCE;
	models::Few<ParticleSysBoneInfo> m_particleSysBones;
	TransitionSig m_transitionSig = NO_TRANSITION;
	Real m_animMinSpeedFactor = 1.0f, m_animMaxSpeedFactor = 1.0f;

	// found in the model
	mutable models::Few<PristineBoneInfo> m_pristineBones; // by name
	mutable Real m_bonesScale = 0;     // the size of the model when they were found
	mutable Bool m_bonesPlain = FALSE; // in a fresh model, so that others with the same model can take them
	mutable Bool m_hasRecoilBonesOrMuzzleFlashes[WEAPONSLOT_COUNT] = {};
	mutable Byte m_validStuff = 0;
	mutable TurretInfo m_turrets[MAX_TURRETS];
	mutable WeaponBarrelInfoVec m_weaponBarrelInfoVec[WEAPONSLOT_COUNT];
	enum
	{
		PRISTINE_BONES_VALID = 0x0001,
		TURRETS_VALID        = 0x0002,
		HAS_PROJECTILE_BONES = 0x0004,
		BARRELS_VALID        = 0x0008,
		PUBLIC_BONES_VALID   = 0x0010
	};

	Int getConditionsYesCount() const { return (Int)m_conditionsYesVec.size(); }
	const ModelConditionFlags &getNthConditionsYes(Int i) const { return m_conditionsYesVec[i]; }
#if defined(RTS_DEBUG)
	AsciiString getDescription() const { return m_description; }
#endif
	const Matrix3D *findPristineBone(NameKeyType boneName, Int *boneIndex) const;
	Bool findPristineBonePos(NameKeyType boneName, Coord3D &pos) const;
	void addPublicBone(const AsciiString &boneName) const;
	Bool matchesMode(Bool night, Bool snowy) const;
	void validate(RenderObjClass *robj, Real scale, const W3DModelDrawModuleData &data) const; // finds what is not known yet; no model: makes one for it

	void oldValidateStuff(RenderObjClass *robj, Real scale, const std::vector<AsciiString> &extraPublicBones) const; // EA's

private:
	Bool sameModel(const ModelConditionInfo &other) const;
	const ModelConditionInfo *findTwin(Real scale, const W3DModelDrawModuleData &data) const;
	void findBones(RenderObjClass *robj, Real scale, const ModelConditionInfo *twin) const;
	void findTurrets() const;
	void findBarrels(const ModelConditionInfo *twin) const;
	void sameAs(const ModelConditionInfo &old) const;

	void oldValidateCachedBones(RenderObjClass *robj, Real scale) const;
	void oldValidateWeaponBarrelInfo() const;
	void oldValidateTurretInfo() const;
};
typedef std::vector<ModelConditionInfo> ModelConditionVector;
typedef std::map<TransitionSig, ModelConditionInfo> TransitionMap;

namespace models
{
bool rulesRun(); // is it the time of the rules, or is a game being loaded? Only then may bones be found: they must be the same for all players

struct FlagsHash { size_t operator()(const ModelConditionFlags &f) const { uint64_t w[(sizeof f + 7) / 8] = {}, h = 0; memcpy(w, &f, sizeof f); for (uint64_t x : w) h = (h ^ x) * 0x9E3779B97F4A7C15ull, h ^= h >> 32; return (size_t)h; } };
typedef std::unordered_map<ModelConditionFlags, UnsignedInt, FlagsHash> Answers; // which situation fits best, for flags asked for before

enum // m_flags, the order of the names in the rules
{
	RANDOMSTART, START_FIRST, START_LAST, HEIGHT_BY_CONSTRUCTION, PRISTINE_IN_LAST_FRAME, MAINTAIN_FRAME, RESTART_WHEN_COMPLETE, MAINTAIN_FRAME2, MAINTAIN_FRAME3, MAINTAIN_FRAME4,
	MAINTAINS = 1 << MAINTAIN_FRAME | 1 << MAINTAIN_FRAME2 | 1 << MAINTAIN_FRAME3 | 1 << MAINTAIN_FRAME4
};
}
