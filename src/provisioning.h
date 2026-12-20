#pragma once

#include "settings.h"

namespace radar {

// Runs the first-boot (or re-provision) access point and web form, blocking
// until the user saves valid settings or the idle timeout expires.
// On success the saved settings are written to NVS and copied into `out`.
// The caller should reboot after a successful save.
bool runProvisioning(Settings& out, const Settings& current);

// The same form, minus Wi-Fi name and password, served on the home network at
// http://<board address>/ and http://cydradar.local/. Call beginConfigServer
// once Wi-Fi is up, then pollConfigServer every loop.
enum class ConfigChange { None, Applied, Restart };
void beginConfigServer(Settings& live);
// Applied: `live` was updated and saved. Restart: saved; the caller must
// restart for it to take effect (feed or lookup URL, flip, touch).
ConfigChange pollConfigServer();

} // namespace radar
