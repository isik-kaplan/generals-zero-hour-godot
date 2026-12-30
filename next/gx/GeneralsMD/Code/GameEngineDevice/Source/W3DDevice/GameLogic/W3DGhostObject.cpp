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

// Coldwake: EA's W3DGhostObject, shortened. What it writes into saved games is as before.
#include "Common/GlobalData.h"
#include "Common/HostApp.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameLogic/W3DGhostObject.h"
#include "WW3D2/rendobj.h"
#include "models/figure.h"
#include "models/material.h"
#include "models/mesh_model.h"
#include "models/store.h"
#include <algorithm>

namespace
{
RenderObjClass::Material_Override standsStill;

// Nothing moves or flashes in what is only remembered.
void freeze(RenderObjClass *model)
{
	if (!model || model->Class_ID() != RenderObjClass::CLASSID_HLOD) return;
	for (Int i = 0; i < model->Get_Num_Sub_Objects(); ++i)
	{
		RenderObjClass *part = model->Get_Sub_Object(i);
		if (part && part->Class_ID() == RenderObjClass::CLASSID_MESH)
		{
			if (MaterialInfoClass *materials = part->Get_Material_Info())
			{
				for (Int j = 0; j < materials->Vertex_Material_Count(); ++j)
				{
					const models::Motion *motion = materials->Peek_Vertex_Material(j)->motion[0].get();
					if (motion && motion->kind() == models::Motion::LINEAR) part->Set_User_Data(&standsStill);
				}
				materials->Release_Ref();
			}
			if (part->Get_Name() && strstr(part->Get_Name(), "MUZZLEFX")) part->Set_Hidden(true);
		}
		if (part) part->Release_Ref();
	}
}

RenderObjClass *copyOf(RenderObjClass *model)
{
	RenderObjClass *copy = model->Clone();
	copy->Set_ObjectColor(model->Get_ObjectColor());
	copy->Set_Transform(model->Get_Transform());
	if (model->Class_ID() == RenderObjClass::CLASSID_HLOD)
	{
		float frame, speed;
		int mode, frames;
		HAnimClass *motion = ((HLodClass *)model)->Peek_Animation_And_Info(frame, frames, mode, speed);
		copy->Set_Animation(motion, frame);
		freeze(copy);
	}
	return copy;
}

// Where the model and its parts stand and which are hidden. Parts that the model no longer has are read and dropped.
void xferModel(Xfer *xfer, RenderObjClass *model)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	Matrix3D place(true);
	if (model) place = model->Get_Transform();
	xfer->xferUser(&place, sizeof(Matrix3D));
	if (loading && model) model->Set_Transform(place);
	Int parts = model ? model->Get_Num_Sub_Objects() : 0;
	xfer->xferInt(&parts);
	for (Int i = 0; i < parts; ++i)
	{
		AsciiString name;
		RenderObjClass *part = loading ? nullptr : model->Get_Sub_Object(i);
		if (part) name.set(part->Get_Name());
		xfer->xferAsciiString(&name);
		if (loading && model) part = model->Get_Sub_Object_By_Name(name.str());
		Bool visible = part && part->Is_Not_Hidden_At_All();
		xfer->xferBool(&visible);
		if (part) place = part->Get_Transform();
		xfer->xferUser(&place, sizeof(Matrix3D));
		if (!part) continue;
		if (loading)
		{
			part->Set_Hidden(!visible);
			part->Set_Transform(place);
		}
		if (part->Class_ID() == RenderObjClass::CLASSID_HLOD) ((HLodClass *)part)->Friend_Set_Hierarchy_Valid(TRUE);
		part->Release_Ref();
	}
	if (model) model->Set_Sub_Object_Transforms_Dirty(FALSE); // they stand where they should
}

void dropObscured(Drawable *draw)
{
	draw->setFullyObscuredByShroud(true); // its shadow and particles too
	draw->setShroudClearFrame(InvalidShroudClearFrame); // until the fog is gone again
}
}

W3DGhostObject::W3DGhostObject(Object *object, PartitionData *place)
{
	updateParentObject(object, place);
	m_parentGeometryType = (GeometryType)0;
	m_info.m_ghostObject = this;
}

W3DGhostObject::~W3DGhostObject()
{
	for (auto &models : m_models)
		for (RenderObjClass *model : models)
		{
			model->Remove();
			model->Release_Ref();
		}
}

std::vector<RenderObjClass *> W3DGhostObject::realModels() const
{
	std::vector<RenderObjClass *> found;
	Drawable *draw = m_parentObject ? m_parentObject->getDrawable() : nullptr;
	if (draw)
		for (DrawModule **module = draw->getDrawModules(); *module; ++module)
			if (const ObjectDrawInterface *drawn = (*module)->getObjectDrawInterface())
				if (RenderObjClass *model = ((W3DModelDraw *)drawn)->getRenderObject()) found.push_back(model); // none while a module is switched off
	return found;
}

