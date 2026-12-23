// One run of the engine, and the session it plays (session.hpp). Filled in by BRIEF-AP1-02: until
// then it keeps the options it is given, and starts nothing.
#include "core/session.hpp"

namespace app {

struct Session::Run {
    SessionOptions options;
    Table table;
};

Session::Session(QObject* parent) : QObject(parent), run_(std::make_unique<Run>()) {}

Session::~Session() = default;

void Session::start(const SessionOptions& options) {
    run_->options = options;
}

void Session::reopen(std::optional<qint64> /*session_tokens*/) {}

bool Session::say(const QString& /*line*/) {
    return false;
}

bool Session::retry() {
    return false;
}

bool Session::close() {
    return false;
}

void Session::leave() {}

void Session::stop() {}

const Table& Session::table() const {
    return run_->table;
}

const SessionOptions& Session::options() const {
    return run_->options;
}

}  // namespace app
