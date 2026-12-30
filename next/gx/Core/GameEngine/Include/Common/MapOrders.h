// SPDX-License-Identifier: GPL-3.0-or-later
// Orders and replays name an upgrade or a science by the number that this program gave its name when it first met it. The game's own
// come with the program and are the same everywhere. For one that a map brings, the number depends on what the player has done before,
// so it travels as its place in the list instead, which is the same for everybody who has this map.
#pragma once

#include "Common/MapUndo.h"
#include "Common/MessageStream.h"
#include "Common/Science.h"
#include "Common/Upgrade.h"

class MapOrders
{
public:
	/// argument number "index" of an order, as it goes out to the others or into a replay
	static Int toOrder( GameMessage::Type type, size_t index, Int value )
	{
		if( !isName( type, index ) || !MapUndo::isMade( value ) )
			return value;
		const Int place = type == GameMessage::MSG_PURCHASE_SCIENCE ? TheScienceStore->getPlace( (ScienceType)value ) : TheUpgradeCenter->getPlace( (NameKeyType)value );
		return place < 0 ? value : FROM_MAP | place;
	}

	/// the way back; a place that does not exist gives an invalid name, which the game refuses like any other unknown one
	static Int fromOrder( GameMessage::Type type, size_t index, Int value )
	{
		if( !isName( type, index ) || value < FROM_MAP )
			return value;
		const Int place = value & ~FROM_MAP;
		return type == GameMessage::MSG_PURCHASE_SCIENCE ? (Int)TheScienceStore->getAtPlace( place ) : (Int)TheUpgradeCenter->getAtPlace( place );
	}

private:
	enum { FROM_MAP = 0x40000000 };

	static Bool isName( GameMessage::Type type, size_t index )
	{
		return type == GameMessage::MSG_QUEUE_UPGRADE ? index == 1 : index == 0 && ( type == GameMessage::MSG_CANCEL_UPGRADE || type == GameMessage::MSG_PURCHASE_SCIENCE );
	}
};
