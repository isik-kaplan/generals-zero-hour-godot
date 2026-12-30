// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdio>
#include "Common/Xfer.h"

class XferSave : public Xfer ///< writes a saved game
{
public:
	XferSave() { m_xferMode = XFER_SAVE; }
	~XferSave() override;
	void open(AsciiString path) override;
	void close() override;
	Int beginBlock() override; ///< leaves room for the size, which endBlock() fills in
	void endBlock() override;
	void skip(Int dataSize) override;
	void xferSnapshot(Snapshot *snapshot) override;
	void xferAsciiString(AsciiString *s) override;
	void xferUnicodeString(UnicodeString *s) override;

protected:
	void xferImplementation(void *data, Int dataSize) override;

	FILE *m_file = nullptr;
	std::vector<long> m_blocks; ///< where the open blocks begin
};
