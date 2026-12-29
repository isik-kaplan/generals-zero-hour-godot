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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// TileData.cpp
// Class to handle tile data.
// Author: John Ahlquist, April 2001

#include "W3DDevice/GameClient/TileData.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"



//
// TileData - no destructor.
//

//
// TileData - create a new texture tile .
//
TileData::TileData() : m_kept{}
{

}

UnsignedByte *TileData::getDataPtr()
{
	if (!m_largest) m_largest = std::make_unique<UnsignedByte[]>(DATA_LEN_BYTES);
	return m_largest.get();
}

Bool TileData::hasRGBDataForWidth(Int width)
{
	return width >= 1 && width <= KEPT_EXTENT && (width & (width - 1)) == 0;
}

// Another width gives the largest size that is kept.
UnsignedByte * TileData::getRGBDataForWidth(Int width)
{
	UnsignedByte *at = m_kept;
	if (hasRGBDataForWidth(width))
		for (Int w = KEPT_EXTENT; w > width; w /= 2) at += w*w*TILE_BYTES_PER_PIXEL;
	return at;
}

void TileData::updateMips()
{
	if (m_largest)
	{
		const auto half = std::make_unique<UnsignedByte[]>(TILE_PIXEL_EXTENT_MIP1*TILE_PIXEL_EXTENT_MIP1*TILE_BYTES_PER_PIXEL);
		doMip(m_largest.get(), TILE_PIXEL_EXTENT, half.get());
		doMip(half.get(), TILE_PIXEL_EXTENT_MIP1, m_kept);
		m_largest.reset();
	}
	for (Int w = KEPT_EXTENT; w > 1; w /= 2) doMip(getRGBDataForWidth(w), w, getRGBDataForWidth(w/2));
}


void TileData::doMip(UnsignedByte *pHiRes, Int hiRow, UnsignedByte *pLoRes)
{
	Int i, j;
	for (i=0; i<hiRow; i+=2) {
		for (j=0; j<hiRow; j+=2) {
			Int pxl;
			Int ndx = (j*hiRow+i)*TILE_BYTES_PER_PIXEL;
			Int loNdx = (j/2)*(hiRow/2) + (i/2);
			loNdx *= TILE_BYTES_PER_PIXEL;
			Int p;
			for (p=0; p<TILE_BYTES_PER_PIXEL; p++,ndx++,loNdx++) {
				pxl = pHiRes[ndx] + pHiRes[ndx+TILE_BYTES_PER_PIXEL] + pHiRes[ndx+TILE_BYTES_PER_PIXEL*hiRow] + pHiRes[ndx+TILE_BYTES_PER_PIXEL*hiRow+TILE_BYTES_PER_PIXEL] +2;
				pxl /= 4;
				pLoRes[loNdx] = pxl;
			}
		}
	}

}

