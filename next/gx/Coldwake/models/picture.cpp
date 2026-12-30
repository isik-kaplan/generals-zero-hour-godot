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
// Coldwake: the picture of a unit: which situation is shown, its animation, turrets, recoil, hidden parts, and where its bones are.
// Derived from EA's W3DModelDraw.cpp, where decals, tracks, lamps, the mark below aircraft and saving still are.
#include <windows.h>
#include "models/models.h"
#include "near/near.h"
#include "Common/GlobalData.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "models/store.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DTerrainTracks.h"
#include "models/clip.h"
#include "models/figure.h"
#include "WW3D2/ww3d.h"
#include <unordered_map>

static const UnsignedInt NO_DURATION = 0xffffffff;

static HLodClass *figure(RenderObjClass *r) { return r && r->Class_ID() == RenderObjClass::CLASSID_HLOD ? (HLodClass *)r : nullptr; }
static bool finished(RenderObjClass *r) { const HLodClass *f = figure(r); return !f || f->Is_Animation_Complete(); }
static bool backwards(Int mode) { return mode == RenderObjClass::ANIM_MODE_ONCE_BACKWARDS || mode == RenderObjClass::ANIM_MODE_LOOP_BACKWARDS; }

static void toCoord(const Matrix3D &m, Coord3D &c) { c.set(m.Get_X_Translation(), m.Get_Y_Translation(), m.Get_Z_Translation()); }

// Bones that are called the same and then 01, 02 ...; from 0: only the one without a number.
template<class Find> static Int numbered(const char *name, Int from, Int most, Coord3D *positions, Matrix3D *transforms, Find find)
{
	const Int last = from == 0 ? 0 : 99;
	most = std::min<Int>(most, 64);
	Int count = 0;
	for (Int i = from; i <= last; ++i)
	{
		char text[256];
		if (i == 0) strlcpy(text, name, ARRAY_SIZE(text)); else snprintf(text, ARRAY_SIZE(text), "%s%02d", name, i);
		Matrix3D own, &place = transforms ? transforms[count] : own;
		if (!find(text, place)) break;
		if (positions) toCoord(place, positions[count]);
		if (++count >= most) break;
	}
	return count;
}

// ---- which situation

const ModelConditionInfo *W3DModelDraw::findTransitionForSig(TransitionSig sig) const
{
	const TransitionMap &changes = getW3DModelDrawModuleData()->m_transitionMap;
	const auto it = changes.find(sig);
	return it == changes.end() ? nullptr : &it->second;
}

static bool turretsDiffer(const ModelConditionInfo &a, const ModelConditionInfo &b)
{
	if (!(a.m_validStuff & b.m_validStuff & ModelConditionInfo::TURRETS_VALID)) return true;
	for (int i = 0; i < MAX_TURRETS; ++i)
		if (a.m_turrets[i].m_turretAngleNameKey != b.m_turrets[i].m_turretAngleNameKey || a.m_turrets[i].m_turretPitchNameKey != b.m_turrets[i].m_turretPitchNameKey) return true;
	return false;
}

void W3DModelDraw::setModelState(const ModelConditionInfo *newState)
{
	DEBUG_ASSERTCRASH(newState, ("invalid state in W3DModelDraw::setModelState"));
	const ModelConditionInfo *after = nullptr; // what follows the way there
	if (m_curState)
	{
		if ((m_nextState ? m_nextState : m_curState) == newState) return;
		if (newState != m_curState)
		{
			if (newState->m_allowToFinishKey != NAMEKEY_INVALID && newState->m_allowToFinishKey == m_curState->m_transitionKey && !finished(m_renderObject))
			{
				m_nextState = newState;
				m_nextStateAnimLoopDuration = NO_DURATION;
				return;
			}
			if (m_curState->m_transitionKey != NAMEKEY_INVALID && newState->m_transitionKey != NAMEKEY_INVALID)
				if (const ModelConditionInfo *way = findTransitionForSig(buildTransitionSig(m_curState->m_transitionKey, newState->m_transitionKey))) { after = newState; newState = way; }
		}
	}

	const Real part = getCurrentAnimFraction();
	Drawable *draw = getDrawable();
	if (!draw->testDrawableStatus(DRAWABLE_STATUS_NO_STATE_PARTICLES)) m_needRecalcBoneParticleSystems = true;
	stopClientParticleSystems();
	hideAllMuzzleFlashes(newState, m_renderObject);

	const bool other = !m_curState || newState->m_modelName != m_curState->m_modelName || turretsDiffer(*newState, *m_curState); // a captured bone cannot be let go
	Matrix3D place;
	if (other)
	{
		nukeCurrentRender(&place);
		if (newState->m_modelName.isNotEmpty())
		{
			m_renderObject = W3DDisplay::m_assetManager->Create_Render_Obj(newState->m_modelName.str(), draw->getScale(), m_hexColor);
			m_withoutLamps = FALSE;
			DEBUG_ASSERTCRASH(m_renderObject, ("*** ASSET ERROR: Model %s not found!", newState->m_modelName.str()));
		}
	}
	newState->validate(m_renderObject, draw->getScale(), *getW3DModelDrawModuleData());
	rebuildWeaponRecoilInfo(newState);
	doHideShowSubObjs(newState->m_hideShowVec.begin(), newState->m_hideShowVec.end());
	if (other) showNewModel(place);
	hideAllHeadlights(m_hideHeadlights);

	const ModelConditionInfo *before = m_curState;
	m_curState = newState;
	forgetClips();
	m_nextState = after;
	m_nextStateAnimLoopDuration = NO_DURATION;
	adjustAnimation(before, part);
}

