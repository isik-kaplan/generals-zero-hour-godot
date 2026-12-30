// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: saving, loading and checksums. See Xfer.h.
#include "PreRTS.h"
#include <cstdio>
#include <cstring>
#include "Common/BitFlagsIO.h"
#include "Common/GameState.h"
#include "Common/Snapshot.h"
#include "Common/Upgrade.h"
#include "Common/XferDeepCRC.h"
#include "Common/XferLoad.h"
#include "Common/XferSave.h"
#include "GameLogic/GameLogic.h"

void Xfer::xferMatrix3D(Matrix3D *matrix)
{
	versionOne();
	for (int row = 0; row < 3; ++row)
	{
		Vector4 &v = (*matrix)[row];
		xferReal(&v.X); xferReal(&v.Y); xferReal(&v.Z); xferReal(&v.W);
	}
}

void Xfer::xferMapName(AsciiString *path)
{
	if (m_xferMode == XFER_SAVE)
	{
		AsciiString portable = TheGameState->realMapPathToPortableMapPath(*path);
		xferAsciiString(&portable);
	}
	else if (m_xferMode == XFER_LOAD)
	{
		xferAsciiString(path);
		*path = TheGameState->portableMapPathToRealMapPath(*path);
	}
}

void Xfer::xferScienceType(ScienceType *science)
{
	if (m_xferMode == XFER_CRC) { plain(science); return; }
	AsciiString name;
	if (m_xferMode == XFER_SAVE) name = TheScienceStore->getInternalNameForScience(*science);
	xferAsciiString(&name);
	if (m_xferMode == XFER_LOAD && (*science = TheScienceStore->getScienceFromInternalName(name)) == SCIENCE_INVALID) throw XFER_UNKNOWN_STRING;
}

void Xfer::xferScienceVec(ScienceVec *sciences)
{
	versionOne();
	UnsignedShort count = (UnsignedShort)sciences->size();
	plain(&count);
	if (m_xferMode != XFER_LOAD) { for (ScienceType science : *sciences) xferScienceType(&science); return; }
	sciences->clear(); // new things may already have some
	for (; count; --count) { ScienceType science; xferScienceType(&science); sciences->push_back(science); }
}

void Xfer::xferUpgradeMask(UpgradeMaskType *upgrades)
{
	versionOne();
	if (m_xferMode == XFER_CRC) { plain(upgrades); return; }
	std::vector<AsciiString> names;
	if (m_xferMode == XFER_SAVE)
		for (UpgradeTemplate *u = TheUpgradeCenter->firstUpgradeTemplate(); u; u = u->friend_getNext())
			if (upgrades->testForAll(u->getUpgradeMask())) names.push_back(u->getUpgradeName());
	UnsignedShort count = (UnsignedShort)names.size();
	plain(&count);
	if (m_xferMode == XFER_SAVE) { for (AsciiString &name : names) xferAsciiString(&name); return; }
	upgrades->clear();
	for (; count; --count)
	{
		AsciiString name;
		xferAsciiString(&name);
		const UpgradeTemplate *upgrade = TheUpgradeCenter->findUpgrade(name);
		if (!upgrade) throw XFER_UNKNOWN_STRING;
		upgrades->set(upgrade->getUpgradeMask());
	}
}

// ---- checksum

void XferCRC::xferSnapshot(Snapshot *snapshot) { if (snapshot) snapshot->crc(this); }

void XferCRC::xferReal(Real *v)
{
	UnsignedInt oneNaN = 0xFFC00000u;
	if (*v != *v) xferImplementation(&oneNaN, sizeof(Real));
	else xferImplementation(v, sizeof(Real));
}

void XferCRC::xferImplementation(void *data, Int dataSize)
{
	if (!data) return;
	const auto add = [this](UnsignedInt value) { m_crc = (m_crc << 1) + value + (m_crc >> 31); };
	const UnsignedByte *p = (const UnsignedByte *)data;
	UnsignedInt value;
	for (; dataSize >= 4; dataSize -= 4, p += 4) { memcpy(&value, p, 4); add(value); }
	if (dataSize <= 0) return;
	value = 0;
	memcpy(&value, p, dataSize);
	add(value);
}

