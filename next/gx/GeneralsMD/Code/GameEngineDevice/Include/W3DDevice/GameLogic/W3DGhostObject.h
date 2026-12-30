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

// Coldwake: what players remember of buildings that lie in the fog: copies of their models as they were seen last. EA's W3DGhostObject, shortened.
#pragma once

#include "Common/GameCommon.h"
#include "GameClient/DrawableInfo.h"
#include "GameLogic/GhostObject.h"
#include <vector>

class RenderObjClass;

class W3DGhostObject : public GhostObject
{
	friend class W3DGhostObjectManager;

public:
	W3DGhostObject(Object *object, PartitionData *place);
	virtual ~W3DGhostObject() override;
	virtual void snapShot(int player) override;
	virtual void freeSnapShot(int player) override;
	virtual void updateParentObject(Object *object, PartitionData *place) override { m_parentObject = object; m_partitionData = place; }

protected:
	virtual void xfer(Xfer *xfer) override;
	virtual void loadPostProcess() override;

private:
	std::vector<RenderObjClass *> realModels() const; // of the building itself
	void hideReal();
	void showReal();
	Bool show(int player); // the copies; true if that changed something
	Bool hide(int player);

	std::vector<RenderObjClass *> m_models[MAX_PLAYER_COUNT];
	DrawableInfo m_info;
};

class W3DGhostObjectManager : public GhostObjectManager
{
public:
	virtual ~W3DGhostObjectManager() override { reset(); }
	virtual void reset() override;
	virtual GhostObject *addGhostObject(Object *object, PartitionData *place) override;
	virtual void removeGhostObject(GhostObject *ghost) override;
	virtual void setLocalPlayerIndex(int player) override;
	virtual void updateOrphanedObjects(int *players, int count) override;
	virtual void releasePartitionData() override;
	virtual void restorePartitionData() override;

protected:
	virtual void xfer(Xfer *xfer) override;

private:
	template <class F> void each(F f) { for (size_t i = m_ghosts.size(); i-- > 0;) f(m_ghosts[i]); } // the newest first; f may remove the one it gets

	std::vector<W3DGhostObject *> m_ghosts;
};
