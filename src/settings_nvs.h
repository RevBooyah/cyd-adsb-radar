#pragma once

#include "settings.h"

namespace radar {

// NVS-backed persistence. NVS is not encrypted on this prototype: treat saved
// credentials as plaintext and never print them.
bool loadSettings(Settings& out);
bool saveSettings(const Settings& s);
void clearSettings();

} // namespace radar