void XferDeepCRC::open(AsciiString identifier)
{
	XferCRC::open(identifier);
	m_record = m_wanted ? &TheGameLogic->getCRCBuffer() : nullptr;
	m_recorded = 0;
	AsciiString start;
	start.format("[ START OF DEEP CRC FRAME %d ]", TheGameLogic->getFrame());
	xferLogString(start);
}

void XferDeepCRC::close()
{
	if (m_record)
	{
		AsciiString end;
		end.format("[ END OF DEEP CRC FRAME %d ]", TheGameLogic->getFrame());
		xferLogString(end);
		TheGameLogic->storeCRCBuffer(m_recorded);
		m_record = nullptr;
	}
	m_identifier.clear();
}

void XferDeepCRC::record(const void *data, size_t size)
{
	if (!m_record || !size) return;
	if (m_record->empty()) m_record->resize(1024 * 1024);
	while (m_recorded + size >= m_record->size()) m_record->resize(m_record->size() * 2);
	memcpy(m_record->data() + m_recorded, data, size);
	m_recorded += size;
}

void XferDeepCRC::xferImplementation(void *data, Int dataSize)
{
	if (!data || dataSize < 1) return;
	record(data, dataSize);
	XferCRC::xferImplementation(data, dataSize);
}

void XferDeepCRC::xferAsciiString(AsciiString *s)
{
	if (s->getLength() > 16385) throw XFER_STRING_ERROR;
	UnsignedShort len = (UnsignedShort)s->getLength();
	xferUnsignedShort(&len);
	xferUser((void *)s->str(), len);
}

void XferDeepCRC::xferUnicodeString(UnicodeString *s)
{
	if (s->getLength() > 255) throw XFER_STRING_ERROR;
	Byte len = (Byte)s->getLength();
	xferByte(&len);
	if (len > 0) xferUser((void *)s->str(), sizeof(WideChar) * len); // more than 127 is below zero: it always was like this, and the checksum may not change
}

// ---- file

void XferLoad::open(AsciiString path)
{
	if (m_file) throw XFER_FILE_ALREADY_OPEN;
	Xfer::open(path);
	m_unitsPerCharacter = 0;
	m_file = fopen(path.str(), "rb");
	if (!m_file) throw XFER_FILE_NOT_FOUND;
}

void XferLoad::close()
{
	if (!m_file) throw XFER_FILE_NOT_OPEN;
	fclose(m_file);
	m_file = nullptr;
	m_identifier.clear();
}

Int XferLoad::beginBlock()
{
	XferBlockSize size;
	return fread(&size, sizeof size, 1, m_file) == 1 ? size : 0;
}

void XferLoad::skip(Int dataSize) { if (fseek(m_file, dataSize, SEEK_CUR) != 0) throw XFER_SKIP_ERROR; }

void XferLoad::xferSnapshot(Snapshot *snapshot)
{
	if (!snapshot) throw XFER_INVALID_PARAMETERS;
	snapshot->xfer(this);
	if (!(m_options & XO_NO_POST_PROCESSING)) TheGameState->addPostProcessSnapshot(snapshot);
}

void XferLoad::xferImplementation(void *data, Int dataSize) { if (fread(data, dataSize, 1, m_file) != 1) throw XFER_READ_ERROR; }

void XferLoad::xferAsciiString(AsciiString *s)
{
	char text[256];
	UnsignedByte len;
	xferUnsignedByte(&len);
	if (len) xferUser(text, len);
	text[len] = 0;
	s->set(text);
}

