// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"
#include <algorithm>
#include <cstring>
#include "Common/DataChunk.h"
#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Compression.h"

Bool ChunkInputStream::open(AsciiString path)
{
	close();
	File *file = TheFileSystem->openFile(path.str(), File::READ | File::BINARY);
	if (!file) return false;
	m_size = file->size();
	if (!m_size) { file->close(); return false; }
	m_data.reset(file->readEntireAndClose());
	if (CompressionManager::isDataCompressed(m_data.get(), m_size))
	{
		const Int size = CompressionManager::getUncompressedSize(m_data.get(), m_size);
		if (size > 0 && size <= 64 * 1024 * 1024) // no map is larger: the file is damaged or a trap
		{
			std::unique_ptr<char[]> unpacked(NEW char[size]);
			if (CompressionManager::decompressData(m_data.get(), m_size, unpacked.get(), size) == size) { m_data = std::move(unpacked); m_size = size; }
		}
	}
	return true;
}

Int ChunkInputStream::read(void *to, Int bytes)
{
	bytes = std::min(bytes, m_size - m_pos);
	if (bytes > 0) { memcpy(to, m_data.get() + m_pos, bytes); m_pos += bytes; }
	return bytes;
}

DataChunkInput::DataChunkInput(ChunkInputStream *stream) : m_file(stream)
{
	char tag[4] = {};
	Int count = 0;
	m_file->read(tag, sizeof tag);
	if (memcmp(tag, "CkMp", sizeof tag) != 0) return; // an old kind of file
	m_file->read(&count, sizeof count);
	for (Int i = 0; i < count && !m_file->eof(); ++i) // a damaged file can claim any count
	{
		unsigned char len = 0;
		char text[256] = {};
		UnsignedInt id = 0;
		m_file->read(&len, sizeof len);
		m_file->read(text, len);
		m_file->read(&id, sizeof id);
		m_names[id] = text;
	}
	m_valid = count > 0 && !m_file->eof();
}

void DataChunkInput::registerParser(const AsciiString &label, const AsciiString &parentLabel, DataChunkParserPtr parser)
{
	for (Parser &p : m_parsers) if (p.label == label && p.parentLabel == parentLabel) { p.parser = parser; return; }
	m_parsers.push_back({label, parentLabel, parser});
}

Bool DataChunkInput::parse(void *userData)
{
	if (!m_valid) return false;
	DataChunkInfo info;
	if (!m_open.empty()) info.parentLabel = m_open.back().label;
	const AsciiString parent = info.parentLabel;
	while (!atEndOfFile() && (m_open.empty() || left() >= 4))
	{
		info.label = openDataChunk(&info.version);
		if (atEndOfFile()) break;
		info.parentLabel = parent;
		info.dataSize = getChunkDataSize();
		for (const Parser &p : m_parsers)
			if (p.label == info.label && p.parentLabel == parent)
			{
				if (!p.parser(*this, &info, userData)) return false;
				break; // the list may have moved
			}
		closeDataChunk();
	}
	return true;
}

AsciiString DataChunkInput::openDataChunk(DataChunkVersionType *version)
{
	UnsignedInt id = 0;
	Chunk chunk = {};
	m_file->read(&id, sizeof id);
	m_file->read(&chunk.version, sizeof chunk.version);
	m_file->read(&chunk.size, sizeof chunk.size);
	if (chunk.size < 0 || (!m_open.empty() && chunk.size > left())) throw ERROR_CORRUPT_FILE_FORMAT; // a chunk lies inside its parent
	chunk.label = name(id);
	chunk.end = (long long)m_file->tell() + chunk.size;
	*version = chunk.version;
	m_open.push_back(chunk);
	return atEndOfFile() ? AsciiString::TheEmptyString : chunk.label;
}

void DataChunkInput::closeDataChunk()
{
	if (m_open.empty()) return;
	if (left() > 0) m_file->absoluteSeek((UnsignedInt)m_open.back().end);
	m_open.pop_back();
}

void DataChunkInput::readExact(void *to, Int bytes)
{
	if (m_open.empty() || bytes < 0 || left() < bytes || m_file->read(to, bytes) != bytes) throw ERROR_CORRUPT_FILE_FORMAT;
}

AsciiString DataChunkInput::readAsciiString()
{
	const UnsignedShort len = plain<UnsignedShort>();
	AsciiString s;
	if (!len) return s;
	char *to = s.getBufferForRead(len);
	to[0] = to[len] = 0;
	readExact(to, len);
	return s;
}

UnicodeString DataChunkInput::readUnicodeString() // two bytes for each character in the file, on every computer
{
	const UnsignedShort len = plain<UnsignedShort>();
	UnicodeString s;
	if (!len) return s;
	std::vector<UnsignedShort> units(len);
	readExact(units.data(), len * (Int)sizeof units[0]);
	WideChar *to = s.getBufferForRead(len);
	std::copy(units.begin(), units.end(), to);
	to[len] = 0;
	return s;
}

NameKeyType DataChunkInput::nameKey(Int idAndType) const { return TheNameKeyGenerator->nameToKey(name(idAndType >> 8)); }

Dict DataChunkInput::readDict()
{
	const UnsignedShort count = plain<UnsignedShort>();
	Dict d(count);
	for (Int i = 0; i < count; ++i)
	{
		const Int idAndType = readInt();
		const NameKeyType key = nameKey(idAndType);
		switch (idAndType & 0xff)
		{
			case Dict::DICT_BOOL: d.setBool(key, readByte() != 0); break;
			case Dict::DICT_INT: d.setInt(key, readInt()); break;
			case Dict::DICT_REAL: d.setReal(key, readReal()); break;
			case Dict::DICT_ASCIISTRING: d.setAsciiString(key, readAsciiString()); break;
			case Dict::DICT_UNICODESTRING: d.setUnicodeString(key, readUnicodeString()); break;
			default: throw ERROR_CORRUPT_FILE_FORMAT;
		}
	}
	return d;
}
