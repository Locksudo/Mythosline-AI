// Finding the engine, and asking a program a question (programs.hpp). Filled in by BRIEF-AP1-03:
// until then nothing is run, and no engine is found.
#include "core/programs.hpp"

namespace app {

void ask(const QString& /*program*/, const QStringList& /*arguments*/, QObject* /*context*/,
         std::function<void(const Answer&)> /*answered*/, int /*wait_ms*/) {}

QString find_engine(const QString& /*beside*/, const QString& /*in_settings*/) {
    return {};
}

std::optional<EngineVersion> read_engine_version(const QByteArray& /*output*/) {
    return {};
}

}  // namespace app