void XferLoad::xferUnicodeString(UnicodeString *s)
{
	UnsignedShort units[2 * 255];
	UnsignedByte len;
	xferUnsignedByte(&len);
	if (!len) { s->clear(); return; }
	xferUser(units, sizeof units[0] * len);
	if (!m_unitsPerCharacter) // no text holds a zero, but the upper half of a 32 bit character is one
	{
		bool zero = len >= 2 && (units[1] == 0 || (len >= 4 && units[3] == 0));
		if (len == 1)
		{
			UnsignedShort next = 1;
			const long here = ftell(m_file);
			zero = fread(&next, sizeof next, 1, m_file) == 1 && next == 0;
			fseek(m_file, here, SEEK_SET);
		}
		m_unitsPerCharacter = zero ? 2 : 1;
	}
	if (m_unitsPerCharacter == 2) xferUser(units + len, sizeof units[0] * len);

	WideChar text[2 * 255 + 1];
	Int n = 0;
	for (Int i = 0; i < len; ++i)
	{
		UnsignedInt c = units[i];
		if (m_unitsPerCharacter == 2) c = units[2 * i] | (UnsignedInt)units[2 * i + 1] << 16;
		else if (sizeof(WideChar) > 2 && c >= 0xD800 && c <= 0xDBFF && i + 1 < len && units[i + 1] >= 0xDC00 && units[i + 1] <= 0xDFFF)
			c = 0x10000 + ((c - 0xD800) << 10) + (units[++i] - 0xDC00);
		if (sizeof(WideChar) == 2 && c > 0x10FFFF) c = 0xFFFD;
		if (sizeof(WideChar) == 2 && c > 0xFFFF) { text[n++] = (WideChar)(0xD800 + ((c - 0x10000) >> 10)); c = 0xDC00 + (c & 0x3FF); }
		text[n++] = (WideChar)c;
	}
	text[n] = 0;
	s->set(text);
}

XferSave::~XferSave()
{
	if (m_file) fclose(m_file); // left open only when something went wrong, which was already reported
}

void XferSave::open(AsciiString path)
{
	if (m_file) throw XFER_FILE_ALREADY_OPEN;
	Xfer::open(path);
	m_file = fopen(path.str(), "w+b");
	if (!m_file) throw XFER_FILE_NOT_FOUND;
}

void XferSave::close()
{
	if (!m_file) throw XFER_FILE_NOT_OPEN;
	const bool failed = ferror(m_file) != 0, notClosed = fclose(m_file) != 0; // the last part is only written here, so a full disk can show up as late as this
	m_file = nullptr;
	m_identifier.clear();
	if (failed || notClosed) throw XFER_WRITE_ERROR;
}

Int XferSave::beginBlock()
{
	m_blocks.push_back(ftell(m_file));
	XferBlockSize size = 0;
	xferInt(&size);
	return XFER_OK;
}

void XferSave::endBlock()
{
	if (m_blocks.empty()) throw XFER_BEGIN_END_MISMATCH;
	const long here = ftell(m_file), start = m_blocks.back();
	m_blocks.pop_back();
	fseek(m_file, start, SEEK_SET);
	XferBlockSize size = (XferBlockSize)(here - start - (long)sizeof size);
	xferInt(&size);
	fseek(m_file, here, SEEK_SET);
}

void XferSave::skip(Int dataSize) { fseek(m_file, dataSize, SEEK_CUR); }

void XferSave::xferSnapshot(Snapshot *snapshot)
{
	if (!snapshot) throw XFER_INVALID_PARAMETERS;
	snapshot->xfer(this);
}

void XferSave::xferImplementation(void *data, Int dataSize) { if (fwrite(data, dataSize, 1, m_file) != 1) throw XFER_WRITE_ERROR; }

void XferSave::xferAsciiString(AsciiString *s)
{
	if (s->getLength() > 255) throw XFER_STRING_ERROR;
	UnsignedByte len = (UnsignedByte)s->getLength();
	xferUnsignedByte(&len);
	if (len) xferUser((void *)s->str(), len);
}

void XferSave::xferUnicodeString(UnicodeString *s) // as UTF-16 on every computer, as Windows holds it
{
	std::vector<UnsignedShort> units;
	for (const WideChar *p = s->str(); *p; ++p)
	{
		UnsignedInt c = (UnsignedInt)*p;
		if (c > 0x10FFFF) c = 0xFFFD;
		if (c > 0xFFFF) { units.push_back((UnsignedShort)(0xD800 + ((c - 0x10000) >> 10))); c = 0xDC00 + (c & 0x3FF); }
		units.push_back((UnsignedShort)c);
	}
	if (units.size() > 255) throw XFER_STRING_ERROR;
	UnsignedByte len = (UnsignedByte)units.size();
	xferUnsignedByte(&len);
	if (len) xferUser(units.data(), sizeof units[0] * len);
}
