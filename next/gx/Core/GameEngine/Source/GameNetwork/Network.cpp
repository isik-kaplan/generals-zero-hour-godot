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

// FILE: Network.cpp ////////////////////////////////////////////////////
// Implementation of Network singleton
// Author: Matthew D. Campbell, July 2001
///////////////////////////////////////////////////////////////////////////////

// SYSTEM INCLUDES ////////////////////////////////////////////////////////////

// USER INCLUDES //////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/CRCDebug.h"
#include "Common/HostApp.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/NetworkInterface.h"

#if defined(DEBUG_CRC) && !RETAIL_COMPATIBLE_NETWORKING
Int NET_CRC_INTERVAL = 1;
#else
// GeneralsX @bugfix Captain97r 26/11/2026 Preserve the LAN checksum cadence in seconds at both simulation rates.
Int NET_CRC_INTERVAL = GameInfo::defaultCRCInterval;
#endif

// GeneralsX @feature Captain97r 12/12/2026 Debug CRC intervals are specified in ticks, normal LAN intervals in game time.
Int networkCRCIntervalForRate(Int rate)
{
#if defined(DEBUG_CRC) && !RETAIL_COMPATIBLE_NETWORKING
	return GameInfo::clampCRCInterval(NET_CRC_INTERVAL, GameInfo::crcIntervalForRate(rate));
#else
	return GameInfo::crcIntervalForRate(rate);
#endif
}

/// The Network singleton instance
NetworkInterface *TheNetwork = nullptr;

/**
 * This creates a network object and returns it. The original transport is gone: the program that runs the engine brings
 * the network (Godot/zhe_network.cpp). Without one there is no match over the network, and the answer is nullptr.
 */
// GeneralsX @feature Captain97r 12/12/2026 Capture the native rate before initializing the transport and map transfer.
NetworkInterface *NetworkInterface::createNetwork(Int nativeSimulationRate)
{
	DEBUG_ASSERTCRASH(TheNetwork == nullptr, ("Release the current network before creating another one."));
	if (nativeSimulationRate != BaseFps && nativeSimulationRate != 60)
		nativeSimulationRate = DefaultSimulationRate;
	return TheHostApp.createNetwork ? TheHostApp.createNetwork(nativeSimulationRate) : nullptr;
}
