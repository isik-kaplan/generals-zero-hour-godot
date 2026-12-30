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

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/WaterSurface.h"

#include <algorithm>
#include <math.h>

#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/Xfer.h"

void WaterSurface::enable( Bool on )
{
	m_enabled = on;
	if( on && m_points.empty() )
	{
		m_points.assign( (m_cellsX + 3) * (m_cellsY + 3), Point() );
		m_inMotion = FALSE;
	}
}

void WaterSurface::reset()
{
	if( m_points.empty() )
		return;
	std::fill( m_points.begin(), m_points.end(), Point() );
	m_inMotion = FALSE;
}

void WaterSurface::settle()
{
	if( !m_enabled || !m_inMotion )
		return;

	const Real AT_REST = 1.0f;		// so close to the wanted height, and so slow, a point stops
	const Real DAMPENING = 0.93f;

	m_inMotion = FALSE;
	for( Point &p : m_points )
	{
		if( !p.moving )
			continue;

		p.velocity *= DAMPENING;
		if( p.height < p.preferredHeight )
			p.velocity -= TheGlobalData->m_gravity * 3.0f;
		else
			p.velocity += TheGlobalData->m_gravity * 3.0f;
		p.height = p.height + p.velocity;

		if( fabs( p.height - p.preferredHeight ) < AT_REST && fabs( p.velocity ) < AT_REST )
		{
			p.moving = 0;
			p.height = p.preferredHeight;
			p.velocity = 0.0f;
		}
		else
			m_inMotion = TRUE;
	}
}

void WaterSurface::setAttenuation( Real a, Real b, Real c, Real range )
{
	m_attenuation[ 0 ] = a;
	m_attenuation[ 1 ] = b;
	m_attenuation[ 2 ] = c;
	m_range = range / m_cellSize;
}

void WaterSurface::setTransform( Real angle, Real x, Real y, Real z )
{
	m_origin.Set( x, y );

	Matrix3D transform( 1 );
	transform.Rotate_Z( angle );
	m_directionX.Set( transform.Get_X_Vector().X, transform.Get_X_Vector().Y );
	m_directionY.Set( transform.Get_Y_Vector().X, transform.Get_Y_Vector().Y );

	transform.Set_Translation( Vector3( x, y, z ) );
	m_transform = transform;
}

void WaterSurface::setResolution( Real cellsX, Real cellsY, Real cellSize )
{
	m_cellSize = cellSize;
	if( m_cellsX == cellsX && m_cellsY == cellsY )
		return;

	m_cellsX = std::clamp( cellsX, 1.0f, 4096.0f ); // their product is the size of the array
	m_cellsY = std::clamp( cellsY, 1.0f, 4096.0f );
	if( !m_points.empty() )
	{
		m_points.assign( (m_cellsX + 3) * (m_cellsY + 3), Point() );
		m_inMotion = FALSE;
	}
}

void WaterSurface::getResolution( Real *cellsX, Real *cellsY, Real *cellSize ) const
{
	if( cellsX )
		*cellsX = m_cellsX;
	if( cellsY )
		*cellsY = m_cellsY;
	if( cellSize )
		*cellSize = m_cellSize;
}

Bool WaterSurface::toGrid( Real worldX, Real worldY, Real &gridX, Real &gridY ) const
{
	const Real perCell = 1.0f / m_cellSize;
	const Real dx = worldX - m_origin.X;
	const Real dy = worldY - m_origin.Y;
	gridX = perCell * (dx * m_directionX.X + dy * m_directionX.Y);
	gridY = perCell * (dx * m_directionY.X + dy * m_directionY.Y);
	return !(gridX < 0 || gridX > m_cellsX - 1 || gridY < 0 || gridY > m_cellsY - 1);
}

WaterSurface::Area WaterSurface::around( Real gridX, Real gridY ) const
{
	return {
		(Int)std::max( 0.0f, floorf( gridX - m_range ) ), (Int)std::min( (Real)m_cellsX, ceilf( gridX + m_range ) ),
		(Int)std::max( 0.0f, floorf( gridY - m_range ) ), (Int)std::min( (Real)m_cellsY, ceilf( gridY + m_range ) ) };
}

