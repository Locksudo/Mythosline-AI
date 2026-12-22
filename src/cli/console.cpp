// `mythosline play`: the stage-one text console, one player against the Anthropic backend, saving as
// it goes. Everything the session does is written to the save as it happens, so stopping at any
// point loses nothing but the turn in progress. At the end it shows what the provider reported
// over the run (BRIEF-S2-06). It plays only an experience with one player character (design
// section 16); serve plays any. From BRIEF-S6-13 it plays a new session's opening before the first
// prompt, and `/close` plays the closing and ends it. From BRIEF-S6-14 `/correct [turn] <note>`
// corrects a turn, the latest when no number is given, and rewrites it when it is the latest. From
// BRIEF-S7-09 a turn whose call failed is put back, and from BRIEF-S7-10 `/retry` plays it again: play
// says so when a turn is put back, and when it continues a save in which one waits, and takes no other
// line while an opening waits. From BRIEF-S7-10 it prints the dice of each action the player may see, as
// the action is applied.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <functional>
#include <iostream>
#include <limits>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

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

// The player's status lines on one line (BRIEF-S6-12, choice 8): "[<label>: <text> | …]", or
// nothing when the player may see none.
void print_status(const Game& game, const Session& session, Output& out) {
    const std::string& player = game.players.front();  // play plays one player character
    const std::vector<StatusLine> lines = visible_status(game, session.store(), player, session.scene());
    if (lines.empty()) return;
    std::string text = "[";
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) text += " | ";
        text += lines[i].label + ": " + lines[i].text;
    }
    out.line(text + "]");
}

// A narration flag, marked as for whoever runs the session (BRIEF-S6-12, choice 7).
std::string flag_line(int turn, const NarrationFlag& flag) {
    std::string words;
    for (std::size_t i = 0; i < flag.words.size(); ++i) {
        if (i > 0) words += ", ";
        words += flag.words[i];
    }
    const char* what = flag.kind == "possible_leak" ? "'s narration may reveal a secret: "
                                                    : "'s narration names what is recorded nowhere: ";
    return "[For the host: turn " + std::to_string(turn) + what + words + "]";
}

// The dice of an applied action the player may see, in the text client's form (BRIEF-S7-10, choice 9):
// "[action.check: normal 6 10 9; hunger 3]". An action that rolled nothing prints nothing. Flushed, so
// that the player sees it while the narrator writes.
void print_rolls(const Game& game, const AppliedAction& action, Output& out) {
    if (action.rolls.empty()) return;
    const auto decl = game.actions.find(action.name);
    if (decl == game.actions.end()) return;  // not reached: every applied action is declared
    // play plays one player character, so an action it has any viewer for is that player's to see.
    if (viewers_of(game, decl->second.audience, action.owner).empty()) return;
    std::string text = "[" + action.name + ": ";
    for (std::size_t i = 0; i < action.rolls.size(); ++i) {
        const RollRecord& roll = action.rolls[i];
        if (i > 0) text += "; ";
        text += roll.tag;
        for (std::size_t d = 0; d < roll.dice.size(); ++d) {
            if (d > 0 || !roll.tag.empty()) text += ' ';
            text += std::to_string(roll.dice[d]);
        }
    }
    out.line(text + "]");
    out.flush();
}

// What play is told of a turn as it is played: the rolls, and that a rewrite has begun, so that the
// rolls of the turn played again follow the line that says so.
TurnListener console_listener(const Game& game, Output& out) {
    TurnListener listener;
    listener.on_action = [&game, &out](const AppliedAction& action) { print_rolls(game, action, out); };
    listener.on_turn_replaced = [&out](int turn, const std::string&, const std::string&, const std::string&,
                                       const std::string&) {
        out.line("[Turn " + std::to_string(turn) + " is played again.]");
        out.flush();
    };
    return listener;
}

bool opening_waits(const Session& session) {
    return session.waiting() && session.waiting()->kind == WaitingTurn::Kind::Opening;
}

const char* const kOpeningWaits =
    "[The session has not opened yet. Type /retry to play its opening again, or /quit to stop.]";

// `text` on one line: a line saved by another front-end may hold line breaks.
std::string one_line(std::string text) {
    std::replace_if(text.begin(), text.end(), [](char c) { return c == '\n' || c == '\r'; }, ' ');
    return text;
}

