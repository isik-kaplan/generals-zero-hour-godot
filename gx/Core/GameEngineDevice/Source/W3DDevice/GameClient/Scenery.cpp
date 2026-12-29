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

#include "W3DDevice/GameClient/Scenery.h"

#include <algorithm>
#include <math.h>

#include "Common/GameState.h"
#include "Common/GameUtility.h"
#include "Common/Geometry.h"
#include "Common/Xfer.h"
#include "GameClient/ClientRandomValue.h"
#include "GameClient/FXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "W3DDevice/GameClient/Module/W3DTreeDraw.h"
#include "WW3D2/assetmgr.h"
#include "WW3D2/rendobj.h"

Scenery TheScenery;
std::vector<Bib> TheBibs;

static const Real TREE_RADIUS = 7.0f; // taken for every tree
static const Real FLAT = PI/2 - PI/64; // a tree on the ground, slightly less than 90 degrees
static const Real SQUARE = 64.0f;

static Int squareOf( Real v ) { return REAL_TO_INT_FLOOR( v / SQUARE ); }
static Int squareKey( Int x, Int y ) { return (y << 16) ^ (x & 0xFFFF); }

void Scenery::clear()
{
	m_pieces.clear();
	m_near.clear();
	m_moving.clear();
	m_breeze = -1;
}

void Scenery::add( const AsciiString &model, const Coord3D &location, Real scale, Real angle, const W3DTreeDrawModuleData *tree )
{
	Piece p;
	p.model = model;
	p.tree = tree;
	p.location = location;
	p.scale = scale;
	p.angle = angle;
	m_pieces.push_back( p );
	enter( m_pieces.size() - 1 );
}

void Scenery::enter( size_t index )
{
	const Piece &p = m_pieces[ index ];
	if( p.tree && (p.tree->m_framesToMoveOutward > 2 || p.tree->m_doTopple) )
		m_near[ squareKey( squareOf( p.location.x ), squareOf( p.location.y ) ) ].push_back( index );
}

void Scenery::removeForConstruction( const Coord3D *pos, const GeometryInfo &geom, Real angle )
{
	for( Piece &p : m_pieces )
	{
		if( p.state == Piece::GONE )
			continue;

		Real radius = TREE_RADIUS;
		if( !p.tree )
		{
			const auto known = m_radius.find( p.model.str() );
			if( known != m_radius.end() )
				radius = known->second;
			else
			{
				RenderObjClass *model = WW3DAssetManager::Get_Instance()->Create_Render_Obj( p.model.str() );
				radius = model ? model->Get_Bounding_Sphere().Radius : 0.0f;
				REF_PTR_RELEASE( model );
				m_radius[ p.model.str() ] = radius;
			}
		}

		const GeometryInfo info( GEOMETRY_CYLINDER, false, 5*radius, 2*radius, 2*radius );
		if( ThePartitionManager->geomCollidesWithGeom( pos, geom, angle, &p.location, info, 0.0f ) )
			p.state = Piece::GONE;
	}
}

void Scenery::unitMoved( const Object *unit )
{
	if( m_near.empty() || unit->isKindOf( KINDOF_IMMOBILE ) )
		return;

	const GeometryInfo &geom = unit->getGeometryInfo();
	Real radius = geom.getMajorRadius();
	if( geom.getGeomType() == GEOMETRY_BOX )
		radius = std::min( radius, geom.getMinorRadius() );
	radius += TREE_RADIUS;

	const Coord3D pos = *unit->getPosition();
	for( Int y = squareOf( pos.y - radius ); y <= squareOf( pos.y + radius ); y++ )
	{
		for( Int x = squareOf( pos.x - radius ); x <= squareOf( pos.x + radius ); x++ )
		{
			const auto square = m_near.find( squareKey( x, y ) );
			if( square == m_near.end() )
				continue;

			for( UnsignedInt index : square->second )
			{
				Piece &p = m_pieces[ index ];
				if( p.state != Piece::UPRIGHT )
					continue;

				Coord3D delta = p.location;
				delta.sub( pos );
				if( delta.lengthSqr() >= radius * radius )
					continue;

				if( unit->getCrusherLevel() > 1 && p.tree->m_doTopple )
				{
					delta.z = 0.0f;
					topple( p, delta );
					m_moving.push_back( index );
				}
				else if( p.tree->m_framesToMoveOutward > 1 )
				{
					const UnsignedInt now = TheGameLogic->getFrame(), before = p.pushFrame;
					p.pushFrame = now;
					if( (p.pusher == unit->getID() && now - before < 3u * logicFramesFromBaseFrames( 1 )) || p.push != 0.0f || p.pushStep != 0.0f )
						continue; // already pushing

					p.pusher = unit->getID();
					const Coord3D *way = unit->getUnitDirectionVector2D();
					const Real side = way->x * delta.y - way->y * delta.x > 0.0f ? 1.0f : -1.0f;
					p.pushX = -way->y * side;
					p.pushY = way->x * side;
					p.pushStep = 1.0f / (Real)p.tree->m_framesToMoveOutward;
					m_moving.push_back( index );
				}
			}
		}
	}
}

