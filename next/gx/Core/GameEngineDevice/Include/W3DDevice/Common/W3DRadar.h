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

// Coldwake: what the radar shows: the ground, the dots, the fog, heroes, events and the part of the map that the camera sees. EA's W3DRadar, shortened.
#pragma once

#include "Common/Radar.h"
#include "GameClient/Image.h"
#include "flat/texture.h"

class W3DRadar : public Radar
{
public:
	W3DRadar();
	virtual ~W3DRadar() override;

	virtual void init() override;
	virtual void update() override;
	virtual void reset() override;
	virtual void newMap(TerrainLogic *terrain) override;
	virtual void draw(Int x, Int y, Int width, Int height) override;
	virtual void clearShroud() override;
	virtual void setShroudLevel(Int x, Int y, CellShroudStatus setting) override;
	virtual void beginSetShroudLevel() override { m_manyCells = TRUE; }
	virtual void endSetShroudLevel() override { m_manyCells = FALSE; m_fog.picture->changed(); }
	virtual void refreshTerrain(TerrainLogic *terrain) override;
	virtual void refreshObjects() override;
	virtual void notifyViewChanged() override { m_viewMoved = TRUE; }

private:
	struct Layer { TextureClass *picture = nullptr; Image *image = nullptr; }; // one point for each cell of the radar, its first row at the bottom
	struct Place { ICoord2D at, size; }; // where on the screen the map is drawn

	ICoord2D cellOf(const Coord3D &world) const;
	static ICoord2D pixelOf(const ICoord2D &cell, const Place &place);
	RGBColor shaded(RGBColor color, Real height, Real hiZ, Real midZ, Real loZ) const; // lighter above midZ, darker below
	void paintGround(TerrainLogic *terrain);
	void paintDots();
	void drawHeroes(const Place &place);
	void drawEvent(const Place &place, const RadarEvent &event);
	void drawView(const Place &place);

	Layer m_ground, m_dots, m_fog;
	Bool m_manyCells = FALSE;             // between beginSetShroudLevel and endSetShroudLevel
	Bool m_viewMoved = TRUE;              // the corners are only asked for then: they would jitter from rounding if they were asked for in every picture
	ICoord2D m_corners[4] = {};           // each as the way from the one before
	UnsignedInt m_dotsFrame = 0xffffffffu; // when the dots were painted last
};
