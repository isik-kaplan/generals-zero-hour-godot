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

/* $Header: /Commando/Code/ww3d2/hanim.cpp 3     12/13/01 7:01p Patrick $ */
/***********************************************************************************************
 ***                            Confidential - Westwood Studios                              ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Commando / G 3D Library                                      *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/hanim.cpp                              $*
 *                                                                                             *
 *                       Author:: Greg_h                                                       *
 *                                                                                             *
 *                     $Modtime:: 12/13/01 6:54p                                              $*
 *                                                                                             *
 *                    $Revision:: 3                                                           $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */


#include "hanim.h"
#include "assetmgr.h"
#include "htree.h"
#include "motchan.h"
#include "WWLib/chunkio.h"
#include "w3d_file.h"
#include "WWDebug/wwdebug.h"
#include <WWLib/nstrdup.h>

#include <Utility/algorithm_adapter.h>



/*
**
**	HAnimComboClass
**
**
*/


NamedPivotMapClass::WeightInfoStruct & NamedPivotMapClass::WeightInfoStruct::operator = (WeightInfoStruct const &that)
{
	delete [] Name;
	assert(that.Name != nullptr);
	Name = nstrdup(that.Name);
	Weight = that.Weight;
	return *this;
}

// add a name & weight to the arrays
void NamedPivotMapClass::Add(const char *Name, float Weight)
{
	WeightInfoStruct info;
	info.Name = (char *) Name;
	info.Weight = Weight;
	WeightInfo.Add(info);
	info.Name = nullptr;
}

/*
**
*/
DEFINE_AUTO_POOL(HAnimComboDataClass,256);

HAnimComboDataClass::HAnimComboDataClass(bool shared)
: Shared(shared), HAnim(nullptr), PivotMap(nullptr), Frame(0), PrevFrame(0), Weight(1)
{}


HAnimComboDataClass::HAnimComboDataClass(const HAnimComboDataClass &src)
:	PivotMap(src.Get_Pivot_Map()),
	HAnim(src.Get_HAnim())
{
	Shared = src.Is_Shared();
	Frame = src.Get_Frame();
	PrevFrame = src.Get_Prev_Frame();
	Weight = src.Get_Weight();
}

HAnimComboDataClass::~HAnimComboDataClass()
{
	if(HAnim)
		HAnim->Release_Ref();
	if(PivotMap)
		PivotMap->Release_Ref();
}

void HAnimComboDataClass::Clear()
{
	if ( HAnim != nullptr ) {
		HAnim->Release_Ref();
		HAnim = nullptr;
	}

	// not sure if the pivot map should be deleted or just have everything set to one.
	// removing it effectively sets it to one, so that's what I'm doing for now.
	if(PivotMap) {
		PivotMap->Release_Ref();
		PivotMap = nullptr;
	}

	Frame = 0.0f;
	PrevFrame = 0.0f;
	Weight = 1.0;
	PivotMap = nullptr;
}


/*
**	HAnimComboClass
**
**
*/



void	HAnimComboClass::Clear()
{
	int numAnimations = HAnimComboData.Count();
	while ( numAnimations-- ) {
		HAnimComboDataClass *data = HAnimComboData[numAnimations];
		if(data && (! data->Is_Shared()))
			data->Clear();
	}
}

HAnimClass *HAnimComboClass::Get_Motion( int index )
{
	HAnimComboDataClass *data = HAnimComboData[index];
	WWASSERT(data);

	HAnimClass *anim = data->Peek_HAnim();

	if ( anim != nullptr ) {
		anim->Add_Ref();
	}
	return anim;
}

HAnimClass *HAnimComboClass::Peek_Motion( int index )
{
	HAnimComboDataClass *data = HAnimComboData[index];
	WWASSERT(data);

	HAnimClass *anim = data->Peek_HAnim();
	return anim;
}

float	HAnimComboClass::Get_Frame( int index )
{
	HAnimComboDataClass *data = HAnimComboData[index];
	WWASSERT(data);

	return data->Get_Frame();
}

void	HAnimComboClass::Set_Prev_Frame( int index, float frame )
{
	HAnimComboDataClass *data = HAnimComboData[index];
	WWASSERT(data);

	data->Set_Prev_Frame(frame);
}

float	HAnimComboClass::Get_Prev_Frame( int index )
{
	HAnimComboDataClass *data = HAnimComboData[index];
	WWASSERT(data);

	return data->Get_Prev_Frame();
}

float	HAnimComboClass::Get_Weight( int index )
{
	HAnimComboDataClass *data = HAnimComboData[index];
	WWASSERT(data);

	return data->Get_Weight();
}

PivotMapClass	*HAnimComboClass::Get_Pivot_Weight_Map( int index )
{
	HAnimComboDataClass *data = HAnimComboData[index];
	WWASSERT(data);

	return data->Get_Pivot_Map();
}


