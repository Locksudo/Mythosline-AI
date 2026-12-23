// The state of a session, built from the engine's messages (table.hpp). Filled in by BRIEF-AP1-02:
// until then no message changes anything and nothing is allowed.
#include "core/table.hpp"

namespace app {

Allowed allowed(const Table& /*table*/) {
    return {};
}

Change apply(Table& /*table*/, const QJsonObject& /*message*/) {
    return {};
}

}  // namespace app
