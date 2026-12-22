// The session's display rules over a stand-in channel, with no process and no engine (test
// client_protocol). It stands for a terminal, where the player's Enter is echoed and has already
// ended the prompt's line, on both platforms (terminal_test.cpp runs the client itself on a POSIX
// terminal); it also checks that two replies stand one empty line apart when an action or a notice
// line came between them, with the brief's two line ends when nothing did, and that LineReader
// tells a line ended by '\n' from one the end of input cut off. All follow Kale's calls of
// 2026-11-25 on BRIEF-S3-02. The group sessions at a terminal follow BRIEF-S4-03: an action sent
// to one player is shown, marked, when the next message ends its run of copies, or when the
// engine's output ends; when a run ends, checked by what has been printed as each engine line is
// read; a `players` list that makes a session solo; a message with no viewer, or a viewer who is
// no player character; and a group turn's bytes that are not UTF-8. The session at protocol 3
// follows BRIEF-S7-13: what is read before each prompt, and what only after it. The expected outputs
// are written by hand from those rules. Exits 0 if every case passes.
#include "protocol.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "lines.hpp"

namespace {

struct Typed {
    std::string line;
    bool echoed;  // ended with Enter at a terminal the client writes to
};

class FakeChannel final : public client::Channel {
public:
    FakeChannel(const std::vector<std::string>& engine, const std::vector<Typed>& typed, bool end_echoed)
        : engine_(engine.begin(), engine.end()), typed_(typed.begin(), typed.end()), end_echoed_(end_echoed) {}

    bool read_line(std::string& line) override {
        if (engine_.empty()) return false;
        printed_before.push_back(output);
        line = engine_.front();
        engine_.pop_front();
        return true;
    }
    bool send_line(const std::string& line) override {
        sent.push_back(line);
        return true;
    }
    void close_input() override {}
    std::int64_t wait() override { return 0; }
    bool read_player_line(std::string& line, bool& echoed_end) override {
        if (typed_.empty()) {
            echoed_end = end_echoed_;
            return false;
        }
        line = typed_.front().line;
        echoed_end = typed_.front().echoed;
        typed_.pop_front();
        return true;
    }
    void write(std::string_view text) override { output.append(text); }

    std::string output;
    std::vector<std::string> sent;
    std::vector<std::string> printed_before;  // for each engine line read, what had been printed before it

private:
    std::deque<std::string> engine_;
    std::deque<Typed> typed_;
    bool end_echoed_;
};

const std::string kReady =
    R"({"type":"ready","protocol":1,"experience":"Test","scene":"scene.start","continued":false,)"
    R"("budget":{"used":0,"ceiling":null,"spent":false},"digest":"d1"})";
const std::string kAction =
    R"({"type":"action","name":"action.check","args":{},"result":{},"rolls":[{"sides":10,"tag":"normal","dice":[7]}]})";

std::string text(int reply, const std::string& piece) {
    return R"({"type":"text","reply":)" + std::to_string(reply) + R"(,"text":")" + piece + R"("})";
}

std::string turn_end(const std::string& narration) {
    return R"({"type":"turn_end","narration":")" + narration +
           R"(","budget":{"used":0,"ceiling":null,"spent":false},"digest":"d2"})";
}

std::string shown(const std::string& s) {
    std::string out;
    for (const char c : s) {
        if (c == '\n')
            out += "\\n";
        else
            out += c;
    }
    return out;
}

// A group session's message for one viewer (BRIEF-S4-03): its type, the viewer, then its other
// fields, as protocol 2 writes them.
std::string addressed(const std::string& type, const std::string& viewer, const std::string& fields) {
    return R"({"type":")" + type + R"(","viewer":")" + viewer + R"(",)" + fields + "}";
}

// One copy of a message for each of the two player characters, character.wren then character.ash.
std::vector<std::string> both(const std::string& type, const std::string& fields) {
    return {addressed(type, "character.wren", fields), addressed(type, "character.ash", fields)};
}

std::vector<std::string> joined(std::initializer_list<std::vector<std::string>> parts) {
    std::vector<std::string> lines;
    for (const std::vector<std::string>& part : parts) lines.insert(lines.end(), part.begin(), part.end());
    return lines;
}

