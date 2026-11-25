// The session's display rules over a stand-in channel, with no process and no engine (test
// client_protocol). It stands for a terminal, where the player's Enter is echoed and has already
// ended the prompt's line, on both platforms (terminal_test.cpp runs the client itself on a POSIX
// terminal); it also checks that two replies stand one empty line apart when an action or a notice
// line came between them, with the brief's two line ends when nothing did, and that LineReader
// tells a line ended by '\n' from one the end of input cut off. All follow Kale's calls of
// 2026-11-25 on BRIEF-S3-02. The expected outputs are written by hand from those rules. Exits 0
// if every case passes.
#include "protocol.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <deque>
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

int failures = 0;

void check(const char* name, const std::vector<std::string>& engine, const std::vector<Typed>& typed,
           bool end_echoed, const std::string& expected) {
    FakeChannel channel(engine, typed, end_echoed);
    const int code = client::run_session(channel);
    if (channel.output != expected || code != 0) {
        ++failures;
        std::fprintf(stderr, "FAIL %s\n  expected: %s (exit 0)\n  got:      %s (exit %d)\n", name,
                     shown(expected).c_str(), shown(channel.output).c_str(), code);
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

    // Call 4 at a POSIX terminal: the line read after its '\n' was echoed with its line end, and a
    // last line ended by Ctrl+D was not.
    check_line_ends();

    if (failures != 0) std::fprintf(stderr, "%d case(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