void WaterSurface::changeHeight( Real worldX, Real worldY, Real delta )
{
	Real gridX, gridY;
	if( m_points.empty() || !toGrid( worldX, worldY, gridX, gridY ) )
		return;

	const Area a = around( gridX, gridY );
	for( Int y = a.y0; y <= a.y1; y++ )
	{
		for( Int x = a.x0; x <= a.x1; x++ )
		{
			Real distance = (gridX - (Real)x) * (gridX - (Real)x) + (gridY - (Real)y) * (gridY - (Real)y);
			distance = sqrt( distance );
			const Real height = at( x, y ).height + 1.0f / (m_attenuation[ 0 ] + m_attenuation[ 1 ] * distance + distance * distance * m_attenuation[ 2 ]) * delta;
			at( x, y ).height = height < m_low ? m_low : height > m_high ? m_high : height;
		}
	}
}

void WaterSurface::addVelocity( Real worldX, Real worldY, Real velocity, Real preferredHeight )
{
	Real gridX, gridY;
	if( !m_enabled || !toGrid( worldX, worldY, gridX, gridY ) )
		return;

	const Area a = around( gridX, gridY );
	for( Int y = a.y0; y <= a.y1; y++ )
	{
		for( Int x = a.x0; x <= a.x1; x++ )
		{
			Point &p = at( x, y );
			p.preferredHeight = preferredHeight;
			p.velocity = p.velocity + velocity;
			p.moving = 1;
		}
	}
	m_inMotion = TRUE;
}

Bool WaterSurface::getHeight( Real worldX, Real worldY, Real *height ) const
{
	Real gridX, gridY;
	if( !m_enabled || !toGrid( worldX, worldY, gridX, gridY ) )
		return FALSE;
	*height = at( REAL_TO_INT( gridX ), REAL_TO_INT( gridY ) ).height + m_transform.Get_Translation().Z;
	return TRUE;
}

void WaterSurface::getPoints( Vector3 &first, Vector2 &along, Vector2 &across, Int &perRow, std::vector<float> &heights ) const
{
	first.Set( m_origin.X, m_origin.Y, m_transform.Get_Translation().Z );
	along = m_directionX * m_cellSize;
	across = m_directionY * m_cellSize;
	perRow = m_cellsX + 1;
	heights.clear();
	for( Int y = 0; m_enabled && y <= m_cellsY; ++y )
	{
		for( Int x = 0; x <= m_cellsX; ++x )
			heights.push_back( at( x, y ).height + first.Z );
	}
}

// Version 1: the first
void WaterSurface::xfer( Xfer *xfer )
{
	XferVersion version = 1;
	xfer->xferVersion( &version, 1 );

	xfer->xferBool( &m_enabled );
	if( !m_enabled )
		return;

	xfer->xferBool( &m_inMotion );
	xfer->xferMatrix3D( &m_transform );
	for( Vector2 *v : { &m_origin, &m_directionX, &m_directionY } )
	{
		xfer->xferReal( &v->X );
		xfer->xferReal( &v->Y );
	}
	for( Real *r : { &m_low, &m_high, &m_attenuation[ 0 ], &m_attenuation[ 1 ], &m_attenuation[ 2 ], &m_range, &m_cellSize } )
		xfer->xferReal( r );

	xfer->xferInt( &m_cellsX );
	xfer->xferInt( &m_cellsY );
	if( m_cellsX < 1 || m_cellsX > 1024 || m_cellsY < 1 || m_cellsY > 1024 || !(m_cellSize > 0.0f) )
	{
		DEBUG_CRASH(( "WaterSurface::xfer - impossible size %d x %d", m_cellsX, m_cellsY ));
		throw SC_INVALID_DATA;
	}
	if( xfer->getXferMode() == XFER_LOAD )
		m_points.assign( (m_cellsX + 3) * (m_cellsY + 3), Point() );

	for( Point &p : m_points )
	{
		xfer->xferReal( &p.height );
		xfer->xferReal( &p.velocity );
		xfer->xferUnsignedByte( &p.moving );
		xfer->xferUnsignedByte( &p.preferredHeight );
	}
}
