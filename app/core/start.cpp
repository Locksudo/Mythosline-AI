// What is checked before a session starts (start.hpp). Filled in by BRIEF-AP1-03: until then
// nothing is checked, and `checked` is never called.
#include "core/start.hpp"

namespace app {

void check_start(const QString& /*engine*/, const QString& /*experience*/, QObject* /*context*/,
                 std::function<void(const StartCheck&)> /*checked*/) {}

QString advice(const QString& /*reason*/, const SessionOptions& /*options*/) {
    return {};
}

QString usual_save(const QString& /*experience*/) {
    return {};
}

bool holds_a_game(const QString& /*save*/) {
    return false;
}

}  // namespace app
