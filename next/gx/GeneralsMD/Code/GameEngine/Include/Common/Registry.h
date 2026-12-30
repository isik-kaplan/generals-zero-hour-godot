// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: what the installer of the game wrote down. key "": the value of the path itself. path: "" or a part below the game's own, such as "\\ergc".
#pragma once
#include "Common/AsciiString.h"

Bool GetStringFromRegistry(AsciiString path, AsciiString key, AsciiString &value);         ///< of Zero Hour. False leaves value as it is
Bool GetStringFromGeneralsRegistry(AsciiString path, AsciiString key, AsciiString &value); ///< of Generals
AsciiString GetRegistryLanguage(); ///< "english" when nothing tells it