// The building has just gone into the fog.
void W3DGhostObject::snapShot(int player)
{
	Drawable *draw = m_parentObject->getDrawable();
	if (draw->isDrawableEffectivelyHidden()) return;
	dropObscured(draw);
	const std::vector<RenderObjClass *> real = realModels();
	std::vector<RenderObjClass *> &kept = m_models[player];
	for (size_t i = 0; i < real.size(); ++i)
	{
		RenderObjClass *copy = copyOf(real[i]);
		copy->Set_User_Data(&m_info);
		if (i < kept.size())
		{
			kept[i]->Remove();
			kept[i]->Release_Ref();
			kept[i] = copy;
		}
		else kept.push_back(copy);
		if (player != TheGhostObjectManager->getLocalPlayerIndex()) continue;
		real[i]->Remove();
		W3DDisplay::m_3DScene->Add_Render_Object(copy);
	}
	if (real.empty()) return;
	// in case the building goes; the same for all players, since only buildings that stand still are remembered
	const GeometryInfo &shape = m_parentObject->getGeometryInfo();
	m_parentGeometryType = shape.getGeomType();
	m_parentGeometryIsSmall = shape.getIsSmall();
	m_parentGeometryMajorRadius = shape.getMajorRadius();
	m_parentGeometryminorRadius = shape.getMinorRadius();
	m_parentPosition = *m_parentObject->getPosition();
	m_parentAngle = m_parentObject->getOrientation();
}

void W3DGhostObject::freeSnapShot(int player)
{
	if (m_models[player].empty()) return;
	if (player == TheGhostObjectManager->getLocalPlayerIndex())
	{
		hide(player);
		showReal();
	}
	for (RenderObjClass *model : m_models[player]) model->Release_Ref();
	m_models[player].clear();
}

void W3DGhostObject::hideReal()
{
	if (!m_parentObject || !m_parentObject->getDrawable()) return;
	dropObscured(m_parentObject->getDrawable());
	for (RenderObjClass *model : realModels()) model->Remove();
}

void W3DGhostObject::showReal()
{
	if (interfaceIsOff(TheGlobalData->m_headless) || !m_parentObject || !m_parentObject->getDrawable()) return;
	m_parentObject->getDrawable()->setFullyObscuredByShroud(false);
	for (RenderObjClass *model : realModels())
		if (!model->Is_In_Scene()) W3DDisplay::m_3DScene->Add_Render_Object(model); // it is there if the building got another model in the fog
}

Bool W3DGhostObject::show(int player)
{
	Bool changed = false;
	for (RenderObjClass *model : m_models[player])
		if (!model->Is_In_Scene())
		{
			W3DDisplay::m_3DScene->Add_Render_Object(model);
			changed = true;
		}
	return changed;
}

Bool W3DGhostObject::hide(int player)
{
	Bool changed = false;
	for (RenderObjClass *model : m_models[player]) changed |= model->Remove();
	return changed;
}

void W3DGhostObject::xfer(Xfer *xfer)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	GhostObject::xfer(xfer);
	xfer->xferObjectID(&m_info.m_shroudStatusObjectID);
	xfer->xferInt(&m_info.m_flags);
	DrawableID drawable = m_info.m_drawable ? m_info.m_drawable->getID() : INVALID_DRAWABLE_ID;
	xfer->xferDrawableID(&drawable);
	if (loading) m_info.m_drawable = TheGameClient->findDrawableByID(drawable);

	UnsignedByte known = 0; // players who remember it
	for (auto &models : m_models)
	{
		UnsignedByte count = (UnsignedByte)models.size();
		xfer->xferUnsignedByte(&count);
		for (Int i = 0; i < count; ++i)
		{
			RenderObjClass *model = loading ? nullptr : models[i];
			AsciiString name;
			Real scale = 1.0f;
			UnsignedInt color = 0;
			if (model)
			{
				name.set(model->Get_Name());
				scale = model->Get_ObjectScale();
				color = model->Get_ObjectColor();
			}
			xfer->xferAsciiString(&name);
			xfer->xferReal(&scale);
			xfer->xferUnsignedInt(&color);
			if (loading && (model = W3DDisplay::m_assetManager->Create_Render_Obj(name.str(), scale, color)) != nullptr)
			{
				freeze(model);
				model->Set_User_Data(&m_info);
				models.push_back(model);
			}
			xferModel(xfer, model);
		}
		if (!models.empty()) ++known;
	}

	xfer->xferUnsignedByte(&known);
	UnsignedByte player = 0;
	for (Int i = 0; i < known; ++i, ++player)
	{
		ObjectShroudStatus before = OBJECTSHROUD_INVALID;
		if (!loading)
		{
			while (m_models[player].empty()) ++player;
			before = m_partitionData->friend_getShroudednessPrevious(player);
		}
		xfer->xferUnsignedByte(&player);
		xfer->xferUser(&before, sizeof(ObjectShroudStatus));
		if (!loading) continue;
		if (player >= MAX_PLAYER_COUNT) throw INI_INVALID_DATA;
		m_partitionData->friend_setShroudednessPrevious(player, before);
	}
}