int failures = 0;

// What the session must have printed by the time it reads the engine's line `line` (counting the
// engine's lines from 0).
struct Before {
    std::size_t line;
    std::string printed;
};

// The first of `before` that the session broke, or nullptr.
const Before* broken(const FakeChannel& channel, const std::vector<Before>& before) {
    for (const Before& b : before) {
        if (b.line >= channel.printed_before.size() || channel.printed_before[b.line] != b.printed) return &b;
    }
    return nullptr;
}

// `sent`, if given, is every line the session must send, in order; `before`, if given, says what
// must have been printed when each of some of the engine's lines is read.
void check(const char* name, const std::vector<std::string>& engine, const std::vector<Typed>& typed,
           bool end_echoed, const std::string& expected, const std::vector<std::string>* sent = nullptr,
           const std::vector<Before>* before = nullptr) {
    FakeChannel channel(engine, typed, end_echoed);
    const int code = client::run_session(channel);
    const Before* early = before != nullptr ? broken(channel, *before) : nullptr;
    if (channel.output != expected || code != 0) {
        ++failures;
        std::fprintf(stderr, "FAIL %s\n  expected: %s (exit 0)\n  got:      %s (exit %d)\n", name,
                     shown(expected).c_str(), shown(channel.output).c_str(), code);
    } else if (early != nullptr) {
        ++failures;
        std::fprintf(stderr, "FAIL %s\n  printed before engine line %s, expected: %s\n  got:      %s\n", name,
                     std::to_string(early->line).c_str(), shown(early->printed).c_str(),
                     early->line < channel.printed_before.size()
                         ? shown(channel.printed_before[early->line]).c_str()
                         : "(the line was never read)");
    } else if (sent != nullptr && channel.sent != *sent) {
        ++failures;
        std::fprintf(stderr, "FAIL %s\n  expected to send:", name);
        for (const std::string& line : *sent) std::fprintf(stderr, " %s", line.c_str());
        std::fprintf(stderr, "\n  sent:");
        for (const std::string& line : channel.sent) std::fprintf(stderr, " %s", line.c_str());
        std::fprintf(stderr, "\n");
    } else {
        std::printf("PASS %s\n", name);
    }
}

// LineReader::last_had_end over "I look.\r\nI wait.": true for the first line, false for the last,
// which the end of input cut off.
void check_line_ends() {
    const std::string bytes = "I look.\r\nI wait.";
    std::size_t at = 0;
    client::LineReader reader([&](char* buffer, std::size_t size) {
        const std::size_t n = std::min(size, bytes.size() - at);
        bytes.copy(buffer, n, at);
        at += n;
        return n;
    });
    std::string first;
    std::string last;
    std::string none;
    const bool got_first = reader.next(first);
    const bool first_ended = reader.last_had_end();
    const bool got_last = reader.next(last);
    const bool last_ended = reader.last_had_end();
    const bool got_none = reader.next(none);
    if (got_first && first == "I look." && first_ended && got_last && last == "I wait." && !last_ended && !got_none) {
        std::printf("PASS line reader: a line's end, and a last line with none\n");
    } else {
        ++failures;
        std::fprintf(stderr,
                     "FAIL line reader: a line's end, and a last line with none\n"
                     "  expected: 'I look.' ended, 'I wait.' not ended, then the end\n"
                     "  got:      '%s' %s, '%s' %s, then %s\n",
                     first.c_str(), first_ended ? "ended" : "not ended", last.c_str(),
                     last_ended ? "ended" : "not ended", got_none ? "another line" : "the end");
    }
}

}  // namespace

