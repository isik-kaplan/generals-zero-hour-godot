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

// The rippling water surface of a few missions (the dam breaks). The match reads and moves it, nothing here draws.
// Taken out of WaterRenderObjClass, whose numbers it keeps. It belongs to the simulation: TerrainLogic settles it once per 30th of
// a second, so every computer sees the same water.

#pragma once

#include <vector>
#include "Common/Snapshot.h"
#include "WWMath/matrix3d.h"
#include "WWMath/vector2.h"
#include "WWMath/vector3.h"

class WaterSurface : public Snapshot
{
public:
	void enable( Bool on );		///< makes the points when there are none
	void reset();							///< flat and at rest
	void settle();						///< moves the points by one 30th of a second

	void setHeightClamps( Real low, Real high ) { m_low = low; m_high = high; }
	void setAttenuation( Real a, Real b, Real c, Real range );
	void setTransform( Real angle, Real x, Real y, Real z );
	void setTransform( const Matrix3D &transform ) { m_transform = transform; } ///< origin and directions stay, as they always did
	const Matrix3D &getTransform() const { return m_transform; }
	void setResolution( Real cellsX, Real cellsY, Real cellSize );
	Bool isEnabled() const { return m_enabled; }
	Bool isMoving() const { return m_inMotion; }
	void getResolution( Real *cellsX, Real *cellsY, Real *cellSize ) const;

	void changeHeight( Real worldX, Real worldY, Real delta );
	void addVelocity( Real worldX, Real worldY, Real velocity, Real preferredHeight );
	Bool getHeight( Real worldX, Real worldY, Real *height ) const; ///< FALSE: beside the surface, or this map has none
	/// For drawing: the first point (its height is that of the still water), the way to the next one in a row and to the next row, and every height.
	void getPoints( Vector3 &first, Vector2 &along, Vector2 &across, Int &perRow, std::vector<float> &heights ) const;

protected:
	virtual void crc( Xfer * ) override {}
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override {}

private:
	struct Point
	{
		Real height = 0.0f;
		Real velocity = 0.0f;
		UnsignedByte moving = 0;
		UnsignedByte preferredHeight = 0; // whole and never negative, as it always was
	};
	struct Area { Int x0, x1, y0, y1; };

	Bool toGrid( Real worldX, Real worldY, Real &gridX, Real &gridY ) const;
	Area around( Real gridX, Real gridY ) const;
	Point &at( Int x, Int y ) { return m_points[ (y + 1) * (m_cellsX + 3) + x + 1 ]; } // one point more on every side
	const Point &at( Int x, Int y ) const { return const_cast<WaterSurface *>(this)->at( x, y ); }

	std::vector<Point> m_points;
	Bool m_enabled = FALSE;
	Bool m_inMotion = FALSE;
	Matrix3D m_transform{ true };
	Vector2 m_origin{ 0.0f, 0.0f };
	Vector2 m_directionX{ 1.0f, 0.0f };
	Vector2 m_directionY{ 1.0f, 0.0f };
	Real m_low = 0.0f, m_high = 0.0f;
	Real m_attenuation[ 3 ] = {};
	Real m_range = 0.0f; ///< in cells
	Real m_cellSize = 10.0f;
	Int m_cellsX = 128, m_cellsY = 128;
};