// What the player may do about the turn that has just been put back (BRIEF-S7-10, choice 10), or that
// waited in the save when it was `continued`. Nothing when no turn waits.
void print_waiting(const Session& session, bool continued, Output& out) {
    const std::optional<WaitingTurn>& waiting = session.waiting();
    if (!waiting) return;
    switch (waiting->kind) {
        case WaitingTurn::Kind::Opening:
            out.line(kOpeningWaits);
            break;
        case WaitingTurn::Kind::Closing:
            out.line("[The session is still open. Type /retry to close it again, or /quit to stop.]");
            break;
        case WaitingTurn::Kind::Player:
            out.line(continued ? "[Your last line was never answered: \"" + one_line(waiting->line) +
                                     "\". Type /retry to play it again, or type another line.]"
                               : "[That turn was put back. Type /retry to play it again, or type another line.]");
            break;
    }
}

// The turn's notices and, if it was put back, what the player may do about it; its narration, its flags
// and then the player's status lines; and a blank line. Its rolls were printed as they were made.
void print_turn(const Game& game, const Session& session, const TurnResult& turn, Output& out) {
    for (const Notice& notice : turn.notices) out.line("[" + notice.text + "]");
    if (turn.put_back) print_waiting(session, false, out);
    if (!turn.narration.empty()) out.line(turn.narration);
    for (const NarrationFlag& flag : turn.flags) out.line(flag_line(turn.turn, flag));
    print_status(game, session, out);
    out.line("");
}

// Whether `s` is a whole number as typed: digits only, at least one.
bool is_digits(std::string_view s) {
    if (s.empty()) return false;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
    }
    return true;
}

// The command `/correct`, alone or followed by a space or a tab; `rest` is set to what follows it.
bool is_correct_command(std::string_view typed, std::string_view& rest) {
    constexpr std::string_view kCommand = "/correct";
    if (typed.compare(0, kCommand.size(), kCommand) != 0) return false;
    rest = typed.substr(kCommand.size());
    return rest.empty() || is_blank(rest.front());
}

// `/correct [turn] <note>` (BRIEF-S6-14, choice 9), `rest` being what follows the command: a turn's
// number if the first word is a whole number, else the latest turn; the rest, trimmed, is the note.
// A mistake prints one line and sends nothing. A correction recorded only prints that it is; a
// rewrite prints a line that says so as it begins (console_listener), then the replay as any turn, and
// one that cannot finish its notice and the status line. Returns false when the session cannot go on.
bool play_correction(const Game& game, Session& session, std::string_view rest, const TurnListener& listener,
                     Output& out) {
    rest = trimmed(rest);
    std::string number;  // the turn's number, as typed
    const std::size_t space = rest.find_first_of(" \t");
    const std::string_view first = rest.substr(0, space);
    if (is_digits(first)) {
        number = std::string(first);
        rest = space == std::string_view::npos ? std::string_view() : trimmed(rest.substr(space));
    }
    if (rest.empty()) {
        out.line("[Give a note: /correct [turn] <note>]");
        return true;
    }
    int turn = session.latest_turn();
    if (!number.empty()) {
        // Too many digits for an int is no turn either.
        turn = number.size() <= 9 ? std::stoi(number) : 0;
    } else {
        number = std::to_string(turn);
    }
    if (turn < 1 || turn > session.latest_turn()) {
        out.line("[There is no turn " + number + " yet.]");
        return true;
    }

    CorrectionResult corrected;
    try {
        corrected = session.correct(game.players.front(), turn, std::string(rest), listener);
    } catch (const std::invalid_argument& e) {
        // The note is not valid UTF-8, as a terminal not set to UTF-8 sends it: nothing was sent.
        out.line(std::string("[That correction was not sent: ") + e.what() + ".]");
        return true;
    } catch (const std::exception& e) {  // the save could not be written, or a DiceError
        out.line(e.what());
        return false;
    }
    if (!corrected.rewrite) {
        out.line("[The correction of turn " + std::to_string(turn) + " is recorded.]");
    } else if (corrected.finished) {
        print_turn(game, session, corrected.turn, out);
    } else {
        // The original narration stands, and is on the screen already.
        TurnResult failed = corrected.turn;
        failed.narration.clear();
        print_turn(game, session, failed, out);
    }
    return true;
}

