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

#pragma once

#include <limits>

#include "Common/MessageStream.h"

// GeneralsX @feature Captain97r 12/12/2026 Size the LAN checksums for the selected room rate.
Int networkCRCIntervalForRate(Int rate);

// This is the connection numbering: 1-8 are for players
enum ConnectionNumbers CPP_11(: Int)
{
	MAX_PLAYER = 7,			// The index of the highest possible player number.  This is 0 based, so the most players allowed in a game is MAX_PLAYER+1.
};

#pragma pack(push, 1)
struct TransportMessageHeader
{
	UnsignedInt crc;											///< packet-level CRC (must be first in packet)
	UnsignedShort magic;									///< Magic number identifying Generals packets
	//	Int id;
	//	NetMessageFlags flags;
};
#pragma pack(pop)

static constexpr const Int MAX_SLOTS = MAX_PLAYER+1;

static_assert(MAX_SLOTS <= std::numeric_limits<UnsignedByte>::digits, "ALL_SLOTS must fit in an UnsignedByte");
static constexpr const UnsignedByte ALL_SLOTS = (1 << MAX_SLOTS) - 1;

// TheSuperHackers @info As we are not detecting for network fragmentation and dynamically adjusting payload sizes, we set an 1100 bytes UDP payload as a safe upper limit for various networks
// We chose 1100 bytes as when taking mobile networks into account, maximum transmission unit sizes can vary from 1340 - 1500 bytes
// and when the packet headers for PPPOE, IPV6 and other virtual network encapsulation are considered, we need a lower safe UDP payload to prevent fragmentation.
static constexpr const Int MAX_UDP_PAYLOAD_SIZE = 1100;
// UDP (8 bytes) + IP header (28 bytes) = 36 bytes total.  We want a total packet size of 512, so 512 - 36 = 476
static constexpr const Int RETAIL_GAME_PACKET_SIZE = 476;

// TheSuperHackers @info The legacy lanapi cannot use a larger packet size without breaking the gameinfo command
static constexpr const Int MAX_LANAPI_PACKET_SIZE = RETAIL_GAME_PACKET_SIZE;

// TheSuperHackers @bugfix Mauller 08/02/2026 Allow larger ethernet UDP payload to be used for game messages, this fixes connection issues and eliminates disconnection bugs
#if RETAIL_COMPATIBLE_NETWORKING
static constexpr const Int MAX_PACKET_SIZE = RETAIL_GAME_PACKET_SIZE;
static constexpr const Int MAX_NETWORK_MESSAGE_LEN = 1024;
#else
static constexpr const Int MAX_PACKET_SIZE = MAX_UDP_PAYLOAD_SIZE - sizeof(TransportMessageHeader);
static constexpr const Int MAX_NETWORK_MESSAGE_LEN = MAX_UDP_PAYLOAD_SIZE;
#endif

// TheSuperHackers @bugfix Mauller 08/02/2026 Double send and receive buffer sizes to alleviate the occurance of disconnection issues in retail and non retail code.
static constexpr const Int MAX_MESSAGES = 256;

#define MAX_TRANSPORT_STATISTICS_SECONDS 30

/**
 * Transport message - encapsulating info kept by the transport layer about each
 * packet.  These structs make up the in/out buffers at the transport layer.
 */
#pragma pack(push, 1)
struct TransportMessage
{
	TransportMessageHeader header;
#if RETAIL_COMPATIBLE_NETWORKING
	// TheSuperHackers @info This value is not the correct one that should be used here, it should have been max packet size
	// The non retail max network message len takes the extra bytes of the network message header into account when handling UDP payload data
	// In retail this only works since no data larger than the retail game packet size is put into a network message
	UnsignedByte data[MAX_NETWORK_MESSAGE_LEN];
#else
	UnsignedByte data[MAX_PACKET_SIZE];
#endif
	Int length;
	UnsignedInt addr;
	UnsignedShort port;
};
#pragma pack(pop)

#if defined(RTS_DEBUG)
#pragma pack(push, 1)
struct DelayedTransportMessage
{
	UnsignedInt deliveryTime;
	TransportMessage message;
};
#pragma pack(pop)
#endif

// Magic number for identifying a Generals packet.
static const UnsignedShort GENERALS_MAGIC_NUMBER = 0xF00D;

// The base port number used for the transport socket.  A players slot number is added to this
// value to get their actual port number.
static const Int NETWORK_BASE_PORT_NUMBER = 8088;

// the singleton
class NetworkInterface;
extern NetworkInterface *TheNetwork;

#define PRINTF_IP_AS_4_INTS(ip) ((ip) >> 24) & 0xff, ((ip) >> 16) & 0xff, ((ip) >> 8 ) & 0xff, (ip) & 0xff
