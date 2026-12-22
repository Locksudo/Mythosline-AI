// The front-end side of the engine's JSON-lines API (protocol.hpp). Every line the client prints
// is fixed by the brief's table "What the client shows"; BRIEF-S3-06 compares them exactly. A
// group session, one whose first `ready` lists two or more player characters, is played as a hot
// seat by the rules of BRIEF-S4-03: every player character at one terminal, each typed line naming
// its speaker, and each message shown once however many players it was sent to. A solo session is
// played exactly as in stage three.
//
// Protocol 3 (BRIEF-S6-15) adds a session's opening and closing, status lines, corrections, a
// rewritten turn and narration flags. Each line sent is answered by one message (design section
// 15): `bad_message`, or `turn_start`, `correction`, `turn_replaced`, `closing` or `opening`, one
// copy to each player. Two things answer no line: the opening turn played after ready, before any
// line is read, and a flag, sent after a turn's last turn_end. From BRIEF-S7-13 the engine says
// when either is coming, in ready's `opening` and turn_end's `flags`, so the client reads exactly
// what is due before each prompt and never waits on the clock. An engine older than stage seven
// says neither: its opening or its flag is then shown with the next line's answer, where it comes,
// and is not taken for that answer.
//
// From BRIEF-S7-13 a turn the model never answered may be put back (D-110), as turn_end's `put_back`
// says, and waits to be played again, in the save too, as ready's `waiting` says. The client says
// so, and `/retry` asks for it.
#include "protocol.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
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

// The name an ID is shown by: the part after its first dot, or the whole ID if that part is empty
// or it has no dot.
std::string short_name(const std::string& id) {
    const std::size_t dot = id.find('.');
    return dot == std::string::npos || dot + 1 == id.size() ? id : id.substr(dot + 1);
}

