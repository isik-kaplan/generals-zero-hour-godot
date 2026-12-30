// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: one description of what a thing holds, used to save it, to load it and to add up its checksum. The order and the bytes are EA's:
// saved games, replays and the comparison between players depend on them.
#pragma once

#include <list>
#include <vector>
#include "Common/Science.h"
#include "Common/Upgrade.h"

class Snapshot;
class Matrix3D;
typedef Int Color;
enum ObjectID CPP_11(: Int);
enum DrawableID CPP_11(: Int);

typedef UnsignedByte XferVersion;
typedef Int XferBlockSize;

enum XferMode CPP_11(: Int) { XFER_INVALID = 0, XFER_SAVE, XFER_LOAD, XFER_CRC };

enum XferStatus CPP_11(: Int) ///< thrown when it goes wrong
{
	XFER_STATUS_INVALID = 0,
	XFER_OK,
	XFER_EOF,
	XFER_FILE_NOT_FOUND,
	XFER_FILE_NOT_OPEN,
	XFER_FILE_ALREADY_OPEN,
	XFER_READ_ERROR,
	XFER_WRITE_ERROR,
	XFER_MODE_UNKNOWN,
	XFER_SKIP_ERROR,
	XFER_BEGIN_END_MISMATCH,
	XFER_OUT_OF_MEMORY,
	XFER_STRING_ERROR,       ///< too long
	XFER_INVALID_VERSION,    ///< newer than this program
	XFER_INVALID_PARAMETERS,
	XFER_LIST_NOT_EMPTY,     ///< asked to load into a list that already holds something
	XFER_UNKNOWN_STRING,     ///< a name that the game does not know
	XFER_ERROR_UNKNOWN
};

enum XferOptions CPP_11(: UnsignedInt) { XO_NONE = 0, XO_NO_POST_PROCESSING = 1 };

class Xfer
{
public:
	virtual ~Xfer() {}

	XferMode getXferMode() const { return m_xferMode; }
	AsciiString getIdentifier() const { return m_identifier; }
	void setOptions(UnsignedInt options) { m_options |= options; }
	UnsignedInt getOptions() const { return m_options; }

	virtual void open(AsciiString identifier) { m_identifier = identifier; }
	virtual void close() = 0;
	virtual Int beginBlock() { return 0; } ///< loading: the size of the block
	virtual void endBlock() {}
	virtual void skip(Int dataSize) {}
	virtual void xferSnapshot(Snapshot *snapshot) = 0;

	virtual void xferUser(void *data, Int dataSize) { xferImplementation(data, dataSize); }
	void xferByte(Byte *v) { plain(v); }
	void xferUnsignedByte(UnsignedByte *v) { plain(v); }
	void xferBool(Bool *v) { plain(v); }
	void xferInt(Int *v) { plain(v); }
	virtual void xferUnsignedInt(UnsignedInt *v) { plain(v); }
	void xferShort(Short *v) { plain(v); }
	void xferUnsignedShort(UnsignedShort *v) { plain(v); }
	void xferDouble(double *v) { plain(v); }
	void xferColor(Color *v) { plain(v); }
	void xferObjectID(ObjectID *v) { plain(v); }
	virtual void xferDrawableID(DrawableID *v) { plain(v); }
	virtual void xferReal(Real *v) { plain(v); }
	virtual void xferAsciiString(AsciiString *s) { xferImplementation((void *)s->str(), s->getLength()); }
	virtual void xferUnicodeString(UnicodeString *s) { xferImplementation((void *)s->str(), sizeof(WideChar) * s->getLength()); }
	virtual void xferLogString(const AsciiString &s) {} ///< only for the record of a deep checksum

	void xferVersion(XferVersion *version, XferVersion newest) { plain(version); if (*version > newest) throw XFER_INVALID_VERSION; }
	void xferCoord2D(Coord2D *v) { xferReal(&v->x); xferReal(&v->y); }
	void xferCoord3D(Coord3D *v) { xferReal(&v->x); xferReal(&v->y); xferReal(&v->z); }
	void xferICoord2D(ICoord2D *v) { plain(&v->x); plain(&v->y); }
	void xferICoord3D(ICoord3D *v) { plain(&v->x); plain(&v->y); plain(&v->z); }
	void xferIRegion2D(IRegion2D *v) { xferICoord2D(&v->lo); xferICoord2D(&v->hi); }
	void xferRGBColor(RGBColor *v) { xferReal(&v->red); xferReal(&v->green); xferReal(&v->blue); }
	void xferRGBAColorInt(RGBAColorInt *v) { plain(&v->red); plain(&v->green); plain(&v->blue); plain(&v->alpha); }
	void xferMatrix3D(Matrix3D *matrix);
	void xferSTLObjectIDVector(std::vector<ObjectID> *ids) { list(ids); }
	void xferSTLObjectIDList(std::list<ObjectID> *ids) { list(ids); }
	void xferSTLIntList(std::list<Int> *numbers) { list(numbers); }
	void xferMapName(AsciiString *path);           ///< saved without the folders of this computer
	void xferScienceType(ScienceType *science);    ///< saved by name, as are upgrades: a mod may change their numbers
	void xferScienceVec(ScienceVec *sciences);
	void xferUpgradeMask(UpgradeMaskType *upgrades);

protected:
	virtual void xferImplementation(void *data, Int dataSize) = 0;

	UnsignedInt m_options = XO_NONE;
	XferMode m_xferMode = XFER_INVALID;
	AsciiString m_identifier;

private:
	template<class T> void plain(T *v) { xferImplementation(v, sizeof(T)); }
	void versionOne() { XferVersion version = 1; xferVersion(&version, 1); }
	template<class List> void list(List *values)
	{
		versionOne();
		UnsignedShort count = (UnsignedShort)values->size();
		plain(&count);
		if (m_xferMode != XFER_LOAD) { for (auto value : *values) plain(&value); return; }
		if (!values->empty()) throw XFER_LIST_NOT_EMPTY;
		for (; count; --count) { typename List::value_type value; plain(&value); values->push_back(value); }
	}
};
