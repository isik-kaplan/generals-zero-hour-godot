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

// The trees and small props that are not objects of the match: where they stand, and how they sway, bend, topple and sink.
// Only drawn. The simulation tells it what happened (a building was placed, a unit moved) and never asks it anything.
// The movements are those of the original's W3DTreeBuffer.

#pragma once

#include <string>
#include <unordered_map>
#include <vector>
#include "Common/AsciiString.h"
#include "Common/GameType.h"
#include "Common/Snapshot.h"
#include "WWMath/matrix3d.h"

class GeometryInfo;
class Object;
class W3DTreeDrawModuleData;

class Scenery : public Snapshot
{
public:
	struct Piece
	{
		enum State { UPRIGHT, FALLING, FOGGED, DOWN, GONE };

		AsciiString model;
		const W3DTreeDrawModuleData *tree = nullptr; ///< nullptr: a prop, which never moves
		Coord3D location{};
		Real scale = 1.0f;
		Real angle = 0.0f;
		State state = UPRIGHT;

		Real push = 0.0f;					///< 0 upright, 1 bent aside as far as it goes
		Real pushStep = 0.0f;
		Real pushX = 0.0f, pushY = 0.0f;
		UnsignedInt pushFrame = 0;
		ObjectID pusher = INVALID_ID;

		Matrix3D fall{ true };		///< of a toppling tree, with its location
		Coord3D fallDirection{};
		Real fallen = 0.0f;				///< angle so far
		Real fallSpeed = 0.0f;
		Real fallGain = 0.0f;
		Real sinkSteps = 0.0f;		///< left until it is gone
	};

	void clear();
	void add( const AsciiString &model, const Coord3D &location, Real scale, Real angle, const W3DTreeDrawModuleData *tree );
	void removeForConstruction( const Coord3D *pos, const GeometryInfo &geom, Real angle );
	void unitMoved( const Object *unit );
	void step(); ///< one step of the match

	const std::vector<Piece> &pieces() const { return m_pieces; } ///< an index stays the same thing until clear
	Matrix3D transform( size_t index ) const;

protected:
	virtual void crc( Xfer * ) override {}
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override {}

private:
	enum { SWAYS = 10 };

	void enter( size_t index );
	void topple( Piece &p, const Coord3D &direction );
	void fall( Piece &p, Real time );
	void stepSway( Real time );

	std::vector<Piece> m_pieces;
	std::unordered_map<Int, std::vector<UnsignedInt>> m_near;	///< trees that can move, by square of the map
	std::vector<UnsignedInt> m_moving;
	std::unordered_map<std::string, Real> m_radius;						///< of a prop's model
	Short m_breeze = -1;
	Real m_swayAt[ SWAYS ] = {}, m_swayStep[ SWAYS ] = {}, m_swaySize[ SWAYS ] = {};
	Vector3 m_sway[ SWAYS ];
};

extern Scenery TheScenery;

/// The square on the ground under a building that is being placed, and in red under what is in its way. Only drawn.
struct Bib
{
	ObjectID object = INVALID_ID;
	DrawableID drawable = INVALID_DRAWABLE_ID;
	Real x = 0.0f, y = 0.0f, angle = 0.0f, sizeX = 0.0f, sizeY = 0.0f;
	Bool red = FALSE;
};
extern std::vector<Bib> TheBibs;
