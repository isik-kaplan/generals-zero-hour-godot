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

// Coldwake: what is shown of a battle. Derived from EA's W3DScene.cpp.
#include "W3DDevice/GameClient/W3DScene.h"
#include "Common/GlobalData.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "WW3D2/camera.h"
#include "WWMath/castres.h"
#include "WWMath/lineseg.h"

RenderObjClass *RTS3DScene::castRay(const LineSegClass &ray, int kinds) const
{
	RenderObjClass *found = nullptr;
	LineSegClass left = ray; // up to the closest thing so far
	CastResultStruct result;
	for (RenderObjClass *object = first(); object; object = object->nextInScene())
	{
		if (!(object->Get_Collision_Type() & kinds) || !object->Is_Really_Visible()) continue;
		const SphereClass &sphere = object->Get_Bounding_Sphere();
		const Vector3 to(sphere.Center - left.Get_P0());
		const Real along = Vector3::Dot_Product(to, left.Get_Dir());
		if (sphere.Radius * sphere.Radius - (Vector3::Dot_Product(to, to) - along * along) < 0.0f || !object->Cast_Ray(left, result)) continue;
		found = object;
		Vector3 end;
		left.Compute_Point(result.Fraction, &end);
		left.Set(ray.Get_P0(), end);
		result.Fraction = 1.0f;
	}
	return found;
}

void RTS3DScene::Visibility_Check(const CameraClass *camera)
{
#ifdef DIRTY_CONDITION_FLAGS
	StDrawableDirtyStuffLocker lockDirtyStuff;
#endif
	Int clear = 0, covering = 0, covered = 0;
	const bool marks = TheGlobalData->m_enableBehindBuildingMarkers && TheGameLogic && TheGameLogic->getShowBehindBuildingMarkers();
	const UnsignedInt now = std::max<UnsignedInt>(TheGameLogic ? TheGameLogic->getFrame() : 0, TheGlobalData->m_defaultOcclusionDelay + 1);
	for (RenderObjClass *object = first(); object; object = object->nextInScene())
	{
		object->Set_Visible(false);
		if (object->Is_Hidden() || camera->Cull_Sphere(object->Get_Bounding_Sphere())) continue;
		DrawableInfo *info = (DrawableInfo *)object->Get_User_Data();
		Drawable *draw = info ? info->m_drawable : nullptr;
		if (draw)
		{
			info->m_flags = DrawableInfo::ERF_IS_NORMAL;
			if (draw->isDrawableEffectivelyHidden() || draw->getFullyObscuredByShroud()) continue;
			const bool seeThrough = draw->getEffectiveOpacity() != 1.0f && clear < TheGlobalData->m_maxVisibleTranslucentObjects;
			if (seeThrough) { ++clear; info->m_flags |= DrawableInfo::ERF_IS_TRANSLUCENT; }
			if (marks)
			{
				Object *owner = draw->getObject();
				if (draw->isKindOf(KINDOF_STRUCTURE) && covering < TheGlobalData->m_maxVisibleOccluderObjects)
				{
					if (!seeThrough) ++covering;
					info->m_flags |= DrawableInfo::ERF_POTENTIAL_OCCLUDER;
				}
				else if (owner && (draw->isKindOf(KINDOF_SCORE) || draw->isKindOf(KINDOF_SCORE_CREATE) || draw->isKindOf(KINDOF_SCORE_DESTROY) || draw->isKindOf(KINDOF_MP_COUNT_FOR_VICTORY)) &&
					owner->getSafeOcclusionFrame() <= now && covered < TheGlobalData->m_maxVisibleOccludeeObjects)
				{
					++covered;
					info->m_flags |= DrawableInfo::ERF_POTENTIAL_OCCLUDEE;
				}
			}
		}
		object->Set_Visible(true);
	}
}

W3DDynamicLight *RTS3DScene::getADynamicLight()
{
	for (W3DDynamicLight &light : m_lights) if (!light.isEnabled()) { light.setEnabled(true); return &light; }
	m_lights.emplace_front();
	return &m_lights.front();
}
