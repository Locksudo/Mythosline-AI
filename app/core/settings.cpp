// The app's settings file (settings.hpp). Filled in by BRIEF-AP1-03: until then no file is read or
// written.
#include "core/settings.hpp"

namespace app {

QString settings_path() {
    return {};
}

Settings read_settings(const QString& /*path*/) {
    return {};
}

bool write_settings(const QString& /*path*/, const Settings& /*settings*/) {
    return false;
}

}  // namespace app