void W3DModelDraw::showNewModel(const Matrix3D &place)
{
	Drawable *draw = getDrawable();
#if defined(RTS_DEBUG)
	if (TheGlobalData->m_hideGarrisonFlags && draw->isKindOf(KINDOF_STRUCTURE)) hideGarrisonFlags(TRUE);
#endif
	if (!m_renderObject) return;
	const AsciiString &tracks = getW3DModelDrawModuleData()->m_trackFile;
	if (TheGlobalData->m_makeTrackMarks && !m_trackRenderObject && TheTerrainTracksRenderObjClassSystem && tracks.isNotEmpty())
	{
		m_trackRenderObject = TheTerrainTracksRenderObjClassSystem->bindTrack(m_renderObject, 1.0f * MAP_XY_FACTOR, tracks.str());
		if (m_trackRenderObject) m_trackRenderObject->setOwnerDrawable(draw);
	}

	// what the mouse finds
	const ThingTemplate *kind = draw->getTemplate();
	Int pick = 0;
	if (kind->isKindOf(KINDOF_SELECTABLE)) pick |= PICK_TYPE_SELECTABLE;
	if (kind->isKindOf(KINDOF_SHRUBBERY)) pick |= PICK_TYPE_SHRUBBERY;
	if (kind->isKindOf(KINDOF_MINE)) pick |= PICK_TYPE_MINES;
	if (kind->isKindOf(KINDOF_FORCEATTACKABLE)) pick |= PICK_TYPE_FORCEATTACKABLE;
	if (kind->isKindOf(KINDOF_CLICK_THROUGH)) pick = 0;
	const Object *obj = draw->getObject();
	if (obj && !obj->isKindOf(KINDOF_BRIDGE) && !obj->isKindOf(KINDOF_BRIDGE_TOWER))
		if ((obj->isKindOf(KINDOF_STRUCTURE) && draw->getModelConditionFlags().test(MODELCONDITION_RUBBLE)) || obj->isEffectivelyDead()) pick = 0;
	m_renderObject->Set_Collision_Type(pick);

	if (W3DDisplay::m_3DScene) W3DDisplay::m_3DScene->Add_Render_Object(m_renderObject);
	m_renderObject->Set_User_Data(draw->getDrawableInfo());
	if (draw->isDrawableEffectivelyHidden())
	{
		m_renderObject->Set_Hidden(TRUE);
		m_shadowEnabled = FALSE;
	}
	m_renderObject->Set_Transform(place);
	onRenderObjRecreated();
}

// ---- its animation

// How much of the animation has run; -1: it does not matter for what follows.
Real W3DModelDraw::getCurrentAnimFraction() const
{
	HLodClass *f = figure(m_renderObject);
	float frame, speed; int frames, mode;
	if (!m_curState || !(m_curState->m_flags & models::MAINTAINS) || !f || !f->Peek_Animation_And_Info(frame, frames, mode, speed)) return -1.0f;
	return frame < 0.0 ? 0.0f : frame >= frames ? 1.0f : (Real)frame / ((Real)frames - 1);
}

