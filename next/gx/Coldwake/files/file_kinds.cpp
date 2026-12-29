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

// Coldwake: the kinds of open files, see files.h. Derived from EA's RAMFile, LocalFile and StreamingArchiveFile.

#include "PreRTS.h"
#include "files/files.h"

#include <cstdarg>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace files
{
// Reader

Reader::~Reader() {}

Int Reader::readChar()
{
	Char c;
	return read(&c, sizeof(c)) == sizeof(c) ? (Int)c : EOF;
}

Int Reader::readWideChar()
{
	WideChar c;
	return read(&c, sizeof(c)) == sizeof(c) ? (Int)c : WEOF;
}

Int Reader::seek(Int to, seekMode from)
{
	if (from == CURRENT) to += m_at;
	else if (from == END) to += m_size;
	else if (from != START) return -1;
	return m_at = std::clamp(to, 0, m_size);
}

// The rest of the line with its line end, as much of it as fits. The next read starts at the next line.
void Reader::nextLine(Char *buffer, Int size)
{
	Int n = 0;
	for (Char c; read(&c, 1) == 1; )
	{
		if (buffer && n < size - 1) buffer[n++] = c;
		if (c == '\n') break;
	}
	if (buffer && size > 0) buffer[n] = 0;
}

// Skips everything up to a character that can start a word, and returns the word. The character after it is read again next time.
template <typename Start, typename Goes>
static Bool scan(Reader &file, std::string &word, Start starts, Goes goesOn)
{
	Char c;
	do { if (file.read(&c, 1) != 1) return FALSE; } while (!starts(c));
	do { if (c) word += c; if (file.read(&c, 1) != 1) return TRUE; } while (goesOn(c));
	file.seek(-1, File::CURRENT);
	return TRUE;
}

static bool isDigit(Char c) { return c >= '0' && c <= '9'; }
static bool isBlank(Char c) { return isspace((unsigned char)c) != 0; }

Bool Reader::scanInt(Int &value)
{
	std::string word;
	const Bool found = scan(*this, word, [](Char c) { return isDigit(c) || c == '-'; }, isDigit);
	value = found ? atoi(word.c_str()) : 0;
	return found;
}

Bool Reader::scanReal(Real &value)
{
	std::string word;
	const Bool found = scan(*this, word, [](Char c) { return isDigit(c) || c == '-' || c == '.'; },
		[&word](Char c) { return isDigit(c) || (c == '.' && word.find('.') == std::string::npos); });
	value = found ? (Real)atof(word.c_str()) : 0.0f;
	return found;
}

Bool Reader::scanString(AsciiString &value)
{
	std::string word;
	const Bool found = scan(*this, word, [](Char c) { return !isBlank(c); }, [](Char c) { return !isBlank(c); });
	value.set(word.c_str());
	return found;
}

char *Reader::readEntireAndClose()
{
	const Int bytes = size();
	char *data = MSGNEW("MemoryFile") char[bytes];
	read(data, bytes);
	close();
	return data;
}

File *Reader::convertToRAMFile()
{
	seek(0, START);
	const Int bytes = size();
	char *data = MSGNEW("MemoryFile") char[bytes];
	MemoryFile *copy = newInstance(MemoryFile);
	copy->take(getName(), getAccess(), data, std::max(read(data, bytes), 0));
	if (m_deleteOnClose) copy->deleteOnClose();
	m_deleteOnClose = FALSE;
	close();
	deleteInstance(this);
	return copy;
}

// MemoryFile

MemoryFile::~MemoryFile() { delete[] m_data; }

void MemoryFile::take(const char *name, Int access, char *data, Int size)
{
	File::open(name, access);
	m_data = data;
	m_size = size;
}

void MemoryFile::close()
{
	delete[] m_data;
	m_data = nullptr;
	File::close();
}

Int MemoryFile::read(void *buffer, Int bytes)
{
	if (!m_data) return -1;
	bytes = std::min(bytes, m_size - m_at);
	if (bytes > 0 && buffer) memcpy(buffer, m_data + m_at, bytes);
	m_at += bytes;
	return bytes;
}

char *MemoryFile::readEntireAndClose()
{
	char *data = m_data;
	m_data = nullptr;
	close();
	return data ? data : NEW char[1];
}

// Source

#ifdef _WIN32
std::shared_ptr<Source> Source::open(const char *path)
{
	HANDLE handle = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (handle == INVALID_HANDLE_VALUE) return nullptr;
	std::shared_ptr<Source> source(new Source);
	source->m_handle = (intptr_t)handle;
	return source;
}

Source::~Source() { CloseHandle((HANDLE)m_handle); }

size_t Source::read(void *buffer, size_t bytes, uint64_t from) const
{
	size_t done = 0;
	while (done < bytes)
	{
		OVERLAPPED at = {};
		at.Offset = (DWORD)(from + done);
		at.OffsetHigh = (DWORD)((from + done) >> 32);
		DWORD n = 0;
		if (!ReadFile((HANDLE)m_handle, (char *)buffer + done, (DWORD)std::min(bytes - done, (size_t)1 << 30), &n, &at) || n == 0) break;
		done += n;
	}
	return done;
}
#else
std::shared_ptr<Source> Source::open(const char *path)
{
	const int handle = ::open(path, O_RDONLY | O_CLOEXEC);
	if (handle < 0) return nullptr;
	std::shared_ptr<Source> source(new Source);
	source->m_handle = handle;
	return source;
}

Source::~Source() { ::close((int)m_handle); }

size_t Source::read(void *buffer, size_t bytes, uint64_t from) const
{
	size_t done = 0;
	while (done < bytes)
	{
		const ssize_t n = pread((int)m_handle, (char *)buffer + done, bytes - done, (off_t)(from + done));
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) break;
		done += (size_t)n;
	}
	return done;
}
#endif

