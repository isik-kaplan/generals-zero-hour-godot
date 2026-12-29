// Coldwake. Copyright 2026 the Zero Hour engine project. GPL, see the licence of the files that include this one.
#pragma once

#include "Common/KindOf.h"
#include "Common/Overridable.h"

// The part of a ThingTemplate that nearly every search asks about, so that Thing.h can answer without knowing the rest of the template.
class KindOfBits : public Overridable
{
public:
	const KindOfBits *final() const { return static_cast<const KindOfBits *>(getFinalOverride()); }
	const KindOfMaskType &kinds() const { return m_kindof; }

protected:
	KindOfMaskType m_kindof; ///< kindof bits
};