void W3DGhostObject::loadPostProcess()
{
	GhostObject::loadPostProcess();
	if (show(TheGhostObjectManager->getLocalPlayerIndex())) hideReal();
}

void W3DGhostObjectManager::reset()
{
	GhostObjectManager::reset();
	each([&](W3DGhostObject *ghost) // those whose building is gone have a place of their own
	{
		if (ghost->m_parentObject) return;
		ThePartitionManager->unRegisterGhostObject(ghost);
		removeGhostObject(ghost);
	});
	each([&](W3DGhostObject *ghost) { removeGhostObject(ghost); });
}

GhostObject *W3DGhostObjectManager::addGhostObject(Object *object, PartitionData *place)
{
	if (m_lockGhostObjects || m_saveLockGhostObjects) return nullptr;
	m_ghosts.push_back(NEW W3DGhostObject(object, place));
	return m_ghosts.back();
}

void W3DGhostObjectManager::removeGhostObject(GhostObject *object)
{
	const auto it = std::find(m_ghosts.rbegin(), m_ghosts.rend(), object);
	if (it == m_ghosts.rend()) return;
	W3DGhostObject *ghost = *it;
	ghost->freeSnapShot(m_localPlayer); // shows the building again
	m_ghosts.erase(std::next(it).base());
	delete ghost;
}

void W3DGhostObjectManager::setLocalPlayerIndex(int player)
{
	const int before = getLocalPlayerIndex();
	if (player == before) return;
	GhostObjectManager::setLocalPlayerIndex(player);
	each([&](W3DGhostObject *ghost)
	{
		const Bool hidden = ghost->hide(before);
		const Bool shown = ghost->m_partitionData->getShroudedStatus(player) >= OBJECTSHROUD_FOGGED && ghost->show(player);
		if (hidden && !shown) ghost->showReal();
		else if (!hidden && shown) ghost->hideReal();
	});
	for (Drawable *draw = TheGameClient->firstDrawable(); draw; draw = draw->getNextDrawable()) // at once, also while the game is paused
	{
		const Object *object = draw->getObject();
		if (!object) continue;
		if (object->getShroudedStatus(player) >= OBJECTSHROUD_FOGGED) dropObscured(draw);
		else draw->setFullyObscuredByShroud(false);
	}
}

// Whoever sees the place of a building that is gone forgets it; asking for the fog there does that.
void W3DGhostObjectManager::updateOrphanedObjects(int *players, int count)
{
	each([&](W3DGhostObject *ghost)
	{
		if (ghost->m_parentObject) return;
		Bool remembered = false;
		for (int i = 0; players && i < count; ++i)
		{
			if (!ghost->m_models[players[i]].empty()) ghost->m_partitionData->getShroudedStatus(players[i]);
			remembered |= !ghost->m_models[players[i]].empty();
		}
		ghost->m_partitionData->getShroudedStatus(m_localPlayer);
		if (remembered || !ghost->m_models[m_localPlayer].empty()) return;
		ThePartitionManager->unRegisterGhostObject(ghost);
		ghost->m_partitionData = nullptr;
		removeGhostObject(ghost);
	});
}

// A script moves the border of the map: the grid is made anew, and what is remembered goes through that.
void W3DGhostObjectManager::releasePartitionData()
{
	each([&](W3DGhostObject *ghost)
	{
		if (!ghost->m_parentObject) ThePartitionManager->unRegisterGhostObject(ghost);
		else ghost->m_partitionData->friend_setGhostObject(nullptr);
		ghost->m_partitionData = nullptr;
	});
}

void W3DGhostObjectManager::restorePartitionData()
{
	each([&](W3DGhostObject *ghost)
	{
		if (ghost->m_parentObject)
		{
			ghost->m_partitionData = ghost->m_parentObject->friend_getPartitionData();
			ghost->m_partitionData->friend_setGhostObject(ghost);
		}
		else ThePartitionManager->registerGhostObject(ghost);
		for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
			if (!ghost->m_models[i].empty()) ghost->m_partitionData->friend_setShroudednessPrevious(i, OBJECTSHROUD_FOGGED);
	});
}

void W3DGhostObjectManager::xfer(Xfer *xfer)
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	GhostObjectManager::xfer(xfer);
	UnsignedShort count = (UnsignedShort)m_ghosts.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_SAVE)
	{
		each([&](W3DGhostObject *ghost)
		{
			ObjectID id = ghost->m_parentObject ? ghost->m_parentObject->getID() : INVALID_ID;
			xfer->xferObjectID(&id);
			xfer->xferSnapshot(ghost);
		});
		return;
	}
	TheGhostObjectManager->saveLockGhostObjects(FALSE);
	for (Int i = 0; i < count; ++i)
	{
		ObjectID id;
		xfer->xferObjectID(&id);
		Object *object = TheGameLogic->findObjectByID(id);
		PartitionData *place = object ? object->friend_getPartitionData() : nullptr;
		GhostObject *ghost = addGhostObject(object, place);
		if (place) place->friend_setGhostObject(ghost);
		else ThePartitionManager->registerGhostObject(ghost);
		xfer->xferSnapshot(ghost);
	}
}