void Scenery::topple( Piece &p, const Coord3D &direction )
{
	const Real speed = p.tree->m_minimumToppleSpeed; // no unit pushes harder than this
	p.fallDirection = direction;
	p.fallDirection.normalize();
	p.fallen = 0.0f;
	p.fallSpeed = speed * p.tree->m_initialVelocityPercent;
	p.fallGain = speed * p.tree->m_initialAccelPercent;
	p.fall.Make_Identity();
	p.fall.Set_Translation( Vector3( p.location.x, p.location.y, p.location.z ) );
	p.state = Piece::FALLING;
	FXList::doFXPos( p.tree->m_toppleFX, &p.location );
}

void Scenery::fall( Piece &p, Real time )
{
	const Bool fogged = ThePartitionManager->getPropShroudStatusForPlayer( rts::getObservedOrLocalPlayerIndex_Safe(), &p.location ) == OBJECTSHROUD_FOGGED;
	if( fogged )
	{
		p.state = Piece::FOGGED; // what the player remembers stays as it is
		return;
	}
	if( p.state == Piece::FOGGED )
	{
		p.fallSpeed = 0.0f;
		p.fall.In_Place_Pre_Rotate_X( -(FLAT - p.fallen) * p.fallDirection.y );
		p.fall.In_Place_Pre_Rotate_Y( (FLAT - p.fallen) * p.fallDirection.x );
		p.fallen = FLAT;
		p.state = Piece::DOWN;
		p.sinkSteps = 0.0f;
		return;
	}

	const Real turn = std::min( p.fallSpeed * time, FLAT - p.fallen );
	p.fall.In_Place_Pre_Rotate_X( -turn * p.fallDirection.y );
	p.fall.In_Place_Pre_Rotate_Y( turn * p.fallDirection.x );
	p.fallen += turn;
	if( p.fallen < FLAT || p.fallSpeed <= 0.0f )
	{
		p.fallSpeed += p.fallGain * time;
		return;
	}

	p.fallSpeed *= -p.tree->m_bounceVelocityPercent;
	if( fabs( p.fallSpeed ) < 0.01f )
	{
		p.fallSpeed = 0.0f;
		p.state = Piece::DOWN;
		p.sinkSteps = p.tree->m_sinkFrames;
	}
	else if( fabs( p.fallSpeed ) >= 0.03f )
	{
		Vector3 top;
		Matrix3D::Transform_Vector( p.fall, Vector3( 0, 0, 3*TREE_RADIUS ), &top );
		Coord3D pos;
		pos.set( top.X, top.Y, top.Z );
		FXList::doFXPos( p.tree->m_bounceFX, &pos );
	}
}

void Scenery::stepSway( Real time )
{
	const BreezeInfo &breeze = TheScriptEngine->getBreezeInfo();
	if( breeze.m_breezeVersion != m_breeze )
	{
		m_breeze = breeze.m_breezeVersion;
		const Real spread = breeze.m_randomness * 0.5f;
		for( Int i = 0; i < SWAYS; i++ )
		{
			m_swayAt[ i ] = 0.0f;
			m_swayStep[ i ] = breeze.m_breezePeriod > 0 ? std::max( 0.0f, GameClientRandomValueReal( 1.0f - spread, 1.0f + spread ) / breeze.m_breezePeriod ) : 0.0f;
			m_swaySize[ i ] = GameClientRandomValueReal( 1.0f - spread, 1.0f + spread );
		}
	}

	for( Int i = 0; i < SWAYS; i++ )
	{
		m_swayAt[ i ] = fmodf( m_swayAt[ i ] + m_swayStep[ i ] * time, 1.0f );
		const Real angle = breeze.m_lean + breeze.m_intensity * cosf( m_swayAt[ i ] * 2.0f * PI );
		m_sway[ i ].Set( breeze.m_directionVec.x * sinf( angle ), breeze.m_directionVec.y * sinf( angle ), cosf( angle ) - 1.0f );
		m_sway[ i ] *= m_swaySize[ i ];
	}
}

