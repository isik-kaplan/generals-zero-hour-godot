// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: reads map files. A map is a tree of labelled chunks; whoever knows a label registers a function for it.
// A map may come from a stranger, so nothing the file does not hold is handed on as if it had been read.
#pragma once

#include <unordered_map>
#include <vector>
#include "Common/Dict.h"
#include "Common/MapReaderWriterInfo.h"

typedef unsigned short DataChunkVersionType;
class DataChunkInput;

struct DataChunkInfo
{
	AsciiString label;
	AsciiString parentLabel;
	DataChunkVersionType version;
	Int dataSize;
};
typedef Bool (*DataChunkParserPtr)(DataChunkInput &file, DataChunkInfo *info, void *userData);

class DataChunkInput
{
public:
	DataChunkInput(ChunkInputStream *stream);

	Bool isValidFileType() const { return m_valid; }
	/// parentLabel: empty for the outermost chunks. Of two functions for one label, the later one counts.
	void registerParser(const AsciiString &label, const AsciiString &parentLabel, DataChunkParserPtr parser);
	Bool parse(void *userData = nullptr); ///< all chunks at this place. A parser may call it for the chunks inside its own

	AsciiString openDataChunk(DataChunkVersionType *version);
	void closeDataChunk(); ///< goes to the end of it
	Bool atEndOfFile() const { return m_file->eof(); }
	Bool atEndOfChunk() const { return m_open.empty() || left() <= 0; }
	DataChunkVersionType getChunkVersion() const { return m_open.empty() ? 0 : m_open.back().version; }
	UnsignedInt getChunkDataSize() const { return m_open.empty() ? 0 : m_open.back().size; }
	UnsignedInt getChunkDataSizeLeft() const { return m_open.empty() ? 0 : left(); }

	Real readReal() { return plain<Real>(); }
	Int readInt() { return plain<Int>(); }
	Byte readByte() { return plain<Byte>(); }
	void readArrayOfBytes(char *to, Int bytes) { readExact(to, bytes); }
	AsciiString readAsciiString();
	UnicodeString readUnicodeString();
	NameKeyType readNameKey() { return nameKey(readInt()); }
	Dict readDict();

	void *m_currentObject = nullptr; ///< for the parsers: what an outer chunk made and an inner one fills in
	void *m_userData = nullptr;

private:
	struct Chunk { AsciiString label; DataChunkVersionType version; Int size; long long end; };
	struct Parser { AsciiString label, parentLabel; DataChunkParserPtr parser; };

	Int left() const { return (Int)(m_open.back().end - m_file->tell()); }
	void readExact(void *to, Int bytes); ///< throws ERROR_CORRUPT_FILE_FORMAT when the chunk or the file ends before
	template<class T> T plain() { T value; readExact(&value, sizeof value); return value; }
	AsciiString name(UnsignedInt id) const { const auto n = m_names.find(id); return n == m_names.end() ? AsciiString::TheEmptyString : n->second; }
	NameKeyType nameKey(Int idAndType) const;

	ChunkInputStream *m_file;
	Bool m_valid = false;
	std::unordered_map<UnsignedInt, AsciiString> m_names; ///< the table at the start of the file
	std::vector<Parser> m_parsers;
	std::vector<Chunk> m_open; ///< the innermost one last
};
