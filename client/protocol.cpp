// The front-end side of the engine's JSON-lines API (protocol.hpp). Every line the client prints
// is fixed by the brief's table "What the client shows"; BRIEF-S3-06 compares them exactly. A
// group session, one whose first `ready` lists two or more player characters, is played as a hot
// seat by the rules of BRIEF-S4-03: every player character at one terminal, each typed line naming
// its speaker, and each message shown once however many players it was sent to. A solo session is
// played exactly as in stage three.
#include "protocol.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <json.hpp>

namespace client {

namespace {

using json = nlohmann::json;

constexpr std::size_t kNobody = static_cast<std::size_t>(-1);  // no player character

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

// The message as JSON, compact, with non-ASCII text as UTF-8 and any bytes that are not valid
// UTF-8 as U+FFFD.
std::string written(const nlohmann::ordered_json& message) {
    return message.dump(-1, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

// {"type":"turn","text":"<the line>"}, in that order: a solo session's turn, which names no player.
std::string turn_line(const std::string& text) {
    nlohmann::ordered_json turn;
    turn["type"] = "turn";
    turn["text"] = text;
    return written(turn);
}

// {"type":"turn","player":"<ID>","text":"<text>"}, in that order: a group session's turn.
std::string turn_line(const std::string& player, const std::string& text) {
    nlohmann::ordered_json turn;
    turn["type"] = "turn";
    turn["player"] = player;
    turn["text"] = text;
    return written(turn);
}

// The names joined by ", ", with `last` before the last of them: "a", "a<last>b", "a, b<last>c".
std::string listed(const std::vector<std::string>& names, const char* last) {
    std::string text;
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (i > 0) text += i + 1 == names.size() ? last : ", ";
        text += names[i];
    }
    return text;
}

// The players of a group session, from the first `ready`'s `players`: two or more strings, none
// repeated. Empty if the session is solo.
std::vector<std::string> group_players(const json& ready) {
    const auto players = ready.find("players");
    if (players == ready.end() || !players->is_array() || players->size() < 2) return {};
    std::vector<std::string> ids;
    for (const json& player : *players) {
        if (!player.is_string()) return {};
        std::string id = player.get<std::string>();
        for (const std::string& earlier : ids) {
            if (earlier == id) return {};
        }
        ids.push_back(std::move(id));
    }
    return ids;
}

// Each player character's name, as the client shows it and a player types it: the part of its ID
// after the first dot, or the whole ID if that part is empty, the ID has no dot, or another
// player character's ID gives the same name.
std::vector<std::string> names_of(const std::vector<std::string>& ids) {
    std::vector<std::string> given;
    for (const std::string& id : ids) {
        const std::size_t dot = id.find('.');
        given.push_back(dot == std::string::npos || dot + 1 == id.size() ? id : id.substr(dot + 1));
    }
    std::vector<std::string> names;
    for (std::size_t i = 0; i < ids.size(); ++i) {
        bool shared = false;
        for (std::size_t j = 0; j < ids.size(); ++j) {
            if (j != i && given[j] == given[i]) shared = true;
        }
        names.push_back(shared ? ids[i] : given[i]);
    }
    return names;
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
            while (next(message)) receive(message);
        }
        const std::int64_t code = channel_.wait();
        if (code != 0) print_line("[The engine stopped with exit code " + std::to_string(code) + ".]");
        if (have_digest_) print_line("State digest: " + digest_);
        return ready_ && code == 0 ? 0 : 1;
    }

private:
    enum class Event { other, turn_end, refused, failed };

    // 1. The engine's first message, read without prompting: true if it is `ready`. The first
    // `ready` decides whether the session is solo or a group; in a group, only a copy that a group
    // session shows (the first player character's, or one with no viewer) is the `ready` shown.
    bool wait_for_ready(bool& ended) {
        json message;
        for (;;) {
            if (!next(message)) {
                print_line("[The engine stopped before the session was ready.]");
                ended = true;
                return false;
            }
            const std::string type = text_field(message, "type");
            if (type == "error") {
                show(message);
                return false;
            }
            if (type != "ready") continue;  // anything else before `ready` is ignored
            if (!decided_) decide(message);
            if (group() && !shown_copy(message)) continue;
            show(message);
            if (group()) {
                print_line("Players: " + listed(names_, ", ") + ". Begin each line with a name and a colon, such as \"" +
                           names_.front() + ": I look around.\"");
            }
            return true;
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

            std::string line;
            if (group()) {
                std::string player;
                std::string text;
                if (!spoken(typed, player, text)) {  // sends nothing, and prompts again
                    print_line("[Begin the line with the name of the character who speaks it and a colon: " +
                               listed(names_, " or ") + ".]");
                    continue;
                }
                line = turn_line(player, text);
            } else {
                line = turn_line(typed);
            }

            start_turn();
            if (!channel_.send_line(line)) {  // taken as the end of the engine's output
                end_run();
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
                const Event event = receive(message);
                if (event == Event::turn_end || event == Event::refused) break;  // no turn_end follows a refused line
                if (event == Event::failed) return;
            }
        }
    }

