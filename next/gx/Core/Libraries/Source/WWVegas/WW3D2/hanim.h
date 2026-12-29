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

/* $Header: /Commando/Code/ww3d2/hanim.h 3     12/13/01 7:01p Patrick $ */
/***********************************************************************************************
 ***                            Confidential - Westwood Studios                              ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Commando / G 3D Library                                      *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/hanim.h                                $*
 *                                                                                             *
 *                       Author:: Greg_h                                                       *
 *                                                                                             *
 *                     $Modtime:: 12/13/01 6:54p                                              $*
 *                                                                                             *
 *                    $Revision:: 3                                                           $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "WWMath/quat.h"
#include "WW3D2/w3d_file.h"
#include "WWLib/hash.h"
#include "WWLib/mempool.h"
#include <WWLib/SLIST.h>
#include <WWLib/Vector.h>

struct NodeMotionStruct;
class MotionChannelClass;
class BitChannelClass;
class HTreeClass;
class ChunkLoadClass;
class ChunkSaveClass;
class HTreeClass;



#define EMBEDDED_SOUND_BONE_INDEX_NOT_SET -1
/**********************************************************************************

	HAnimClass

	This is the base class for all animation formats used in W3D.  It
	contains the virtual interface that all animations must support.

**********************************************************************************/
class HAnimClass : public RefCountClass, public	HashableClass
{
public:
	enum
	{
		CLASSID_UNKNOWNANIM	= 0xFFFFFFFF,
		CLASSID_HRAWANIM		= 0,
		CLASSID_LASTANIM		= 0x0000FFFF
	};

	HAnimClass()	:
		EmbeddedSoundBoneIndex (EMBEDDED_SOUND_BONE_INDEX_NOT_SET)	{ }
	virtual ~HAnimClass() override { }

	virtual const char *		Get_Name() const = 0;

	virtual const char *		Get_Key() override						{ return Get_Name(); }

	virtual int					Get_Num_Frames() = 0;
	virtual float				Get_Frame_Rate() = 0;

	// Jani: Changed to pass in reference of destination to avoid copying
	virtual void				Get_Translation(Vector3& translation, int pividx,float frame) const = 0;
	virtual void				Get_Orientation(Quaternion& orientation, int pividx,float frame) const = 0;
	virtual void				Get_Transform(Matrix3D&, int pividx, float frame) const = 0;
	virtual bool				Get_Visibility(int pividx,float frame) = 0;

	virtual int					Get_Num_Pivots() const = 0;

	virtual int					Class_ID()	const															{ return CLASSID_UNKNOWNANIM; }

	// Animated sound-triggering support
	virtual bool				Has_Embedded_Sounds () const			{ if (EmbeddedSoundBoneIndex < 0) return false; return true;}
	virtual void				Set_Embedded_Sound_Bone_Index (int bone)	{ EmbeddedSoundBoneIndex = bone; }
	virtual int					Get_Embedded_Sound_Bone_Index() {return EmbeddedSoundBoneIndex;}

protected:
	int EmbeddedSoundBoneIndex;
};


/*
** The PivotMapClass is used by the HAnimComboDataClass (sometimes) to keep track of animation
** weights per-pivot point.
*/
class NamedPivotMapClass;

class PivotMapClass : public DynamicVectorClass<float>, public RefCountClass
{
public:
};


/*
**	The NamedPivotMapClass allows us to create HAnimComboDataClass objects with pivot maps without
**	having to have the HAnim available. Later, when an HAnim is retrieved from the asset manager,
** the pivot map can be updated to produce the correct map.
*/
class NamedPivotMapClass : public PivotMapClass
{
public:

	// add a name & weight to the arrays
	void Add(const char *Name, float Weight);

private:

	// This info is packaged into a struct to minimize DynamicVectorClass overhead
	struct WeightInfoStruct {
		WeightInfoStruct() : Name(nullptr) {}
		~WeightInfoStruct() { delete [] Name; }

		char *Name;
		float Weight;

		// operators required for the DynamicVectorClass
		WeightInfoStruct & operator = (WeightInfoStruct const &that);
		bool operator == (WeightInfoStruct const &that) const { return &that == this; }
		bool operator != (WeightInfoStruct const &that) const { return &that != this; }
	};

	DynamicVectorClass<WeightInfoStruct>	WeightInfo;
};


/*
**	The HAnimComboDataClass is used by the new HAnimComboClass to allow for a mix of shared/unshared data
**	which will allow us to have the anim combo refer to data whereever we wish to put it.
*/
class HAnimComboDataClass : public AutoPoolClass<HAnimComboDataClass,256> {
	public:
		HAnimComboDataClass(bool shared = false);
		HAnimComboDataClass(const HAnimComboDataClass &);
		~HAnimComboDataClass();

		void Clear();

		void Set_Prev_Frame(float frame)	{ PrevFrame = frame; }


		HAnimClass * Peek_HAnim()				const { return HAnim; }	// note: does not add reference
		HAnimClass * Get_HAnim()				const { if(HAnim) HAnim->Add_Ref(); return HAnim; }	// note: does not add reference
		float Get_Frame()						const { return Frame; }
		float Get_Prev_Frame()					const { return PrevFrame; }
		float Get_Weight()						const { return Weight; }
		PivotMapClass * Get_Pivot_Map()		const { if(PivotMap) PivotMap->Add_Ref(); return PivotMap; }
		bool Is_Shared()							const { return Shared; }

	private:

		HAnimClass *HAnim;
		float Frame;
		float PrevFrame;
		float Weight;
		PivotMapClass * PivotMap;
		bool Shared;			// this is set to false when the HAnimCombo allocates it
};

/*
** defines a combination of animations for blending/mixing
*/
class HAnimComboClass {

public:


	void	Clear();		// zeros all data

	int	Get_Num_Anims() { return HAnimComboData.Count(); }

	HAnimClass *Get_Motion( int indx );
	HAnimClass *Peek_Motion( int indx );

	void	Set_Prev_Frame( int indx, float frame );
	float	Get_Frame( int indx );
	float	Get_Prev_Frame( int indx );

	float	Get_Weight( int indx );

	PivotMapClass	* Get_Pivot_Weight_Map( int indx );


protected:

	DynamicVectorClass<HAnimComboDataClass *> HAnimComboData;

};
