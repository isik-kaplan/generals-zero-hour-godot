// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Common/XferCRC.h"

class XferDeepCRC : public XferCRC ///< the checksum of a match. Can also record what went into it, to find out later why two players differ
{
public:
	explicit XferDeepCRC(Bool recordToMemory = TRUE) : m_wanted(recordToMemory) {}
	void open(AsciiString identifier) override;
	void close() override;
	void xferAsciiString(AsciiString *s) override;
	void xferUnicodeString(UnicodeString *s) override;
	void xferLogString(const AsciiString &s) override { record(s.str(), s.getLength()); } ///< not a part of the checksum

protected:
	void xferImplementation(void *data, Int dataSize) override;
	void record(const void *data, size_t size);

	Bool m_wanted;
	std::vector<UnsignedByte> *m_record = nullptr;
	size_t m_recorded = 0;
};