void Scenery::step()
{
	if( m_pieces.empty() )
		return;

	const Real time = 1.0f / logicFramesFromBaseFrames( 1 ); // the speeds of falling and swaying are per 30th of a second
	stepSway( time );

	for( size_t i = 0; i < m_moving.size(); )
	{
		Piece &p = m_pieces[ m_moving[ i ] ];
		if( p.state == Piece::FALLING || p.state == Piece::FOGGED )
			fall( p, time );
		else if( p.state == Piece::DOWN && p.tree->m_killWhenToppled )
		{
			if( p.sinkSteps <= 0.0f )
				p.state = Piece::GONE;
			else
			{
				p.sinkSteps -= 1.0f;
				p.location.z -= p.tree->m_sinkDistance / p.tree->m_sinkFrames;
				p.fall.Set_Translation( Vector3( p.location.x, p.location.y, p.location.z ) );
			}
		}
		else if( p.state == Piece::UPRIGHT && p.pushStep != 0.0f )
		{
			p.push += p.pushStep;
			if( p.push >= 1.0f )
				p.pushStep = p.tree->m_framesToMoveInward > 0 ? -1.0f / (Real)p.tree->m_framesToMoveInward : 0.0f;
			else if( p.push <= 0.0f )
				p.push = p.pushStep = 0.0f;
		}

		const Bool still = p.state == Piece::GONE || (p.state == Piece::DOWN && !p.tree->m_killWhenToppled) || (p.state == Piece::UPRIGHT && p.pushStep == 0.0f);
		if( still )
		{
			m_moving[ i ] = m_moving.back();
			m_moving.pop_back();
		}
		else
			i++;
	}
}

Matrix3D Scenery::transform( size_t index ) const
{
	const Piece &p = m_pieces[ index ];
	Matrix3D m( true );
	if( p.state != Piece::UPRIGHT )
		m = p.fall;
	else
		m.Set_Translation( Vector3( p.location.x, p.location.y, p.location.z ) );
	m.Rotate_Z( p.angle );
	m.Scale( p.scale );

	if( p.tree && p.state == Piece::UPRIGHT )
	{
		// The higher a point of the tree, the further it goes aside.
		const Vector3 sway = m_sway[ index * 7 % SWAYS ] * p.scale;
		const Real push = p.push * p.tree->m_maxOutwardMovement;
		m[ 0 ][ 2 ] += sway.X + push * p.pushX;
		m[ 1 ][ 2 ] += sway.Y + push * p.pushY;
		m[ 2 ][ 2 ] += sway.Z;
	}
	return m;
}

// Version 1: the first
void Scenery::xfer( Xfer *xfer )
{
	XferVersion version = 1;
	xfer->xferVersion( &version, 1 );

	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	// The map was loaded before and made every kind of tree, so their data is found among them.
	std::vector<Piece> fromMap;
	if( loading )
	{
		fromMap = m_pieces;
		clear();
	}

	Int count = m_pieces.size();
	xfer->xferInt( &count );
	for( Int i = 0; i < count; i++ )
	{
		Piece p;
		AsciiString texture;
		if( !loading )
		{
			p = m_pieces[ i ];
			if( p.tree )
				texture = p.tree->m_textureName;
		}

		Bool isTree = p.tree != nullptr;
		UnsignedByte state = p.state;
		xfer->xferBool( &isTree );
		xfer->xferAsciiString( &p.model );
		xfer->xferAsciiString( &texture );
		xfer->xferCoord3D( &p.location );
		xfer->xferReal( &p.scale );
		xfer->xferReal( &p.angle );
		xfer->xferUnsignedByte( &state );
		if( state != Piece::UPRIGHT && state != Piece::GONE )
		{
			xfer->xferMatrix3D( &p.fall );
			xfer->xferCoord3D( &p.fallDirection );
			for( Real *r : { &p.fallen, &p.fallSpeed, &p.fallGain, &p.sinkSteps } )
				xfer->xferReal( r );
		}
		if( !loading )
			continue;

		if( state > Piece::GONE )
			throw SC_INVALID_DATA;
		p.state = (Piece::State)state;
		if( isTree )
		{
			for( const Piece &m : fromMap )
			{
				if( m.tree && m.model.compareNoCase( p.model ) == 0 && m.tree->m_textureName.compareNoCase( texture ) == 0 )
				{
					p.tree = m.tree;
					break;
				}
			}
			if( !p.tree )
				p.state = Piece::GONE; // this kind of tree is no longer in the game's data
		}
		m_pieces.push_back( p );
		enter( m_pieces.size() - 1 );
		if( p.state == Piece::FALLING || p.state == Piece::FOGGED || p.state == Piece::DOWN )
			m_moving.push_back( m_pieces.size() - 1 );
	}
}
