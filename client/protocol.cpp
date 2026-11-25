// The front-end side of the engine's JSON-lines API (protocol.hpp). Every line the client prints
// is fixed by the brief's table "What the client shows"; BRIEF-S3-06 compares them exactly.
#include "protocol.hpp"

#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include <json.hpp>

namespace client {

namespace {

using json = nlohmann::json;

// Fields as the client reads them: one that is missing or of the wrong type is empty, never an
// error.
std::string text_field(const json& message, const char* key) {
    const auto it = message.find(key);
    return it != message.end() && it->is_string() ? it->get<std::string>() : std::string();
}

std::int64_t integer(const json& value) {
    if (value.is_number_unsigned()) {
        const std::uint64_t n = value.get<std::uint64_t>();
        const std::uint64_t most = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
        return static_cast<std::int64_t>(n > most ? most : n);
    }
    if (value.is_number_integer()) return value.get<std::int64_t>();
    return 0;
}

std::int64_t integer_field(const json& message, const char* key) {
    const auto it = message.find(key);
    return it != message.end() ? integer(*it) : 0;
}

bool bool_field(const json& message, const char* key) {
    const auto it = message.find(key);
    return it != message.end() && it->is_boolean() && it->get<bool>();
}

// One roll as the action line shows it: its tag, then its dice, separated by spaces; a roll with
// an empty tag is its dice alone.
std::string roll_text(const json& roll) {
    if (!roll.is_object()) return std::string();
    std::string text = text_field(roll, "tag");
    const auto dice = roll.find("dice");
    if (dice != roll.end() && dice->is_array()) {
        for (const json& die : *dice) {
            if (!text.empty()) text += ' ';
            text += std::to_string(integer(die));
        }
    }
    return text;
}

// "[<name>]", or "[<name>: <roll>; <roll>]". The client never reads an action's result.
std::string action_line(const json& message) {
    std::string text = "[" + text_field(message, "name");
    const auto rolls = message.find("rolls");
    if (rolls != message.end() && rolls->is_array() && !rolls->empty()) {
        text += ": ";
        bool first = true;
        for (const json& roll : *rolls) {
            if (!first) text += "; ";
            first = false;
            text += roll_text(roll);
        }
    }
    return text + "]";
}

std::string_view trimmed(std::string_view text) {
    const std::size_t begin = text.find_first_not_of(" \t");
    if (begin == std::string_view::npos) return std::string_view();
    const std::size_t end = text.find_last_not_of(" \t");
    return text.substr(begin, end - begin + 1);
}

// {"type":"turn","text":"<the line>"}, in that order, with no spaces, non-ASCII text as UTF-8 and
// any bytes that are not valid UTF-8 as U+FFFD.
std::string turn_line(const std::string& text) {
    nlohmann::ordered_json turn;
    turn["type"] = "turn";
    turn["text"] = text;
    return turn.dump(-1, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

class Session {
public:
    explicit Session(Channel& channel) : channel_(channel) {}

    int run() {
        bool ended = false;  // the engine's output has ended, or a write to it failed
        if (wait_for_ready(ended)) play(ended);

        // 4. The end: lines still to come are shown, then the engine's exit.
        channel_.close_input();
        json message;
        if (!ended) {
            while (next(message)) show(message);
        }
        const std::int64_t code = channel_.wait();
        if (code != 0) print_line("[The engine stopped with exit code " + std::to_string(code) + ".]");
        if (have_digest_) print_line("State digest: " + digest_);
        return ready_ && code == 0 ? 0 : 1;
    }

private:
    enum class Event { other, turn_end, refused, failed };

    // 1. The engine's first message, read without prompting: true if it is `ready`.
    bool wait_for_ready(bool& ended) {
        json message;
        for (;;) {
            if (!next(message)) {
                print_line("[The engine stopped before the session was ready.]");
                ended = true;
                return false;
            }
            const std::string type = text_field(message, "type");
            if (type == "ready" || type == "error") {
                show(message);
                return type == "ready";
            }
            // Anything else before `ready` is ignored.
        }
    }

    // 2 and 3. The player's lines, each sent as a turn and followed by the turn's messages, until
    // the session ends.
    void play(bool& ended) {
        std::string typed;
        for (;;) {
            write("> ");
            bool echoed = false;
            const bool got = channel_.read_player_line(typed, echoed);
            // At a terminal the player's Enter, echoed, has already ended the prompt's line, so the
            // client does not end it again (Kale, 2026-11-25).
            if (echoed) ended_by_player();
            if (!got) {
                end_line();  // the prompt's line, at the end of input
                return;
            }
            const std::string_view command = trimmed(typed);
            if (command.empty()) continue;
            if (command == "/quit") return;

            start_turn();
            if (!channel_.send_line(turn_line(typed))) {  // taken as the end of the engine's output
                print_line("[The engine stopped in the middle of a turn.]");
                ended = true;
                return;
            }
            for (;;) {
                json message;
                if (!next(message)) {
                    print_line("[The engine stopped in the middle of a turn.]");
                    ended = true;
                    return;
                }
                const Event event = show(message);
                if (event == Event::turn_end || event == Event::refused) break;  // no turn_end follows a refused line
                if (event == Event::failed) return;
            }
        }
    }

    // The next message: the next line that parses as a JSON object. Other lines are ignored. False
    // at the end of the engine's output.
    bool next(json& message) {
        std::string line;
        while (channel_.read_line(line)) {
            message = json::parse(line, nullptr, false);
            if (message.is_object()) return true;
        }
        return false;
    }

    // Shows one message as the brief's table says. `state`, `change` and types the client does not
    // know show nothing.
    Event show(const json& message) {
        const std::string type = text_field(message, "type");
        if (type == "ready") {
            const char* verb = bool_field(message, "continued") ? "Continuing " : "Playing ";
            print_line(verb + text_field(message, "experience") + " (" + text_field(message, "scene") + ").");
            ready_ = true;
            keep_digest(message);
        } else if (type == "text") {
            piece(integer_field(message, "reply"), text_field(message, "text"));
        } else if (type == "discard") {
            // A discard withdraws text only: nothing is reprinted, and nothing else is undone.
            print_line("[The Storyteller's reply was withdrawn.]");
            shown_since_discard_ = false;
        } else if (type == "summarising") {
            const std::int64_t turns = integer_field(message, "turns");
            print_line(turns == 1 ? std::string("[Summarising 1 earlier turn.]")
                                  : "[Summarising " + std::to_string(turns) + " earlier turns.]");
        } else if (type == "action") {
            print_line(action_line(message));
        } else if (type == "notice") {
            print_line("[" + text_field(message, "text") + "]");
        } else if (type == "error") {
            const std::string text = text_field(message, "text");
            if (text_field(message, "kind") == "bad_message") {
                print_line("[The engine refused a line: " + text + "]");
                return Event::refused;
            }
            print_line("[The session failed: " + text + "]");
            return Event::failed;
        } else if (type == "turn_end") {
            end_line();
            const std::string narration = text_field(message, "narration");
            if (!text_shown_ && !narration.empty()) {
                write(narration);
                end_line();
            }
            write("\n");
            keep_digest(message);
            start_turn();
            return Event::turn_end;
        }
        return Event::other;
    }

    // A piece of narration, as it came. The first piece of a reply stands a blank line after the
    // text of an earlier reply of the turn, unless a discard came between. A bracketed line since
    // that text, an action or a notice, has already ended the line, so then one line end is written
    // instead of two, leaving one empty line (Kale, 2026-11-25).
    void piece(std::int64_t reply, const std::string& text) {
        if (text.empty()) return;  // shows nothing, so it is not text shown
        if (shown_since_discard_ && reply != last_reply_) write(bracketed_since_text_ ? "\n" : "\n\n");
        bracketed_since_text_ = false;
        write(text);
        text_shown_ = true;
        shown_since_discard_ = true;
        last_reply_ = reply;
    }

    void start_turn() {
        text_shown_ = false;
        shown_since_discard_ = false;
        bracketed_since_text_ = false;
        last_reply_ = 0;
    }

    void keep_digest(const json& message) {
        digest_ = text_field(message, "digest");
        have_digest_ = true;
    }

    void write(std::string_view text) {
        if (text.empty()) return;
        channel_.write(text);
        open_ = text.back() != '\n';
    }

    // Ends a line left open, by the prompt or by pieces of narration.
    void end_line() {
        if (open_) write("\n");
    }

    // The player's Enter, echoed by the terminal, ended the prompt's line on the screen.
    void ended_by_player() { open_ = false; }

    // A line of its own.
    void print_line(const std::string& text) {
        end_line();
        write(text + "\n");
        bracketed_since_text_ = true;
    }

    Channel& channel_;
    bool open_ = false;  // text was written without a line end after it
    bool ready_ = false;
    bool have_digest_ = false;  // a `ready` or `turn_end` was received
    std::string digest_;        // the last one's

    // The turn being shown.
    bool text_shown_ = false;           // a piece of narration was shown during it
    bool shown_since_discard_ = false;  // ... since its last discard
    bool bracketed_since_text_ = false; // a bracketed line was printed since the last piece
    std::int64_t last_reply_ = 0;       // the reply of the last piece shown
};

}  // namespace

int run_session(Channel& channel) {
    Session session(channel);
    return session.run();
}

}  // namespace client