// a + b for counts that are never below 0, held at the largest 64-bit count instead of overflowing,
// as the backend holds each figure of its tally.
std::int64_t plus(std::int64_t a, std::int64_t b) {
    constexpr std::int64_t kMost = std::numeric_limits<std::int64_t>::max();
    return b > 0 && a > kMost - b ? kMost : a + b;
}

// Passes everything on to `out`, and notes whether what was written last left its line open.
class LineWatch : public Output {
public:
    explicit LineWatch(Output& out) : out_(out) {}
    void write(std::string_view text) override {
        out_.write(text);
        if (!text.empty()) open_ = text.back() != '\n';
    }
    void flush() override { out_.flush(); }
    bool open() const { return open_; }

private:
    Output& out_;
    bool open_ = false;
};

}  // namespace

AnthropicUsage add_usage(const AnthropicUsage& a, const AnthropicUsage& b) {
    AnthropicUsage sum;
    sum.calls = b.calls > 0 && a.calls > std::numeric_limits<int>::max() - b.calls ? std::numeric_limits<int>::max()
                                                                                    : a.calls + b.calls;
    sum.input_tokens = plus(a.input_tokens, b.input_tokens);
    sum.cache_write_tokens = plus(a.cache_write_tokens, b.cache_write_tokens);
    sum.cache_read_tokens = plus(a.cache_read_tokens, b.cache_read_tokens);
    sum.output_tokens = plus(a.output_tokens, b.output_tokens);
    return sum;
}

std::string usage_line(const AnthropicUsage& usage) {
    const std::int64_t input = plus(plus(usage.input_tokens, usage.cache_write_tokens), usage.cache_read_tokens);
    return "Model use: " + std::to_string(usage.calls) + (usage.calls == 1 ? " call, " : " calls, ") +
           std::to_string(input) + " input tokens (" + std::to_string(usage.cache_read_tokens) +
           " read from the cache, " + std::to_string(usage.cache_write_tokens) + " written to it), " +
           std::to_string(usage.output_tokens) + " output tokens.";
}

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

Session open_session(const Game& game, ModelRoles roles, const PlayOptions& opts, bool& continued) {
    // The budget numbers and reply limits given at launch hold for a continued session too, so a
    // session stopped by its ceiling plays on when started again with a higher one.
    SessionOptions session_opts;
    session_opts.context_tokens = opts.context_tokens;
    session_opts.session_tokens = opts.session_tokens;
    session_opts.max_tokens = opts.roles.thinker.reply_tokens;
    session_opts.narrator_max_tokens = opts.roles.narrator.reply_tokens;
    session_opts.summary_max_tokens = opts.roles.summary.reply_tokens;
    std::error_code ec;
    if (std::filesystem::exists(opts.save / "header.json", ec)) {
        continued = true;
        return Session::resume(game, roles, opts.save, session_opts);
    }
    continued = false;
    const std::uint64_t seed = opts.seed ? *opts.seed : random_seed();
    return Session(game, roles, Dice::seeded(seed), session_opts, opts.save);
}

Session open_session(const Game& game, ModelBackend& model, const PlayOptions& opts, bool& continued) {
    return open_session(game, ModelRoles{&model, &model, &model}, opts, continued);
}

int play_session(const Game& game, ModelBackend& model, const PlayOptions& opts, Input& in, Output& out) {
    return play_session(game, ModelRoles{&model, &model, &model}, opts, in, out);
}