void W3DModelDraw::adjustAnimation(const ModelConditionInfo *prevState, Real prevAnimFraction)
{
	if (!m_curState) return;
	const W3DAnimationVector &all = m_curState->m_animations;
	if (all.empty()) { m_whichAnimInCurState = -1; return; }
	const Int before = m_whichAnimInCurState, count = (Int)all.size();
	if (count == 1) m_whichAnimInCurState = 0;
	else do m_whichAnimInCurState = GameClientRandomValue(0, count - 1); while (prevState == m_curState && m_whichAnimInCurState == before);
	if (!m_renderObject) return;
	HAnimClass *motion = all[m_whichAnimInCurState].getAnimHandle();
	if (!motion) return;

	const Int last = motion->Get_Num_Frames() - 1, flags = m_curState->m_flags;
	const auto has = [flags](Int flag) { return (flags >> flag & 1) != 0; };
	Int start = backwards(m_curState->m_mode) ? last : 0;
	if (has(models::RANDOMSTART)) start = GameClientRandomValue(0, last);
	else if (has(models::START_FIRST)) start = 0;
	else if (has(models::START_LAST)) start = last;
	else if (prevState && prevState != m_curState && (flags & prevState->m_flags & models::MAINTAINS) && prevAnimFraction >= 0.0)
		start = REAL_TO_INT(prevAnimFraction * motion->Get_Num_Frames() - 1);
	m_renderObject->Set_Animation(motion, start, m_curState->m_mode);
	motion->Release_Ref();
	if (HLodClass *f = figure(m_renderObject)) f->Set_Animation_Frame_Rate_Multiplier(GameClientRandomValueReal(m_curState->m_animMinSpeedFactor, m_curState->m_animMaxSpeedFactor));
}

Bool W3DModelDraw::setCurAnimDurationInMsec(Real wanted)
{
	HLodClass *f = figure(m_renderObject);
	HAnimClass *motion = f ? f->Peek_Animation() : nullptr;
	if (!motion) return FALSE;
	const Real natural = motion->Get_Num_Frames() * 1000.0f / motion->Get_Frame_Rate();
	if (!(natural > 0.0f && wanted > 0.0f)) return FALSE;
	f->Set_Animation_Frame_Rate_Multiplier(natural / wanted);
	return TRUE;
}

Real W3DModelDraw::getCurAnimDistanceCovered() const
{
	return m_curState && m_whichAnimInCurState >= 0 ? m_curState->m_animations[m_whichAnimInCurState].getDistanceCovered() : 0.0f;
}

// Feet must not slide over the ground.
void W3DModelDraw::adjustAnimSpeedToMovementSpeed()
{
	const Real distance = getCurAnimDistanceCovered();
	if (!(distance > 0.0f)) return;
	const Object *obj = getDrawable()->getObject();
	const PhysicsBehavior *physics = obj ? obj->getPhysics() : nullptr;
	const Real speed = physics ? physics->getVelocityMagnitude() : 0.0f;
	if (speed > 0.0f) setCurAnimDurationInMsec(distance / speed * MSEC_PER_LOGICFRAME_REAL);
}

void W3DModelDraw::setAnimationLoopDuration(UnsignedInt numFrames)
{
	m_nextStateAnimLoopDuration = NO_DURATION;
	setCurAnimDurationInMsec(ceilf(numFrames * MSEC_PER_LOGICFRAME_REAL));
}

// The way there and what follows share the time.
void W3DModelDraw::setAnimationCompletionTime(UnsignedInt numFrames)
{
	const bool both = m_curState && m_curState->m_transitionSig != NO_TRANSITION && !m_curState->m_animations.empty() && m_nextState && m_nextState->m_transitionSig == NO_TRANSITION && !m_nextState->m_animations.empty();
	if (!both) { setAnimationLoopDuration(numFrames); return; }
	const Real first = m_curState->m_animations.front().getNaturalDurationInMsec(), second = m_nextState->m_animations.front().getNaturalDurationInMsec();
	const UnsignedInt frames = REAL_TO_INT_FLOOR((numFrames * first) / (first + second));
	setAnimationLoopDuration(frames);
	m_nextStateAnimLoopDuration = numFrames - frames;
}

void W3DModelDraw::setAnimationFrame(int frame)
{
	if (!m_renderObject || m_whichAnimInCurState < 0) return;
	HAnimClass *motion = m_curState->m_animations[m_whichAnimInCurState].getAnimHandle();
	m_renderObject->Set_Animation(motion, frame);
	REF_PTR_RELEASE(motion);
}

void W3DModelDraw::setPauseAnimation(Bool pauseAnim)
{
	if (m_pauseAnimation == pauseAnim) return;
	m_pauseAnimation = pauseAnim;
	HLodClass *f = figure(m_renderObject);
	float frame, speed; int frames, mode;
	HAnimClass *motion = f ? f->Peek_Animation_And_Info(frame, frames, mode, speed) : nullptr;
	if (!motion) return;
	if (pauseAnim) m_animationMode = mode;
	f->Set_Animation(motion, frame, pauseAnim ? (Int)RenderObjClass::ANIM_MODE_MANUAL : m_animationMode);
}

// ---- each picture