// PartFile

PartFile::~PartFile() {}

void PartFile::take(const char *name, std::shared_ptr<Source> source, uint32_t from, Int size)
{
	File::open(name, READ | BINARY | STREAMING);
	m_source = std::move(source);
	m_from = from;
	m_size = size;
}

void PartFile::close()
{
	m_source.reset();
	File::close();
}

Int PartFile::read(void *buffer, Int bytes)
{
	enum { PIECE = 16 * 1024 };
	if (!m_source) return 0;
	bytes = std::min(bytes, m_size - m_at);
	if (bytes <= 0) return 0;
	if (!buffer) { m_at += bytes; return bytes; }
	if (bytes >= PIECE)
		bytes = (Int)m_source->read(buffer, bytes, (uint64_t)m_from + m_at);
	else
	{
		if (m_at < m_pieceAt || m_at + bytes > m_pieceAt + m_pieceSize)
		{
			if (!m_piece) m_piece.reset(new char[PIECE]);
			m_pieceAt = m_at;
			m_pieceSize = (Int)m_source->read(m_piece.get(), std::min<Int>(PIECE, m_size - m_at), (uint64_t)m_from + m_at);
			bytes = std::min(bytes, m_pieceSize);
		}
		memcpy(buffer, m_piece.get() + (m_at - m_pieceAt), bytes);
	}
	m_at += bytes;
	return bytes;
}

// DiskFile

DiskFile::~DiskFile() { if (m_file) fclose(m_file); }

Bool DiskFile::open(const Char *path, Int access, size_t bufferSize)
{
	if (!File::open(path, access)) return FALSE;
	std::string how;
	if ((m_access & READWRITE) == READWRITE) how = m_access & APPEND ? "a+" : m_access & (TRUNCATE | CREATE) ? "w+" : "r+";
	else if (m_access & WRITE) how = m_access & APPEND ? "a" : "w";
	else how = "r";
	if (m_access & BINARY) how += "b";
	m_file = fopen(path, how.c_str());
	if (!m_file)
	{
		closeWithoutDelete();
		return FALSE;
	}
	setvbuf(m_file, nullptr, bufferSize == 0 ? _IONBF : m_access & LINEBUF ? _IOLBF : _IOFBF, bufferSize);
	if (m_access & APPEND) fseek(m_file, 0, SEEK_END);
	return TRUE;
}

void DiskFile::close()
{
	if (m_file) fclose(m_file);
	m_file = nullptr;
	File::close();
}

Int DiskFile::read(void *buffer, Int bytes)
{
	if (!m_file) return -1;
	if (buffer) return (Int)fread(buffer, 1, bytes, m_file);
	fseek(m_file, bytes, SEEK_CUR);
	return bytes;
}

Int DiskFile::write(const void *buffer, Int bytes)
{
	return m_file && buffer ? (Int)fwrite(buffer, 1, bytes, m_file) : -1;
}

Int DiskFile::writeFormat(const Char *format, ...)
{
	va_list args;
	va_start(args, format);
	char text[1024];
	const Int length = vsnprintf(text, sizeof(text), format, args);
	va_end(args);
	return write(text, std::clamp<Int>(length, 0, sizeof(text) - 1));
}

Int DiskFile::writeFormat(const WideChar *format, ...)
{
	va_list args;
	va_start(args, format);
	UnicodeString text;
	text.format_va(format, args);
	va_end(args);
	return write(text.str(), text.getLength() * sizeof(WideChar));
}

Int DiskFile::writeChar(const Char *c) { return write(c, sizeof(*c)) == sizeof(*c) ? (Int)(UnsignedByte)*c : EOF; }
Int DiskFile::writeChar(const WideChar *c) { return write(c, sizeof(*c)) == sizeof(*c) ? (Int)*c : WEOF; }
Bool DiskFile::flush() { return m_file && fflush(m_file) != EOF; }

Int DiskFile::seek(Int to, seekMode from)
{
	if (!m_file || fseek(m_file, to, from == START ? SEEK_SET : from == CURRENT ? SEEK_CUR : SEEK_END) != 0) return -1;
	return (Int)ftell(m_file);
}
}