int play_session(const Game& game, ModelRoles roles, const PlayOptions& opts, Input& in, Output& out) {
    std::optional<Session> session;
    try {
        bool continued = false;
        session.emplace(open_session(game, roles, opts, continued));
        out.line(continued ? std::string("Continuing the saved session.")
                           : "New session saved in " + opts.save_text + ".");
    } catch (const std::exception& e) {  // SaveError above all: a save made from other files, or damaged
        out.line(e.what());
        return 1;
    }

    out.line(session->scene());
    const TurnListener listener = console_listener(game, out);
    if (session->needs_opening()) {
        // A new session's opening (BRIEF-S6-13, choice 9), printed as a turn is, status lines and all.
        TurnResult opening;
        try {
            opening = session->open(listener);
        } catch (const std::exception& e) {  // the save could not be written, or a DiceError
            out.line(e.what());
            return 1;
        }
        print_turn(game, *session, opening, out);
    } else {
        print_status(game, *session, out);  // once before the first prompt
        print_waiting(*session, true, out);
    }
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
        const bool again = typed == "/retry";
        if (again && !session->waiting()) {
            out.line("[No turn is waiting to be played again.]");
            continue;
        }
        if (!again && opening_waits(*session)) {  // nothing can be played or corrected before it
            out.line(kOpeningWaits);
            continue;
        }
        if (std::string_view rest; is_correct_command(typed, rest)) {
            if (!play_correction(game, *session, rest, listener, out)) return 1;
            continue;
        }

        // A closing turn, printed as a turn is, ends play as /quit does (BRIEF-S6-13, choice 9), whether
        // /close plays it or /retry plays it again.
        const bool closing = typed == "/close" || (again && session->waiting()->kind == WaitingTurn::Kind::Closing);
        TurnResult turn;
        try {
            if (again) {
                turn = session->retry(listener);
            } else if (closing) {
                turn = session->close(listener);
            } else {
                // play plays only an experience with one player character, which run_play has checked.
                turn = session->play_turn(game.players.front(), line, listener);
            }
        } catch (const std::invalid_argument& e) {
            // play_turn refuses, before it logs or sends anything, a player who is not a player
            // character and text that is not valid UTF-8. play passes its one player character, so
            // here it is only the text, as a terminal not set to UTF-8 sends it. The player can
            // type again.
            out.line(std::string("[That line was not sent: ") + e.what() + ".]");
            out.line("");
            continue;
        } catch (const std::exception& e) {  // the save could not be written, or a DiceError
            out.line(e.what());
            return 1;
        }
        if (turn.turn == 0) {
            out.line("[The session is closed.]");  // no [session]: no closing turn
            return 0;
        }
        print_turn(game, *session, turn, out);
        if (closing && !turn.put_back) return 0;  // one put back leaves the session open
    }
}

int play_and_report(const Game& game, ModelBackend& model, const AnthropicUsage& usage, const PlayOptions& opts,
                    Input& in, Output& out) {
    return play_and_report(game, ModelRoles{&model, &model, &model}, [&usage] { return usage; }, opts, in, out);
}

int play_and_report(const Game& game, ModelRoles roles, const std::function<AnthropicUsage()>& tally,
                    const PlayOptions& opts, Input& in, Output& out) {
    LineWatch watched(out);
    const int code = play_session(game, roles, opts, in, watched);
    const AnthropicUsage usage = tally();
    if (usage.calls > 0) {
        // After /quit the prompt's line is still open: a console's echo ends it, but a file or
        // pipe does not, and the line of model use must start a line of its own.
        if (watched.open()) out.line("");
        out.line(usage_line(usage));
    }
    return code;
}

int run_play(const PlayOptions& opts, Input& in, Output& out) {
    const CheckedExperience checked = check_experience(opts.experience);
    if (!checked.runnable) {
        for (const Problem& p : checked.problems) out.line(format_problem(p));
        return 1;
    }
    // play is for one person at a terminal (design section 16); serve plays any experience.
    const std::size_t players = checked.game.players.size();
    if (players >= 2) {
        out.line("play is for one player, and this experience has " + std::to_string(players) +
                 " player characters: play it through mythosline serve with a front-end, such as mythosline-client");
        return 1;
    }

    // The only environment variable play reads; test reads none but the temporary directory's,
    // for a test case that resumes.
    const char* key = std::getenv("ANTHROPIC_API_KEY");
    if (key == nullptr || *key == '\0') {
        out.line("ANTHROPIC_API_KEY is not set");
        return 1;
    }
    if (!AnthropicBackend::available()) {
        out.line("this build has no Anthropic backend (it was built with ENGINE_ANTHROPIC=OFF)");
        return 1;
    }
    // One backend for each role, each with its role's model and effort (BRIEF-S6-11, choice 4).
    RoleBackends backends(key, opts.roles);
    // The provider's own figures, cached tokens included, so a person can see caching work: the three
    // backends' tallies, which grow as the session calls them, added up once it has ended.
    return play_and_report(checked.game, backends.roles(), [&backends] { return backends.usage(); }, opts, in, out);
}

}  // namespace engine::cli