// ZHE_FLASHES=1: says when a muzzle flash is seen in more than five pictures without a new shot. The names are looked for in the model itself,
// so a unit is found too that never learned that it has a flash (made at a time when bones may not be looked up, see models::rulesRun).
static std::unordered_map<const void *, int> s_flashSeen;
static void checkFlashes(const void *unit, const AsciiString &unitName, RenderObjClass *model, const ModelConditionInfo *state)
{
	const char *seen = nullptr;
	char text[256];
	for (int slot = 0; model && state && slot < WEAPONSLOT_COUNT; ++slot)
	{
		const AsciiString &name = state->m_weaponMuzzleFlashName[slot];
		for (int i = 0; name.isNotEmpty() && i <= 99; ++i) // 0: the name as it is
		{
			if (i) snprintf(text, sizeof text, "%s%02d", name.str(), i); else snprintf(text, sizeof text, "%s", name.str());
			const Int bone = model->Get_Bone_Index(text);
			if (!bone) { if (i) break; continue; }
			RenderObjClass *flash = model->Get_Sub_Object_On_Bone(0, bone);
			if (!flash) continue;
			if (flash->Is_Not_Hidden_At_All()) seen = name.str();
			flash->Release_Ref();
		}
	}
	if (!seen) { s_flashSeen.erase(unit); return; }
	if (++s_flashSeen[unit] == 6) { printf("FLASH STAYS ON %s %s step %u\n", unitName.str(), seen, TheGameLogic->getFrame()); fflush(stdout); }
}

void W3DModelDraw::doDrawModule(const Matrix3D *transformMtx)
{
	Drawable *draw = getDrawable();
	const W3DModelDrawModuleData *data = getW3DModelDrawModuleData();
	setPauseAnimation(!draw->getShouldAnimate(data->m_animationsRequirePower));
	Matrix3D place = *transformMtx;
	const Real size = draw->getInstanceScale();
	if (size != 1.0f)
	{
		place.Scale(size);
		if (m_renderObject) m_renderObject->Set_ObjectScale(size);
	}

	if (finished(m_renderObject))
	{
		if (m_curState && m_nextState)
		{
			const ModelConditionInfo *next = m_nextState;
			const UnsignedInt duration = m_nextStateAnimLoopDuration;
			m_nextState = nullptr;
			m_nextStateAnimLoopDuration = NO_DURATION;
			setModelState(next);
			if (duration != NO_DURATION) setAnimationLoopDuration(duration);
		}
		if (m_renderObject && m_curState && m_whichAnimInCurState != -1)
			if (m_curState->m_animations[m_whichAnimInCurState].isIdleAnim() || (m_curState->m_flags >> models::RESTART_WHEN_COMPLETE & 1)) adjustAnimation(m_curState, -1.0f);
	}
	adjustAnimSpeedToMovementSpeed();

	if (m_renderObject)
	{
		adjustTransformMtx(place);
		m_renderObject->Set_Transform(place);
	}
	handleClientTurretPositioning();
	recalcBonesForClientParticleSystems();
	if (data->m_particlesAttachedToAnimatedBones) updateBonesForClientParticleSystems();
	handleClientRecoil();
	static const bool flashes = getenv("ZHE_FLASHES") != nullptr;
	if (flashes) checkFlashes(this, getDrawable()->getTemplate()->getName(), m_renderObject, m_curState);
	updateHeadlightDynamicLight();
}

void W3DModelDraw::handleClientTurretPositioning()
{
	if (!m_curState || !(m_curState->m_validStuff & ModelConditionInfo::TURRETS_VALID)) return;
	for (int i = 0; i < MAX_TURRETS; ++i)
	{
		const ModelConditionInfo::TurretInfo &turret = m_curState->m_turrets[i];
		if (!turret.m_turretAngleBone && !turret.m_turretPitchBone) continue;
		Real angle = 0, pitch = 0;
		const Object *obj = getDrawable()->getObject();
		if (const AIUpdateInterface *ai = obj ? obj->getAIUpdateInterface() : nullptr) ai->getTurretRotAndPitch((WhichTurretType)i, &angle, &pitch);
		if (!m_renderObject) continue;
		if (turret.m_turretAngleBone)
		{
			Matrix3D turn(true);
			turn.Rotate_Z(angle + turret.m_turretArtAngle);
			m_renderObject->Capture_Bone(turret.m_turretAngleBone);
			m_renderObject->Control_Bone(turret.m_turretAngleBone, turn);
		}
		if (turret.m_turretPitchBone)
		{
			Matrix3D turn(true);
			turn.Rotate_Y(-(pitch + turret.m_turretArtPitch));
			m_renderObject->Capture_Bone(turret.m_turretPitchBone);
			m_renderObject->Control_Bone(turret.m_turretPitchBone, turn);
		}
	}
}