int main() {
    const std::string playing = "Playing Test (scene.start).\n";
    const std::vector<std::string> action_turn = {kReady, kAction, text(1, "The gate opens."),
                                                  turn_end("The gate opens.")};

    // Call 4: at a terminal, the echoed Enter has ended the prompt's line.
    check("terminal: an action after the typed line starts at once", action_turn, {{"I look.", true}}, false,
          playing + "> [action.check: normal 7]\nThe gate opens.\n\n> \nState digest: d2\n");
    check("terminal: narration printed at turn_end, and the digest after /quit",
          {kReady, turn_end("Nothing happens.")}, {{"I wait.", true}, {"/quit", true}}, false,
          playing + "> Nothing happens.\n\n> State digest: d2\n");
    check("terminal: pieces right after the typed line",
          {kReady, text(1, "The gate "), text(1, "opens."), turn_end("The gate opens.")}, {{"I look.", true}},
          false, playing + "> The gate opens.\n\n> \nState digest: d2\n");
    check("terminal: a Windows console's Ctrl+Z line, ended with Enter", {kReady}, {}, true,
          playing + "> State digest: d1\n");
    check("terminal: Ctrl+D at a POSIX terminal echoes no line end", {kReady}, {}, false,
          playing + "> \nState digest: d1\n");
    check("file or pipe: the prompt's line is still ended by the client", action_turn, {{"I look.", false}}, false,
          playing + "> \n[action.check: normal 7]\nThe gate opens.\n\n> \nState digest: d2\n");

    // Call 3: after a bracketed line between two replies, one line end, not the brief's two; with
    // nothing between, the brief's two, whatever the earlier reply's text ends in.
    check("replies: nothing between, the brief's blank line",
          {kReady, text(1, "A."), text(2, "B."), turn_end("A.\\n\\nB.")}, {{"go", false}}, false,
          playing + "> A.\n\nB.\n\n> \nState digest: d2\n");
    check("replies: an action between, still one empty line",
          {kReady, text(1, "A."), kAction, text(2, "B."), turn_end("A.\\n\\nB.")}, {{"go", false}}, false,
          playing + "> A.\n[action.check: normal 7]\n\nB.\n\n> \nState digest: d2\n");
    check("replies: a notice between, after a reply ending in a line feed, one empty line",
          {kReady, text(1, "A.\\n"), R"({"type":"notice","kind":"cut_short","text":"Cut short."})", text(2, "B."),
           turn_end("A.\\n\\n\\nB.")},
          {{"go", false}}, false, playing + "> A.\n[Cut short.]\n\nB.\n\n> \nState digest: d2\n");
    check("replies: a reply ending in two line feeds, nothing between, keeps the brief's two after them",
          {kReady, text(1, "A.\\n\\n"), text(2, "B."), turn_end("A.\\n\\n\\n\\nB.")}, {{"go", false}}, false,
          playing + "> A.\n\n\n\nB.\n\n> \nState digest: d2\n");
    check("replies: text of the same reply after the action, then the next reply: the brief's two",
          {kReady, text(1, "A."), kAction, text(1, "More."), text(2, "B."), turn_end("A.More.\\n\\nB.")},
          {{"go", false}}, false, playing + "> A.\n[action.check: normal 7]\nMore.\n\nB.\n\n> \nState digest: d2\n");
    check("replies: at a terminal, an action between",
          {kReady, text(1, "A."), kAction, text(2, "B."), turn_end("A.\\n\\nB.")}, {{"go", true}}, false,
          playing + "> A.\n[action.check: normal 7]\n\nB.\n\n> \nState digest: d2\n");

    // A group session (BRIEF-S4-03), at a terminal: the players character.wren and character.ash,
    // every copy in their order. An action whose only copy is for wren waits for the run's next
    // message, and is shown, marked, before the narration of turn_end; the turn is over only at
    // ash's copy of turn_end. Then a group session whose engine output ends on an action's copy
    // for wren alone: the action's line, marked, comes before the line that says so.
    const std::string group_ready_fields =
        R"("protocol":2,"experience":"Test","scene":"scene.start","continued":false,)"
        R"("players":["character.wren","character.ash"],"budget":{"used":0,"ceiling":null,"spent":false},"digest":"d1")";
    const std::string action_fields =
        R"("name":"action.check","args":{},"result":{},"rolls":[{"sides":10,"tag":"normal","dice":[7]}])";
    const std::string turn_end_fields =
        R"("narration":"The gate opens.","budget":{"used":0,"ceiling":null,"spent":false},"digest":"d2")";
    const std::string players_line =
        "Players: wren, ash. Begin each line with a name and a colon, such as \"wren: I look around.\"\n";
    const std::vector<std::string> wren_turn = {R"({"type":"turn","player":"character.wren","text":"I look."})"};
    check("group, terminal: an action for one player shown before turn_end's narration",
          joined({both("ready", group_ready_fields), both("turn_start", R"("player":"character.wren","text":"I look.")"),
                  {addressed("action", "character.wren", action_fields)}, both("turn_end", turn_end_fields)}),
          {{"wren: I look.", true}}, false,
          playing + players_line + "> [action.check: normal 7] (for wren)\nThe gate opens.\n\n> \nState digest: d2\n",
          &wren_turn);
    check("group, terminal: the output ends on an action for one player, shown before the stop",
          joined({both("ready", group_ready_fields), both("turn_start", R"("player":"character.wren","text":"I look.")"),
                  {addressed("action", "character.wren", action_fields)}}),
          {{"wren: I look.", true}}, false,
          playing + players_line +
              "> [action.check: normal 7] (for wren)\n[The engine stopped in the middle of a turn.]\nState digest: d1\n",
          &wren_turn);

    // When a run of action copies ends, by what the session has printed as it reads each of the
    // engine's lines (0 and 1 are the two copies of ready, 2 and 3 of turn_start, 4 the first
    // action copy). An action whose only copy is for wren is not shown when it is read, and is
    // shown when the change after it is read, though a change prints nothing: before the notice
    // after it is read. An action whose copies reach ash, the last player character, is shown once
    // ash's copy is read, before the next message is read.
    const std::string notice_fields = R"("kind":"cut_short","text":"Cut short.")";
    const std::string prompted = playing + players_line + "> ";
    const std::vector<Before> change_ends_run = {{5, prompted},
                                                 {6, prompted + "[action.check: normal 7] (for wren)\n"}};
    check("group, terminal: a change, which prints nothing, ends the run of an action for one player",
          joined({both("ready", group_ready_fields), both("turn_start", R"("player":"character.wren","text":"I look.")"),
                  {addressed("action", "character.wren", action_fields)},
                  {addressed("change", "character.wren", R"("entity":"character.wren","value":"hunger","to":2)")},
                  both("notice", notice_fields), both("turn_end", turn_end_fields)}),
          {{"wren: I look.", true}}, false,
          prompted + "[action.check: normal 7] (for wren)\n[Cut short.]\nThe gate opens.\n\n> \nState digest: d2\n",
          &wren_turn, &change_ends_run);
    const std::vector<Before> last_ends_run = {{5, prompted}, {6, prompted + "[action.check: normal 7]\n"}};
    check("group, terminal: the copy for the last player character ends an action's run",
          joined({both("ready", group_ready_fields), both("turn_start", R"("player":"character.wren","text":"I look.")"),
                  both("action", action_fields), both("notice", notice_fields), both("turn_end", turn_end_fields)}),
          {{"wren: I look.", true}}, false,
          prompted + "[action.check: normal 7]\n[Cut short.]\nThe gate opens.\n\n> \nState digest: d2\n", &wren_turn,
          &last_ends_run);

    // A first ready whose players are not two or more strings, none repeated, begins a solo
    // session: no Players line, and the typed line is sent with no player.
    const std::vector<std::string> solo_turn = {R"({"type":"turn","text":"I look."})"};
    const std::string solo_end =
        addressed("turn_end", "character.a",
                  R"("narration":"Nothing happens.","budget":{"used":0,"ceiling":null,"spent":false},"digest":"d2")");
    const auto solo_ready = [](const std::string& players) {
        return addressed("ready", "character.a",
                         R"("protocol":2,"experience":"Test","scene":"scene.start","continued":false,"players":)" +
                             players + R"(,"budget":{"used":0,"ceiling":null,"spent":false},"digest":"d1")");
    };
    check("solo, terminal: a players list with a repeated entry",
          {solo_ready(R"(["character.a","character.a"])"), solo_end}, {{"I look.", true}}, false,
          playing + "> Nothing happens.\n\n> \nState digest: d2\n", &solo_turn);
    check("solo, terminal: a players list with an entry that is not a string",
          {solo_ready(R"(["character.a",3])"), solo_end}, {{"I look.", true}}, false,
          playing + "> Nothing happens.\n\n> \nState digest: d2\n", &solo_turn);

    // In a group session, a message with no viewer is shown as in a solo session, and one whose
    // viewer is not a player character is not shown; a typed line's bytes that are not UTF-8 are
    // sent as U+FFFD.
    const std::vector<std::string> replaced_turn = {
        R"({"type":"turn","player":"character.wren","text":"I )" "\xef\xbf\xbd" R"(."})"};
    check("group, terminal: no viewer, a viewer who is no player character, and bytes that are not UTF-8",
          joined({both("ready", group_ready_fields),
                  both("turn_start", R"("player":"character.wren","text":"I )" "\xef\xbf\xbd" R"(.")"),
                  {R"({"type":"notice","kind":"cut_short","text":"No viewer."})",
                   addressed("notice", "character.marcus", R"("kind":"cut_short","text":"Marcus only.")")},
                  both("turn_end", turn_end_fields)}),
          {{"wren: I \xff.", true}}, false, prompted + "[No viewer.]\nThe gate opens.\n\n> \nState digest: d2\n",
          &replaced_turn);

    // Protocol 3 (BRIEF-S7-13, choice 6): before each prompt the client reads what is due and nothing
    // more. With no opening announced it prompts before it reads the state after ready; it reads the
    // flags turn_end counts before it prompts; and it prompts before it reads the state that follows
    // a turn put back. Engine lines, from 0: ready, state, turn_start, turn_end, two flags, turn_start,
    // notice, turn_end, state.
    const auto solo = [](const std::string& type, const std::string& fields) {
        return addressed(type, "character.a", fields);
    };
    const std::string ready_3 = R"("protocol":3,"experience":"Test","scene":"scene.start","continued":false,)"
                                R"("players":["character.a"],"digest":"d1","turn":0,)";
    const std::string flag = R"({"type":"flag","turn":1,"kind":"unrecorded","words":["Lucien"]})";
    const std::string flag_shown = "[For the host: turn 1's narration names what is recorded nowhere: Lucien]\n";
    const std::vector<Before> prompts = {
        {1, playing + "> "},
        {5, playing + "> Seen.\n" + flag_shown},
        {6, playing + "> Seen.\n" + flag_shown + flag_shown + "\n> "},
        {9, playing + "> Seen.\n" + flag_shown + flag_shown + "\n> [Timed out.]\n" +
                "[That turn was put back. Type /retry to play it again, or type another line.]\n\n> "}};
    check("solo, protocol 3: what is due is read before each prompt, and nothing more",
          {solo("ready", ready_3 + R"("opening":false,"waiting":null,"status":[])"), solo("state", R"("entities":{})"),
           solo("turn_start", R"("turn":1,"player":"character.a","text":"I look.")"),
           solo("turn_end", R"("turn":1,"narration":"Seen.","digest":"d2","put_back":false,"flags":2,"status":[])"),
           flag, flag, solo("turn_start", R"("turn":2,"player":"character.a","text":"I wait.")"),
           solo("notice", R"("kind":"model_unreachable","text":"Timed out.")"),
           solo("turn_end", R"("turn":2,"narration":"","digest":"d2","put_back":true,"flags":0,"status":[])"),
           solo("state", R"("entities":{})")},
          {{"I look.", true}, {"I wait.", true}, {"/quit", true}}, false,
          playing + "> Seen.\n" + flag_shown + flag_shown + "\n> [Timed out.]\n" +
              "[That turn was put back. Type /retry to play it again, or type another line.]\n\n> State digest: d2\n",
          nullptr, &prompts);

    // Call 4 at a POSIX terminal: the line read after its '\n' was echoed with its line end, and a
    // last line ended by Ctrl+D was not.
    check_line_ends();

    if (failures != 0) std::fprintf(stderr, "%d case(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
