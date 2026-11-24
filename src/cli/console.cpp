// `engine play`: the stage-one text console, one player against the Anthropic backend, saving as
// it goes. Everything the session does is written to the save as it happens, so stopping at any
// point loses nothing but the turn in progress.
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#include "cli.hpp"
#include "engine/anthropic_backend.hpp"
#include "engine/dice.hpp"
#include "engine/save.hpp"
#include "engine/session.hpp"
#include "platform.hpp"

namespace engine::cli {

namespace {

// Choosing a seed when a session starts is outside the turn logic, so it may use a random source.
std::uint64_t random_seed() {
    std::random_device device;
    const std::uint64_t high = device();
    const std::uint64_t low = device();
    return (high << 32) ^ low;
}

bool is_blank(char c) {
    return c == ' ' || c == '\t';
}

std::string_view trimmed(std::string_view s) {
    while (!s.empty() && is_blank(s.front())) s.remove_prefix(1);
    while (!s.empty() && is_blank(s.back())) s.remove_suffix(1);
    return s;
}

void print_turn(const TurnResult& turn, Output& out) {
    for (const std::string& notice : turn.notices) out.line("[" + notice + "]");
    if (!turn.narration.empty()) out.line(turn.narration);
    out.line("");
}

}  // namespace

StdOutput::StdOutput(int stream) : stream_(stream) {
    if (!platform::is_console(stream_)) platform::set_binary(stream_);
}

void StdOutput::write(std::string_view text) {
    platform::write(stream_, text);
}

void StdOutput::flush() {
    platform::flush(stream_);
}

bool StreamInput::read_line(std::string& line) {
    if (!std::getline(in_, line)) return false;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    return true;
}

StdInput::StdInput() : console_(platform::is_console(0)) {
    if (!console_) platform::set_binary(0);
}

bool StdInput::read_line(std::string& line) {
    if (console_) return platform::read_console_line(line);
    StreamInput bytes(std::cin);
    return bytes.read_line(line);
}

int play_session(const Game& game, ModelBackend& model, const PlayOptions& opts, Input& in, Output& out) {
    std::optional<Session> session;
    try {
        std::error_code ec;
        if (std::filesystem::exists(opts.save / "header.json", ec)) {
            session.emplace(Session::resume(game, model, opts.save));
            out.line("Continuing the saved session.");
        } else {
            const std::uint64_t seed = opts.seed ? *opts.seed : random_seed();
            session.emplace(game, model, Dice::seeded(seed), SessionOptions{}, opts.save);
            out.line("New session saved in " + opts.save_text + ".");
        }
    } catch (const std::exception& e) {  // SaveError above all: a save made from other files, or damaged
        out.line(e.what());
        return 1;
    }

    out.line(session->scene());
    std::string line;
    for (;;) {
        out.write("> ");
        out.flush();
        if (!in.read_line(line)) {
            out.line("");  // the prompt's line, ended
            return 0;
        }
        const std::string_view typed = trimmed(line);
        if (typed.empty()) continue;
        if (typed == "/quit") return 0;

        TurnResult turn;
        try {
            turn = session->play_turn(line);
        } catch (const std::invalid_argument& e) {
            // The one thing play_turn refuses before it logs or sends anything: text that is not
            // valid UTF-8, as a terminal that is not set to UTF-8 sends it. The player can type again.
            out.line(std::string("[That line was not sent: ") + e.what() + ".]");
            out.line("");
            continue;
        } catch (const std::exception& e) {  // the save could not be written, or a DiceError
            out.line(e.what());
            return 1;
        }
        print_turn(turn, out);
    }
}

int run_play(const PlayOptions& opts, Input& in, Output& out) {
    const CheckedExperience checked = check_experience(opts.experience);
    if (!checked.runnable) {
        for (const Problem& p : checked.problems) out.line(format_problem(p));
        return 1;
    }

    // The only environment variable the program reads.
    const char* key = std::getenv("ANTHROPIC_API_KEY");
    if (key == nullptr || *key == '\0') {
        out.line("ANTHROPIC_API_KEY is not set");
        return 1;
    }
    if (!AnthropicBackend::available()) {
        out.line("this build has no Anthropic backend (it was built with ENGINE_ANTHROPIC=OFF)");
        return 1;
    }
    AnthropicConfig config;
    config.api_key = key;
    if (opts.model) config.model = *opts.model;
    AnthropicBackend backend(config);
    return play_session(checked.game, backend, opts, in, out);
}

}  // namespace engine::cli