void W3DModelDraw::rebuildWeaponRecoilInfo(const ModelConditionInfo *state)
{
	for (int slot = 0; slot < WEAPONSLOT_COUNT; ++slot) m_weaponRecoilInfoVec[slot].assign(state ? state->m_weaponBarrelInfoVec[slot].size() : 0, WeaponRecoilInfo());
}

// The barrel jumps back, slower and slower, and returns with a steady speed.
void W3DModelDraw::handleClientRecoil()
{
	if (!m_curState || !(m_curState->m_validStuff & ModelConditionInfo::BARRELS_VALID)) return;
	const W3DModelDrawModuleData *data = getW3DModelDrawModuleData();
	for (int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
	{
		if (!m_curState->m_hasRecoilBonesOrMuzzleFlashes[slot]) continue;
		const ModelConditionInfo::WeaponBarrelInfoVec &barrels = m_curState->m_weaponBarrelInfoVec[slot];
		if (m_weaponRecoilInfoVec[slot].size() < barrels.size()) m_weaponRecoilInfoVec[slot].resize(barrels.size());
		for (size_t i = 0; i < barrels.size(); ++i)
		{
			const ModelConditionInfo::WeaponBarrelInfo &barrel = barrels[i];
			WeaponRecoilInfo &now = m_weaponRecoilInfoVec[slot][i];
			const bool fired = now.m_state == WeaponRecoilInfo::RECOIL_START, idle = now.m_state == WeaponRecoilInfo::IDLE;
			int moves = idle ? 0 : now.moves(WW3D::Get_Sync_Steps());
			if ((moves || idle) && barrel.m_muzzleFlashBone && barrel.setMuzzleFlashHidden(m_renderObject, !fired)) forgetClips(); // the flash is seen until the barrel is back
			if (!barrel.m_recoilBone) { if (moves) now.m_state = fired ? WeaponRecoilInfo::RECOIL : WeaponRecoilInfo::IDLE; continue; }
			for (; moves > 0; --moves) if (now.m_state == WeaponRecoilInfo::RECOIL_START || now.m_state == WeaponRecoilInfo::RECOIL)
			{
				now.m_shift += now.m_recoilRate;
				now.m_recoilRate *= data->m_recoilDamping;
				if (now.m_shift >= data->m_maxRecoil) { now.m_shift = data->m_maxRecoil; now.m_state = WeaponRecoilInfo::SETTLE; }
				else if (fabs(now.m_recoilRate) < 0.01f) now.m_state = WeaponRecoilInfo::SETTLE;
			}
			else if (now.m_state == WeaponRecoilInfo::SETTLE)
			{
				now.m_shift -= data->m_recoilSettle.atRate(BaseFps);
				if (now.m_shift <= 0.0f) { now.m_shift = 0.0f; now.m_state = WeaponRecoilInfo::IDLE; }
			}
			if (!m_renderObject) continue;
			Matrix3D back(true);
			back.Translate_X(-now.m_shift);
			m_renderObject->Capture_Bone(barrel.m_recoilBone);
			m_renderObject->Control_Bone(barrel.m_recoilBone, back);
		}
	}
}

// ---- hidden parts

static void hideBelow(RenderObjClass &model, const HTreeClass &tree, Int bone, Bool hide) // the parts on all bones that hang on this one
{
	const Int count = model.Get_Num_Sub_Objects();
	for (Int i = 0; i < count; ++i)
	{
		Int b = model.Get_Sub_Object_Bone_Index(0, i);
		bool below = false;
		while (b != 0 && !below) { b = tree.Get_Parent_Index(b); below = b == bone; }
		if (!below) continue;
		RenderObjClass *part = model.Get_Sub_Object(i);
		part->Set_Hidden(hide);
		part->Release_Ref();
	}
}

void W3DModelDraw::hideOrShow(const ModelConditionInfo::HideShowSubObjInfo *from, const ModelConditionInfo::HideShowSubObjInfo *to)
{
	for (; from != to; ++from)
	{
		int at = 0;
		RenderObjClass *part = m_renderObject->Get_Sub_Object_By_Name(from->subObjName.str(), &at);
		if (!part) { DEBUG_CRASH(("*** ASSET ERROR: SubObject %s not found (%s)!", from->subObjName.str(), getDrawable()->getTemplate()->getName().str())); continue; }
		part->Set_Hidden(from->hide);
		if (const HTreeClass *tree = m_renderObject->Get_HTree()) hideBelow(*m_renderObject, *tree, m_renderObject->Get_Sub_Object_Bone_Index(0, at), from->hide);
		part->Release_Ref();
	}
}

void W3DModelDraw::doHideShowSubObjs(const ModelConditionInfo::HideShowSubObjInfo *from, const ModelConditionInfo::HideShowSubObjInfo *to)
{
	forgetClips();
	if (!m_renderObject) return;
	hideOrShow(from, to);
	updateSubObjects(); // what was asked for this unit alone comes last
}

void W3DModelDraw::updateSubObjects()
{
	forgetClips();
	if (m_renderObject) hideOrShow(m_subObjectVec.data(), m_subObjectVec.data() + m_subObjectVec.size());
}

void W3DModelDraw::showSubObject(const AsciiString &name, Bool show)
{
	forgetClips();
	if (name.isEmpty()) return;
	bool found = false;
	for (ModelConditionInfo::HideShowSubObjInfo &part : m_subObjectVec) if (stricmp(part.subObjName.str(), name.str()) == 0) { part.hide = !show; found = true; }
	if (!found) m_subObjectVec.push_back({name, !show});
}

Bool ModelConditionInfo::WeaponBarrelInfo::setMuzzleFlashHidden(RenderObjClass *fullObject, Bool hide) const
{
	RenderObjClass *flash = fullObject ? fullObject->Get_Sub_Object_On_Bone(0, m_muzzleFlashBone) : nullptr;
	if (!flash) return FALSE;
	const Bool changed = (flash->Is_Hidden() != 0) != (hide != 0);
	flash->Set_Hidden(hide);
	flash->Release_Ref();
	return changed;
}

void W3DModelDraw::hideAllMuzzleFlashes(const ModelConditionInfo *state, RenderObjClass *renderObject)
{
	if (!state || !renderObject || !(state->m_validStuff & ModelConditionInfo::BARRELS_VALID)) return;
	for (int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
		if (state->m_hasRecoilBonesOrMuzzleFlashes[slot]) for (const ModelConditionInfo::WeaponBarrelInfo &barrel : state->m_weaponBarrelInfoVec[slot]) if (barrel.m_muzzleFlashBone) barrel.setMuzzleFlashHidden(renderObject, TRUE);
}

void W3DModelDraw::updateProjectileClipStatus(UnsignedInt shotsRemaining, UnsignedInt maxShots, WeaponSlotType slot)
{
	if (getW3DModelDrawModuleData()->m_projectileBoneFeedbackEnabledSlots >> slot & 1) doHideShowProjectileObjects(shotsRemaining, maxShots, slot);
}

// Rockets on a launcher: those with the lowest numbers go first. Asked again and again with the same numbers, it does nothing.
void W3DModelDraw::doHideShowProjectileObjects(UnsignedInt showCount, UnsignedInt maxCount, WeaponSlotType slot)
{
	if (maxCount < showCount) { DEBUG_CRASH(("Someone is trying to show more projectiles than they have.")); return; }
	Clip &clip = m_clips[slot];
	const bool same = clip.known && clip.show == showCount && clip.max == maxCount && nearby::mode != nearby::OLD;
	if (same && nearby::mode != nearby::COMPARE) return;
	const std::vector<Bool> before = same ? hiddenParts() : std::vector<Bool>();

	const UnsignedInt gone = maxCount - showCount;
	std::vector<ModelConditionInfo::HideShowSubObjInfo> parts;
	const AsciiString &all = m_curState->m_weaponProjectileHideShowName[slot];
	if (all.isNotEmpty()) parts.push_back({all, gone > 0});
	else for (UnsignedInt i = 0; i < maxCount; ++i)
	{
		parts.push_back({AsciiString(), i < gone});
		parts.back().subObjName.format("%s%02d", m_curState->m_weaponProjectileLaunchBoneName[slot].str(), i + 1);
	}
	doHideShowSubObjs(parts.data(), parts.data() + parts.size());
	clip = {showCount, maxCount, TRUE};
	if (!same) return;
	if (before != hiddenParts()) nearby::differs("shots shown on a model: %u of %u in slot %d", showCount, maxCount, (Int)slot);
	++nearby::compared[nearby::CLIPS];
}

// ---- smoke and fire on bones

void W3DModelDraw::stopClientParticleSystems()
{
	for (const ParticleSysTrackerType &t : m_particleSystemIDs) if (ParticleSystem *system = TheParticleSystemManager->findParticleSystem(t.id)) system->destroy();
	m_particleSystemIDs.clear();
}

void W3DModelDraw::recalcBonesForClientParticleSystems()
{
	if (!m_needRecalcBoneParticleSystems) return;
	m_needRecalcBoneParticleSystems = false;
	const Drawable *draw = getDrawable();
	if (!draw || !m_curState || draw->testDrawableStatus(DRAWABLE_STATUS_NO_STATE_PARTICLES)) return;
	for (const ParticleSysBoneInfo &info : m_curState->m_particleSysBones)
	{
		ParticleSystem *system = TheParticleSystemManager->createParticleSystem(info.particleSystemTemplate);
		if (!system) continue;
		Coord3D pos; pos.zero();
		Real turn = 0;
		const Int bone = m_renderObject ? m_renderObject->Get_Bone_Index(info.boneName.str()) : 0;
		if (bone) // where it is in the model: the system moves with the unit
		{
			const Matrix3D place = m_renderObject->Get_Transform();
			Matrix3D middle(true);
			middle.Scale(draw->getScale());
			m_renderObject->Set_Transform(middle);
			const Matrix3D &m = m_renderObject->Get_Bone_Transform(bone);
			toCoord(m, pos);
			turn = m.Get_Z_Rotation();
			m_renderObject->Set_Transform(place);
		}
		system->setPosition(&pos);
		system->rotateLocalTransformZ(turn);
		system->attachToDrawable(draw);
		system->setSaveable(FALSE);
		if (draw->isDrawableEffectivelyHidden() || m_fullyObscuredByShroud) system->stop();
		m_particleSystemIDs.push_back({system->getSystemID(), bone});
	}
}

Bool W3DModelDraw::updateBonesForClientParticleSystems()
{
	if (!getDrawable() || !m_curState || !m_renderObject) return TRUE;
	for (const ParticleSysTrackerType &t : m_particleSystemIDs)
	{
		ParticleSystem *system = TheParticleSystemManager->findParticleSystem(t.id);
		if (!system || !t.boneIndex) continue;
		const Matrix3D &m = m_renderObject->Get_Bone_Transform(t.boneIndex);
		Coord3D pos; toCoord(m, pos);
		system->setPosition(&pos);
		system->rotateLocalTransformZ(m.Get_Z_Rotation());
		system->setLocalTransform(&m);
		system->setSkipParentXfrm(true);
	}
	return TRUE;
}

// ---- questions of the rules and of other pictures

const ModelConditionInfo *W3DModelDraw::findBestInfo(const ModelConditionFlags &c) const { return getW3DModelDrawModuleData()->findBestInfo(c); }

Int W3DModelDraw::getPristineBonePositionsForConditionState(const ModelConditionFlags &condition, const char *boneNamePrefix, Int startIndex, Coord3D *positions, Matrix3D *transforms, Int maxBones) const
{
	const ModelConditionInfo *state = findBestInfo(condition);
	if (!state) return 0;
	state->validate(state == m_curState ? m_renderObject : nullptr, getDrawable()->getScale(), *getW3DModelDrawModuleData());
	return numbered(boneNamePrefix, startIndex, maxBones, positions, transforms, [&](char *name, Matrix3D &place)
	{
		for (char *c = name; *c; ++c) *c = tolower(*c);
		if (const Matrix3D *m = state->findPristineBone(NAMEKEY(name), nullptr)) { place = *m; return true; }
		const Object *obj = getDrawable()->getObject(); // the callers get this for the one that is missing
		if (obj) place = *obj->getTransformMatrix(); else place.Make_Identity();
		return false;
	});
}

Int W3DModelDraw::getCurrentBonePositions(const char *boneNamePrefix, Int startIndex, Coord3D *positions, Matrix3D *transforms, Int maxBones) const
{
	if (!m_renderObject) return 0;
	const Matrix3D whole = m_renderObject->Get_Transform();
	Matrix3D back;
	whole.Get_Orthogonal_Inverse(back);
	back.Scale(getDrawable()->getScale());
	return numbered(boneNamePrefix, startIndex, maxBones, positions, transforms, [&](const char *name, Matrix3D &place)
	{
		const Int bone = m_renderObject->Get_Bone_Index(name);
		if (bone == 0) return false;
		place = m_renderObject->Get_Bone_Transform(bone);
		place.preMul(back);
		return true;
	});
}

Bool W3DModelDraw::getCurrentWorldspaceClientBonePositions(const char *boneName, Matrix3D &transform) const
{
	const Int bone = m_renderObject ? m_renderObject->Get_Bone_Index(boneName) : 0;
	if (bone) transform = m_renderObject->Get_Bone_Transform(bone);
	return bone != 0;
}

Bool W3DModelDraw::clientOnly_getRenderObjBoneTransform(const AsciiString &boneName, Matrix3D *set_tm) const
{
	if (!m_renderObject) return FALSE;
	const Int bone = m_renderObject->Get_Bone_Index(boneName.str());
	if (bone) *set_tm = m_renderObject->Get_Bone_Transform(bone); else set_tm->Make_Identity();
	return bone != 0;
}

Bool W3DModelDraw::getProjectileLaunchOffset(const ModelConditionFlags &condition, WeaponSlotType wslot, Int specificBarrelToUse, Matrix3D *launchPos, WhichTurretType tur, Coord3D *turretRotPos, Coord3D *turretPitchPos) const
{
	const ModelConditionInfo *state = findBestInfo(condition);
	if (!state) return FALSE;
	const W3DModelDrawModuleData *data = getW3DModelDrawModuleData();
	state->validate(nullptr, getDrawable()->getScale(), *data);
	const ModelConditionInfo::WeaponBarrelInfoVec &barrels = state->m_weaponBarrelInfoVec[wslot];
	const bool found = launchPos && !barrels.empty();
	if (found)
	{
		*launchPos = barrels[specificBarrelToUse < 0 || specificBarrelToUse >= (Int)barrels.size() ? 0 : specificBarrelToUse].m_projectileOffsetMtx;
		if (tur != TURRET_INVALID)
		{
			launchPos->Pre_Rotate_Z(state->m_turrets[tur].m_turretArtAngle);
			launchPos->Pre_Rotate_Y(-state->m_turrets[tur].m_turretArtPitch);
		}
	}
	if (turretRotPos) turretRotPos->zero();
	if (turretPitchPos) turretPitchPos->zero();
	if (tur == TURRET_INVALID) return found;
	const Vector3 *offset = data->getAttachToDrawableBoneOffset(getDrawable());
	const auto where = [&](NameKeyType name, Coord3D *pos)
	{
		if (!pos) return;
		if (name != NAMEKEY_INVALID) state->findPristineBonePos(name, *pos);
		if (offset) { pos->x += offset->X; pos->y += offset->Y; pos->z += offset->Z; }
	};
	where(state->m_turrets[tur].m_turretAngleNameKey, turretRotPos);
	where(state->m_turrets[tur].m_turretPitchNameKey, turretPitchPos);
	return found;
}

Int W3DModelDraw::getBarrelCount(WeaponSlotType wslot) const
{
	return m_curState && (m_curState->m_validStuff & ModelConditionInfo::BARRELS_VALID) ? (Int)m_curState->m_weaponBarrelInfoVec[wslot].size() : 0;
}

Bool W3DModelDraw::handleWeaponFireFX(WeaponSlotType wslot, Int specificBarrelToUse, const FXList *fxl, Real weaponSpeed, const Coord3D *victimPos, Real damageRadius)
{
	s_flashSeen.erase(this);
	if (getBarrelCount(wslot) == 0) return FALSE;
	const ModelConditionInfo::WeaponBarrelInfoVec &barrels = m_curState->m_weaponBarrelInfoVec[wslot];
	if (specificBarrelToUse < 0 || specificBarrelToUse >= (Int)barrels.size()) specificBarrelToUse = 0;
	const ModelConditionInfo::WeaponBarrelInfo &barrel = barrels[specificBarrelToUse];
	const bool handled = fxl && barrel.m_fxBone && m_renderObject;
	if (handled)
	{
		const Object *obj = getDrawable()->getObject();
		if (!m_renderObject->Is_Hidden() || !obj)
		{
			const Matrix3D &m = m_renderObject->Get_Bone_Transform(barrel.m_fxBone);
			Coord3D pos; toCoord(m, pos);
			FXList::doFXPos(fxl, &pos, &m, weaponSpeed, victimPos, damageRadius);
		}
		else // a hidden model stands still somewhere
		{
			Coord3D pos = *obj->getPosition();
			FXList::doFXPos(fxl, &pos, obj->getTransformMatrix(), weaponSpeed, victimPos, damageRadius);
		}
	}
	if (barrel.m_recoilBone || barrel.m_muzzleFlashBone)
	{
		for (int slot = 0; slot < WEAPONSLOT_COUNT; ++slot) if (m_weaponRecoilInfoVec[slot].size() < m_curState->m_weaponBarrelInfoVec[slot].size()) m_weaponRecoilInfoVec[slot].resize(m_curState->m_weaponBarrelInfoVec[slot].size());
		WeaponRecoilInfo &now = m_weaponRecoilInfoVec[wslot][specificBarrelToUse];
		now.m_state = WeaponRecoilInfo::RECOIL_START;
		now.m_recoilRate = getW3DModelDrawModuleData()->m_initialRecoil.atRate(BaseFps);
		now.m_waited = -1;
		if (barrel.m_muzzleFlashBone && barrel.setMuzzleFlashHidden(m_renderObject, FALSE)) forgetClips();
	}
	return handled;
}