// Each player character's name, as the client shows it and a player types it: its short name, or
// the whole ID if another player character's ID gives the same short name.
std::vector<std::string> names_of(const std::vector<std::string>& ids) {
    std::vector<std::string> given;
    for (const std::string& id : ids) given.push_back(short_name(id));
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

// From protocol 3, `ready` and `turn_end` carry the viewer's own status lines (D-085).
struct StatusLine {
    std::string label;
    std::string text;
};

// The `status` of a ready or a turn_end: each item that is an object, its label and text read as
// any field is. Empty if there is none.
std::vector<StatusLine> status_of(const json& message) {
    std::vector<StatusLine> lines;
    const auto status = message.find("status");
    if (status == message.end() || !status->is_array()) return lines;
    for (const json& line : *status) {
        if (line.is_object()) lines.push_back(StatusLine{text_field(line, "label"), text_field(line, "text")});
    }
    return lines;
}

// "<label>: <text> | <label>: <text>".
std::string status_text(const std::vector<StatusLine>& lines) {
    std::string text;
    for (const StatusLine& line : lines) {
        if (!text.empty()) text += " | ";
        text += line.label + ": " + line.text;
    }
    return text;
}

// A flag's line, marked as for whoever runs the session (BRIEF-S6-15, choice 6); empty for a kind
// the client does not know.
std::string flag_line(const json& flag) {
    const std::string kind = text_field(flag, "kind");
    const char* what = nullptr;
    if (kind == "possible_leak") {
        what = "'s narration may reveal a secret: ";
    } else if (kind == "unrecorded") {
        what = "'s narration names what is recorded nowhere: ";
    } else {
        return std::string();
    }
    std::vector<std::string> words;
    const auto listed_words = flag.find("words");
    if (listed_words != flag.end() && listed_words->is_array()) {
        for (const json& word : *listed_words) {
            if (word.is_string()) words.push_back(word.get<std::string>());
        }
    }
    return "[For the host: turn " + std::to_string(integer_field(flag, "turn")) + what + listed(words, ", ") + "]";
}

// {"type":"close"}.
std::string close_line() {
    nlohmann::ordered_json close;
    close["type"] = "close";
    return written(close);
}

// {"type":"retry"}: play again the turn that was put back.
std::string retry_line() {
    nlohmann::ordered_json retry;
    retry["type"] = "retry";
    return written(retry);
}

// What a player may do about a turn that waits to be played again (BRIEF-S7-13, choice 3), in the
// words `mythosline play` uses.
const char* const kTurnPutBack = "[That turn was put back. Type /retry to play it again, or type another line.]";
const char* const kOpeningWaits =
    "[The session has not opened yet. Type /retry to play its opening again, or /quit to stop.]";
const char* const kClosingWaits =
    "[The session is still open. Type /retry to close it again, or /quit to stop.]";

// `text` on one line, each line break as a space, as `play` shows it: a line that another front-end
// sent may hold them.
std::string one_line(std::string text) {
    for (char& c : text) {
        if (c == '\n' || c == '\r') c = ' ';
    }
    return text;
}

// {"type":"correct","player":"<ID>","turn":<n>,"note":"<note>"}, in that order, the player only in
// a group session.
std::string correct_line(const std::string* player, std::int64_t turn, const std::string& note) {
    nlohmann::ordered_json correct;
    correct["type"] = "correct";
    if (player != nullptr) correct["player"] = *player;
    correct["turn"] = turn;
    correct["note"] = note;
    return written(correct);
}

// The command /correct, after any spaces and tabs: the word alone, or followed by a space or a tab,
// so that "/corrected" is a line of play; `rest` is set to what follows the word.
bool correct_command(std::string_view typed, std::string_view& rest) {
    constexpr std::string_view kCommand = "/correct";
    const std::string_view command = trimmed(typed);
    if (command.substr(0, kCommand.size()) != kCommand) return false;
    rest = command.substr(kCommand.size());
    return rest.empty() || rest.front() == ' ' || rest.front() == '\t';
}

// A correction's turn and note in `text` (BRIEF-S6-15, choice 4): the turn is the first word's
// number when that word is a whole number, digits alone, held at the largest 64-bit number; the
// note is the rest, spaces and tabs trimmed from both ends.
void correction_parts(std::string_view text, std::optional<std::int64_t>& turn, std::string& note) {
    text = trimmed(text);
    const std::size_t end = text.find_first_of(" \t");
    const std::string_view first = text.substr(0, end);
    turn.reset();
    if (!first.empty() && first.find_first_not_of("0123456789") == std::string_view::npos) {
        constexpr std::int64_t kMost = std::numeric_limits<std::int64_t>::max();
        std::int64_t n = 0;
        for (const char c : first) {
            const std::int64_t digit = c - '0';
            n = n > (kMost - digit) / 10 ? kMost : n * 10 + digit;
        }
        turn = n;
        text = end == std::string_view::npos ? std::string_view() : trimmed(text.substr(end));
    }
    note = std::string(text);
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
    // What began the turn being shown (BRIEF-S6-15).
    enum class Begun { line, opening, closing, replay };

    // 1. The engine's first message, read without prompting: true if it is `ready`. The first
    // `ready` decides whether the session is solo or a group; in a group, only a copy that a group
    // session shows (the first player character's, or one with no viewer) is the `ready` shown. Its
    // status lines, and the turn that waits, follow at once in a solo session, and in a group once
    // the last player character's copy has come, which from protocol 3 is read before the prompt.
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
                handle(message, type, kNobody, true, true);
                return false;
            }
            if (type != "ready") continue;  // anything else before `ready` is ignored
            if (!decided_) decide(message);
            if (group() && !shown_copy(message)) continue;
            show_ready(message);
            if (group()) {
                print_line("Players: " + listed(names_, ", ") + ". Begin each line with a name and a colon, such as \"" +
                           names_.front() + ": I look around.\"");
            }
            const std::size_t viewer = group() ? viewer_of(message) : 0;
            keep_status(message, viewer);
            if (!group() || viewer + 1 == players_.size()) {
                ready_over(message);
            } else {
                ready_due_ = viewer != kNobody && integer_field(message, "protocol") >= 3;
            }
            return true;
        }
    }

    // 2 and 3. The player's lines, each sent as a turn, a correction, a close or a retry and
    // followed by what answers it, until the session ends. What ready announces comes first.
    void play(bool& ended) {
        if (!read_due(ended)) return;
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
            std::string_view rest;
            if (command == "/retry") {
                line = retry_line();
            } else if (opening_waits_) {  // nothing else can be played or corrected before it
                print_line(kOpeningWaits);
                continue;
            } else if (command == "/close") {
                line = close_line();
            } else if (correct_command(typed, rest)) {
                if (!correction(rest, line)) continue;  // a mistake, printed: nothing is sent
            } else if (group()) {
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
            awaiting_ = true;
            if (!read_due(ended)) return;
        }
    }

    // Everything due before the next prompt, and nothing after it: the rest of ready's copies, the
    // opening it announced, the answer to the line sent, the whole of any turn begun, and the flags
    // its turn_end counted. False if the session is over: it failed or closed, or the engine's
    // output ended.
    bool read_due(bool& ended) {
        json message;
        while (!over_ && (ready_due_ || opening_due_ || awaiting_ || in_turn_ || flags_due_ > 0)) {
            if (!next(message)) {
                if (opening_due_ || awaiting_ || in_turn_) print_line("[The engine stopped in the middle of a turn.]");
                ended = true;
                return false;
            }
            receive(message);
        }
        return !over_;
    }

    // `/correct`, `rest` being what follows the word (BRIEF-S6-15, choice 4): true with `line` set
    // to the correct message, or false once a mistake is printed, when nothing is sent.
    bool correction(std::string_view rest, std::string& line) {
        std::string player;
        std::string text(rest);
        if (group() && !spoken(std::string(rest), player, text)) text.clear();
        std::optional<std::int64_t> turn;
        std::string note;
        correction_parts(text, turn, note);
        if (note.empty()) {
            print_line(group() ? "[Give a name, a colon and a note: /correct <name>: [turn] <note>]"
                               : "[Give a note: /correct [turn] <note>]");
            return false;
        }
        if (latest_turn_ < 1) {
            print_line("[No turn has been played yet.]");
            return false;
        }
        line = correct_line(group() ? &player : nullptr, turn ? *turn : latest_turn_, note);
        return true;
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

    // One message from the engine, as the session's kind says. A solo session takes each as its
    // only copy. A group session shows each message once: a message for every player from its
    // first player character's copy, an action once its run of copies has ended, a whisper at
    // once; any message ends a run of action copies it is not part of. What ends something (a
    // turn, a correction, a closing with no turn) ends it at the last player character's copy.
    void receive(const json& message) {
        const std::string type = text_field(message, "type");
        if (!group()) {
            handle(message, type, 0, true, true);
            return;
        }
        const auto viewer_field = message.find("viewer");
        // An error and a flag name no viewer; any other message with none is shown as in a solo
        // session.
        if (type == "error" || viewer_field == message.end() || !viewer_field->is_string()) {
            end_run();
            handle(message, type, kNobody, true, true);
            return;
        }
        const std::size_t viewer = player_index(viewer_field->get<std::string>());
        if (viewer == kNobody) {  // a viewer that is not one of the player characters
            end_run();
            return;
        }
        if (type == "action") {
            action_copy(message, viewer);
            return;
        }
        end_run();
        if (type == "whisper") {
            print_line("[Whisper for " + names_[viewer] + ": " + text_field(message, "text") + "]");
            return;
        }
        handle(message, type, viewer, viewer == 0, viewer + 1 == players_.size());
    }

    // One copy of a message, for `viewer` (0 in a solo session, kNobody for a copy that names none):
    // `first` if it is the copy shown, `last` if no other copy follows it. As the brief's table
    // says, and from protocol 3 as BRIEF-S6-15's choices say; `state`, `change` and types the
    // client does not know show nothing.
    void handle(const json& message, const std::string& type, std::size_t viewer, bool first, bool last) {
        if (type == "turn_end") {
            keep_status(message, viewer);
            if (first) show_turn_end(message);
            if (last) turn_over(message);
            return;
        }
        if (type == "ready") {  // after the first, which wait_for_ready shows
            keep_status(message, viewer);
            if (first) show_ready(message);
            if (last) ready_over(message);
            return;
        }
        if (type == "turn_start") {
            begin(Begun::line);
            return;
        }
        if (type == "opening") {
            if (first) begin_shown("[The session opens.]");
            begin(Begun::opening);
            return;
        }
        if (type == "closing") {
            if (first) begin_shown("[The session closes.]");
            const auto turn = message.find("turn");
            if (turn != message.end() && (turn->is_number_integer() || turn->is_number_unsigned())) {
                begin(Begun::closing);
            } else if (last) {  // no closing turn: the engine ends the session at once
                awaiting_ = false;
                over_ = true;
            }
            return;
        }
        if (type == "correction") {
            if (first) {
                print_line("[Turn " + std::to_string(integer_field(message, "turn")) + " is corrected by " +
                           name_of(text_field(message, "by")) +
                           ", and the correction is recorded: " + text_field(message, "note") + "]");
            }
            if (last) awaiting_ = false;
            return;
        }
        if (type == "turn_replaced") {
            if (first) {
                begin_shown("[Turn " + std::to_string(integer_field(message, "turn")) + " is played again, corrected by " +
                            name_of(text_field(message, "by")) + ": " + text_field(message, "note") + "]");
            }
            begin(Begun::replay);
            return;
        }
        if (type == "flag") {
            const std::string line = flag_line(message);
            if (first && !line.empty()) trailing_line(line);
            // One of a kind the client does not know shows nothing, but was counted too.
            if (flags_due_ > 0 && --flags_due_ == 0) say_put_back();
            return;
        }
        if (type == "error") {
            const std::string text = text_field(message, "text");
            if (text_field(message, "kind") == "bad_message") {
                print_line("[The engine refused a line: " + text + "]");
                awaiting_ = false;  // no turn_end follows a refused line
                in_turn_ = false;
                return;
            }
            print_line("[The session failed: " + text + "]");
            over_ = true;
            return;
        }
        if (!first) return;
        if (type == "text") {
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
            if (text_field(message, "kind") == "rewrite_failed" && in_turn_ && begun_ == Begun::replay) {
                rewrite_failed_ = true;
            }
        }
    }

    void show_ready(const json& message) {
        const char* verb = bool_field(message, "continued") ? "Continuing " : "Playing ";
        print_line(verb + text_field(message, "experience") + " (" + text_field(message, "scene") + ").");
        ready_ = true;
        opening_due_ = bool_field(message, "opening");
        latest_turn_ = integer_field(message, "turn");
        keep_digest(message);
    }

    // The last copy of a ready: every player's status lines, then the turn that was put back and
    // still waits, if there is one (BRIEF-S7-13, choice 3).
    void ready_over(const json& message) {
        ready_due_ = false;
        print_status();
        const auto waiting = message.find("waiting");
        if (waiting == message.end() || !waiting->is_object()) return;
        const std::string kind = text_field(*waiting, "kind");
        if (kind == "closing") {
            trailing_line(kClosingWaits);
        } else if (kind == "turn") {
            trailing_line("[" + (group() ? name_of(text_field(*waiting, "player")) + "'s" : std::string("Your")) +
                          " last line was never answered: \"" + one_line(text_field(*waiting, "text")) +
                          "\". Type /retry to play it again, or type another line.]");
        }
    }

    // The turn's narration, if no piece of it was shown, or if a rewrite failed, when it is the
    // original narration, which stands, and any text shown was the replay's, withdrawn. The blank
    // line that ends the turn waits for its status lines and any flags.
    void show_turn_end(const json& message) {
        end_line();
        const std::string narration = text_field(message, "narration");
        if ((!text_shown_ || rewrite_failed_) && !narration.empty()) {
            write(narration);
            end_line();
        }
        blank_pending_ = true;
        keep_turn(message);
        keep_digest(message);
        start_turn();
    }

    // A turn begins: by a line's turn_start, an opening, a closing with a turn, or turn_replaced.
    // Each answers the line sent, but an opening does so only if one was put back, when the only
    // line sent is a retry: the opening that follows ready answers none (BRIEF-S7-13, choice 5).
    void begin(Begun begun) {
        begun_ = begun;
        in_turn_ = true;
        opening_due_ = false;
        if (begun != Begun::opening || opening_waits_) awaiting_ = false;
    }

    // The bracketed line that begins an opening, a closing or a rewrite, shown before its turn.
    void begin_shown(const std::string& text) {
        start_turn();
        print_line(text);
    }

    // The last copy of a turn_end: every player's status lines, then the turn is over, but for the
    // flags it counts. A closing turn's end is the session's, unless it was put back, which leaves
    // the session open; an opening that was put back leaves it unopened (BRIEF-S7-13).
    void turn_over(const json& message) {
        print_status();
        const Begun begun = in_turn_ ? begun_ : Begun::line;
        const bool put_back = bool_field(message, "put_back");
        put_back_line_ = nullptr;
        if (begun == Begun::opening) {
            opening_waits_ = put_back;
            if (put_back) put_back_line_ = kOpeningWaits;
        } else {
            awaiting_ = false;  // a turn_end ends the line's turn, with or without a turn_start
            if (begun == Begun::closing && !put_back) over_ = true;
            if (put_back) put_back_line_ = begun == Begun::closing ? kClosingWaits : kTurnPutBack;
        }
        in_turn_ = false;
        begun_ = Begun::line;
        flags_due_ = integer_field(message, "flags");
        if (flags_due_ <= 0) say_put_back();
    }

    // What the player may do about the turn just ended, if it was put back, once its flags are shown.
    void say_put_back() {
        if (put_back_line_ != nullptr) trailing_line(put_back_line_);
        put_back_line_ = nullptr;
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
        rewrite_failed_ = false;
    }

    void keep_digest(const json& message) {
        digest_ = text_field(message, "digest");
        have_digest_ = true;
    }

    // The latest turn played, from every turn_end's `turn`, from protocol 3. A turn that was put back
    // gives its number up, so the one before it stays the latest.
    void keep_turn(const json& message) {
        const std::int64_t turn = integer_field(message, "turn");
        if (turn > 0 && !bool_field(message, "put_back")) latest_turn_ = turn;
    }

    // The status lines of a copy of ready or turn_end, for its viewer.
    void keep_status(const json& message, std::size_t viewer) {
        if (viewer < status_.size()) status_[viewer] = status_of(message);
    }

    // Each player's status lines that are not empty (BRIEF-S6-15, choice 2): solo
    // "[<label>: <text> | ...]"; in a group one line for each player, in the order of the player
    // characters, "[<name>: <label>: <text> | ...]". They belong to what came before them, so they
    // come before the blank line that ends a turn.
    void print_status() {
        for (std::size_t i = 0; i < status_.size(); ++i) {
            if (status_[i].empty()) continue;
            trailing_line("[" + (group() ? names_[i] + ": " : std::string()) + status_text(status_[i]) + "]");
        }
    }

    // The group session's players, decided by the first `ready`; a solo session has one set of
    // status lines.
    void decide(const json& ready) {
        decided_ = true;
        players_ = group_players(ready);
        names_ = names_of(players_);
        status_.assign(group() ? players_.size() : 1, {});
    }

    bool group() const { return !players_.empty(); }

    std::size_t player_index(const std::string& id) const {
        for (std::size_t i = 0; i < players_.size(); ++i) {
            if (players_[i] == id) return i;
        }
        return kNobody;
    }

    // The player character a copy names as its viewer, or kNobody.
    std::size_t viewer_of(const json& message) const {
        const auto viewer = message.find("viewer");
        return viewer != message.end() && viewer->is_string() ? player_index(viewer->get<std::string>()) : kNobody;
    }

    // The name a player is shown by in a correction: a group's name for one of its player
    // characters, or else the short name of the ID.
    std::string name_of(const std::string& id) const {
        const std::size_t i = player_index(id);
        return i != kNobody ? names_[i] : short_name(id);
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

    // Text on the screen. A blank line still waiting to end the turn before is written first.
    void write(std::string_view text) {
        if (text.empty()) return;
        if (blank_pending_) {
            blank_pending_ = false;
            raw("\n");
        }
        raw(text);
    }

    void raw(std::string_view text) {
        channel_.write(text);
        open_ = text.back() != '\n';
    }

    // Ends a line left open, by the prompt or by pieces of narration.
    void end_line() {
        if (open_) raw("\n");
    }

    // The player's Enter, echoed by the terminal, ended the prompt's line on the screen.
    void ended_by_player() { open_ = false; }

    // A line of its own.
    void print_line(const std::string& text) {
        end_line();
        write(text + "\n");
        bracketed_since_text_ = true;
    }

    // A line of its own that belongs to the turn just ended, a status line or a flag: written before
    // the blank line that ends the turn, if that is still waiting.
    void trailing_line(const std::string& text) {
        end_line();
        raw(text + "\n");
        bracketed_since_text_ = true;
    }

    Channel& channel_;
    bool open_ = false;  // text was written without a line end after it
    bool blank_pending_ = false;  // the blank line that ends a turn is still to be written
    bool ready_ = false;
    bool have_digest_ = false;  // a `ready` or `turn_end` was received
    std::string digest_;        // the last one's

    // The turn being shown.
    bool text_shown_ = false;           // a piece of narration was shown during it
    bool shown_since_discard_ = false;  // ... since its last discard
    bool bracketed_since_text_ = false; // a bracketed line was printed since the last piece
    std::int64_t last_reply_ = 0;       // the reply of the last piece shown
    bool rewrite_failed_ = false;       // a rewrite_failed notice came during it

    // Where the session stands (BRIEF-S6-15). The first five say what is due before the next prompt.
    bool ready_due_ = false;       // the last player character's copy of ready has not come
    bool opening_due_ = false;     // ready announced an opening, which has not begun
    bool awaiting_ = false;        // a line was sent and its answer has not all come
    bool in_turn_ = false;         // a turn has begun and its last turn_end has not come
    std::int64_t flags_due_ = 0;   // the flags that the last turn_end counted and that have not come
    Begun begun_ = Begun::line;    // what began the turn being shown
    bool over_ = false;            // the session failed, or closed: nothing more is sent
    bool opening_waits_ = false;   // the opening was put back: only a retry is sent until it is played
    const char* put_back_line_ = nullptr;  // said once the turn just put back has all been shown
    std::int64_t latest_turn_ = 0;  // the latest turn played, 0 if none
    std::vector<std::vector<StatusLine>> status_;  // each player's, from their last ready or turn_end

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
