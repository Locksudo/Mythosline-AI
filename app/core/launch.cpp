// The app's command line (launch.hpp). Filled in by BRIEF-AP1-03: until then every argument is
// ignored.
#include "core/launch.hpp"

namespace app {

bool Launch::start_now() const {
    return false;
}

std::variant<Launch, NoWindow> read_launch(const QStringList& /*arguments*/) {
    return {};
}

}  // namespace app
