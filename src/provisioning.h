#pragma once

#include "settings.h"

namespace radar {

// Runs the first-boot (or re-provision) access point and web form, blocking
// until the user saves valid settings or the idle timeout expires.
// On success the saved settings are written to NVS and copied into `out`.
// The caller should reboot after a successful save.
bool runProvisioning(Settings& out, const Settings& current);

} // namespace radar