    // The next message: the next line that parses as a JSON object. Other lines are ignored. False
    // at the end of the engine's output, once an action still waiting for the rest of its copies
    // is shown, so that it comes before anything the client prints about the end.
    bool next(json& message) {
        std::string line;
        while (channel_.read_line(line)) {
            message = json::parse(line, nullptr, false);
            if (message.is_object()) return true;
        }
        end_run();
        return false;
    }

    // One message from the engine, as the session's kind says. A solo session shows each as stage
    // three does. A group session shows each message once: a message for every player from its
    // first player character's copy, an action once its run of copies has ended, a whisper at
    // once; any message ends a run of action copies it is not part of.
    Event receive(const json& message) {
        if (!group()) return show(message);
        const std::string type = text_field(message, "type");
        const auto viewer_field = message.find("viewer");
        // An error names no viewer; any other message with none is shown as in a solo session.
        if (type == "error" || viewer_field == message.end() || !viewer_field->is_string()) {
            end_run();
            return show(message);
        }
        const std::size_t viewer = player_index(viewer_field->get<std::string>());
        if (viewer == kNobody) {  // a viewer that is not one of the player characters
            end_run();
            return Event::other;
        }
        if (type == "action") {
            action_copy(message, viewer);
            return Event::other;
        }
        end_run();
        if (type == "whisper") {
            print_line("[Whisper for " + names_[viewer] + ": " + text_field(message, "text") + "]");
            return Event::other;
        }
        if (viewer == 0) show(message);
        // A turn is over once the last player character's copy of turn_end has arrived.
        return type == "turn_end" && viewer + 1 == players_.size() ? Event::turn_end : Event::other;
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

    // The group session's players, decided by the first `ready`.
    void decide(const json& ready) {
        decided_ = true;
        players_ = group_players(ready);
        names_ = names_of(players_);
    }

    bool group() const { return !players_.empty(); }

    std::size_t player_index(const std::string& id) const {
        for (std::size_t i = 0; i < players_.size(); ++i) {
            if (players_[i] == id) return i;
        }
        return kNobody;
    }

    // Whether a group session shows this copy of a message for every player: the first player
    // character's, or one that names no viewer.
    bool shown_copy(const json& message) const {
        const auto viewer = message.find("viewer");
        if (viewer == message.end() || !viewer->is_string()) return true;
        return player_index(viewer->get<std::string>()) == 0;
    }

    // A typed line in a group session: a player character's name or ID, a colon, then text that is
    // not blank. The name is what comes before the line's first colon, spaces and tabs trimmed;
    // the text is all after it, spaces and tabs taken from its start. A whole ID is matched before
    // a name, so that it can always be typed.
    bool spoken(const std::string& typed, std::string& player, std::string& text) const {
        const std::size_t colon = typed.find(':');
        if (colon == std::string::npos) return false;
        const std::string_view who = trimmed(std::string_view(typed).substr(0, colon));
        std::size_t speaker = kNobody;
        for (std::size_t i = 0; i < players_.size() && speaker == kNobody; ++i) {
            if (players_[i] == who) speaker = i;
        }
        for (std::size_t i = 0; i < names_.size() && speaker == kNobody; ++i) {
            if (names_[i] == who) speaker = i;
        }
        if (speaker == kNobody) return false;
        const std::size_t start = typed.find_first_not_of(" \t", colon + 1);
        if (start == std::string::npos) return false;  // nothing after the colon but spaces and tabs
        player = players_[speaker];
        text = typed.substr(start);
        return true;
    }

    // A copy of an action in a group session. Copies that arrive one straight after another, equal
    // in every field but `viewer`, whose viewers follow the order of the player characters with
    // none repeated, are one action, shown once its run ends: at a copy that is not part of it, at
    // the copy for the last player character, or at the end of the engine's output.
    void action_copy(const json& message, std::size_t viewer) {
        json action = message;
        action.erase("viewer");
        if (run_pending_ && (action != run_action_ || viewer <= run_viewers_.back())) end_run();
        if (!run_pending_) {
            run_pending_ = true;
            run_action_ = std::move(action);
            run_viewers_.clear();
        }
        run_viewers_.push_back(viewer);
        if (viewer + 1 == players_.size()) end_run();
    }

    // Shows the action of a run of copies, if one is waiting: its line as in a solo session, then
    // " (for <names>)" unless every player character was sent it.
    void end_run() {
        if (!run_pending_) return;
        run_pending_ = false;
        std::string line = action_line(run_action_);
        if (run_viewers_.size() < players_.size()) {
            std::vector<std::string> names;
            for (const std::size_t viewer : run_viewers_) names.push_back(names_[viewer]);
            line += " (for " + listed(names, " and ") + ")";
        }
        print_line(line);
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

    // A group session (BRIEF-S4-03); both lists are empty in a solo session.
    bool decided_ = false;              // the first `ready` has been read
    std::vector<std::string> players_;  // the player characters' IDs, in the experience's order
    std::vector<std::string> names_;    // their names, in the same order
    bool run_pending_ = false;          // a run of action copies is waiting to be shown
    json run_action_;                   // its action, without `viewer`
    std::vector<std::size_t> run_viewers_;  // the player characters its copies were for, in order
};

}  // namespace

int run_session(Channel& channel) {
    Session session(channel);
    return session.run();
}

}  // namespace client
