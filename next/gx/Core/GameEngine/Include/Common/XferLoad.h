// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdio>
#include "Common/Xfer.h"

class XferLoad : public Xfer ///< loads a saved game
{
public:
	XferLoad() { m_xferMode = XFER_LOAD; }
	~XferLoad() override { if (m_file) close(); }
	void open(AsciiString path) override;
	void close() override;
	Int beginBlock() override;
	void skip(Int dataSize) override;
	void xferSnapshot(Snapshot *snapshot) override;
	void xferAsciiString(AsciiString *s) override;
	void xferUnicodeString(UnicodeString *s) override;

protected:
	void xferImplementation(void *data, Int dataSize) override;

	FILE *m_file = nullptr;
	Int m_unitsPerCharacter = 0; ///< 2: from GeneralsX before 1.0.9 on Linux or Mac, which wrote 32 bits for each character. 0: not known yet
};
