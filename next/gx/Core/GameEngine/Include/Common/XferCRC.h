// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Common/Xfer.h"

class XferCRC : public Xfer ///< adds up the checksum that players compare
{
public:
	XferCRC() { m_xferMode = XFER_CRC; }
	void open(AsciiString identifier) override { Xfer::open(identifier); m_crc = 0; }
	void close() override {}
	void xferSnapshot(Snapshot *snapshot) override;
	void xferReal(Real *v) override; ///< all kinds of NaN count as one, so different computers agree
	UnsignedInt getCRC() const { return m_crc; }

protected:
	void xferImplementation(void *data, Int dataSize) override;

	UnsignedInt m_crc = 0;
};
