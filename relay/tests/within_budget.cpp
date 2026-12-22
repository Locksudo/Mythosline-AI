// relay_within_budget (BRIEF-S5-06, test 4): the relay's footprint with eight players joined. The
// client's stand-in engine seats eight players and plays twenty turns, from a script this test
// writes, whose messages are as long as the two-player example's: each turn, every player is sent
// a turn_start, 24 pieces of narration, an action, a change and a turn_end, as long as that
// example's messages of each type on average, and each player's state is as long as its state.
// Sixteen streams are open, two per seat, and one line is posted per turn, from each seat in turn.
//
//   relay_within_budget <mythosline-relay> <stand-in engine> <scratch directory>
//
// It passes if every message reaches both streams of its seat, exactly and in order, and the
// relay, run with --stats, reports a peak resident memory under 50 MB (design section 3).
#include <string>
#include <vector>

#include "support.hpp"

using namespace relay_test;
using Json = nlohmann::ordered_json;  // the order of fields the engine writes, which the relay keeps

namespace {

constexpr std::size_t kSeats = 8;
constexpr std::size_t kTurns = 20;
constexpr std::size_t kPieces = 24;  // pieces of narration a turn
constexpr std::uint64_t kBudgetMb = 50;

std::string character(std::size_t seat) {
    return "character.player" + std::to_string(seat + 1);
}

// A phrase of about `size` bytes.
std::string words(std::size_t size, std::size_t seed) {
    static const char* const kWords[] = {"rain ", "lamp ", "gate ", "coat ", "stair ", "night ", "door ", "seal "};
    std::string text;
    for (std::size_t i = seed; text.size() < size; ++i) text += kWords[i % 8];
    return text;
}

struct Script {
    std::string text;                                // the stand-in's script
    std::vector<std::vector<std::string>> expected;  // per seat, each message as the relay sends it
    std::vector<std::string> lines;                  // per turn, the line posted
};

// One message from the engine to every seat, one copy each in the order of the players.
void to_everyone(Script& script, Json message, bool digest) {
    for (std::size_t seat = 0; seat < kSeats; ++seat) {
        Json copy;
        copy["type"] = message["type"];
        copy["viewer"] = character(seat);
        for (auto it = message.begin(); it != message.end(); ++it) {
            if (it.key() != "type") copy[it.key()] = it.value();
        }
        script.expected[seat].push_back(copy.dump());
        if (digest) copy["digest"] = "0123456789abcdef";
        script.text += "< " + copy.dump() + "\n";
    }
}

Script make_script() {
    Script script;
    script.expected.resize(kSeats);
    Json players = Json::array();
    for (std::size_t seat = 0; seat < kSeats; ++seat) players.push_back(character(seat));
    Json budget = {{"used", 0}, {"ceiling", nullptr}, {"spent", false}};
    script.text = "# Written by relay_within_budget: eight players, twenty turns.\n";

    Json ready;
    ready["type"] = "ready";
    ready["protocol"] = 2;
    ready["experience"] = "Relay within budget";
    ready["scene"] = "scene.gate";
    ready["continued"] = false;
    ready["players"] = players;
    ready["budget"] = budget;
    to_everyone(script, ready, true);

    // A state about as long as the two-player example's, about 2.5 KB.
    Json entities = Json::object();
    for (std::size_t i = 0; i < 12; ++i) {
        entities["trait.t" + std::to_string(i)] = {{"label", words(20, i)}, {"description", words(150, i)}};
    }
    Json state;
    state["type"] = "state";
    state["entities"] = entities;
    to_everyone(script, state, false);

    for (std::size_t turn = 0; turn < kTurns; ++turn) {
        const std::size_t speaker = turn % kSeats;
        const std::string line = "Turn " + std::to_string(turn + 1) + ": " + words(60, turn);
        script.lines.push_back(line);
        Json sent;
        sent["type"] = "turn";
        sent["player"] = character(speaker);
        sent["text"] = line;
        script.text += "> " + sent.dump() + "\n";

        Json start;
        start["type"] = "turn_start";
        start["player"] = character(speaker);
        start["text"] = line;
        to_everyone(script, start, false);
        std::string narration;
        for (std::size_t piece = 0; piece < kPieces; ++piece) {
            Json text;
            text["type"] = "text";
            text["reply"] = 1;
            text["text"] = words(10, piece);
            narration += text["text"].get<std::string>();
            to_everyone(script, text, false);
        }
        Json action;
        action["type"] = "action";
        action["name"] = "action.check";
        action["args"] = {{"character", character(speaker)}, {"pool", {"attribute.wits", "skill.awareness"}}, {"difficulty", 2}};
        action["result"] = {{"difficulty", 2}, {"hunger", {6, 4}}, {"normal", {7, 2, 9}}, {"passed", true}, {"successes", 3}};
        action["rolls"] = Json::array({{{"sides", 10}, {"tag", "normal"}, {"dice", {7, 2, 9}}},
                                       {{"sides", 10}, {"tag", "hunger"}, {"dice", {6, 4}}}});
        to_everyone(script, action, false);
        Json change;
        change["type"] = "change";
        change["entity"] = character(speaker);
        change["value"] = "willpower_superficial";
        change["to"] = static_cast<int>(turn % 5);
        to_everyone(script, change, false);
        Json end;
        end["type"] = "turn_end";
        end["narration"] = narration;
        end["budget"] = budget;
        to_everyone(script, end, true);
    }
    script.text += "eof\n";
    for (auto& messages : script.expected) {
        messages.push_back(Json{{"type", "relay"}, {"kind", "ended"}, {"text", "The session is over."}}.dump());
    }
    return script;
}

}  // namespace

int main(int argc, char** argv) {
    start_test("relay_within_budget");
    require(argc == 4, "usage: relay_within_budget <mythosline-relay> <stand-in engine> <scratch directory>");
    forget_api_key();
    const std::string relay_program = argv[1];
    const std::string fake = argv[2];
    const std::string work = argv[3];
    fresh_directory(work);

    const Script script = make_script();
    const std::string script_path = work + "/eight_players.txt";
    write_file(script_path, script.text);
    std::size_t bytes = 0;
    for (const std::string& message : script.expected[0]) bytes += message.size();
    note("each seat is sent " + std::to_string(script.expected[0].size()) + " messages, " + std::to_string(bytes / 1024) +
         " KB, about " + std::to_string(bytes / kTurns / 1024) + " KB a turn");

    const std::string error_file = work + "/relay.err";
    Child relay(relay_program, {"--port", "0", "--stats", fake, script_path}, error_file);
    require(relay.wait_lines(kSeats, 30s), "the relay did not print eight links within 30 s");
    std::vector<Link> links;
    for (const std::string& line : relay.lines()) links.push_back(parse_link(line, "a link"));
    for (std::size_t seat = 0; seat < kSeats; ++seat) {
        require(links[seat].character == character(seat), "link " + std::to_string(seat + 1) + " is for " +
                                                               links[seat].character);
    }
    const int port = links[0].port;

    std::vector<std::unique_ptr<Stream>> streams;
    for (std::size_t seat = 0; seat < kSeats; ++seat) {
        for (int copy = 0; copy < 2; ++copy) streams.push_back(std::make_unique<Stream>(port, links[seat].key));
    }
    for (std::size_t i = 0; i < streams.size(); ++i) {
        streams[i]->require_open("stream " + std::to_string(i + 1));
        require(streams[i]->wait_type("state", 1, 10s), "stream " + std::to_string(i + 1) + " received no state");
    }
    note("16 streams open, two per seat");

    for (std::size_t turn = 0; turn < kTurns; ++turn) {
        const std::size_t seat = turn % kSeats;
        const int status = post_line(port, links[seat].key, script.lines[turn]);
        require(status == 202, "turn " + std::to_string(turn + 1) + "'s line was answered " + std::to_string(status));
        for (std::size_t i = 0; i < streams.size(); ++i) {
            require(streams[i]->wait_type("turn_end", turn + 1, 10s),
                    "turn " + std::to_string(turn + 1) + "'s turn_end did not reach stream " + std::to_string(i + 1));
        }
    }
    note("20 turns played");

    relay.close_input();
    for (std::size_t i = 0; i < streams.size(); ++i) {
        require(streams[i]->wait_ended(10s), "stream " + std::to_string(i + 1) + " was still open after the end");
    }
    const std::int64_t code = relay.finish(30s, "the relay");
    require(code == 0, "the relay exited with " + std::to_string(code) + ", expected 0");

    for (std::size_t i = 0; i < streams.size(); ++i) {
        const std::string what = "stream " + std::to_string(i + 1) + " (" + character(i / 2) + ")";
        require(streams[i]->problem().empty(), what + ": " + streams[i]->problem());
        const std::vector<Event> events = streams[i]->events();
        const std::vector<std::string>& expected = script.expected[i / 2];
        require(events.size() == expected.size(), what + ": " + std::to_string(events.size()) +
                                                      " messages received, expected " + std::to_string(expected.size()));
        for (std::size_t n = 0; n < events.size(); ++n) {
            require(events[n].id == n + 1, what + ": message " + std::to_string(n + 1) + " is numbered " +
                                               std::to_string(events[n].id));
            require(events[n].data == expected[n], what + ": message " + std::to_string(n + 1) + " differs\n  expected: " +
                                                       expected[n] + "\n  received: " + events[n].data);
        }
    }
    note("every message reached both streams of its seat, exactly and in order");

    std::uint64_t peak = 0;
    bool found = false;
    const std::string prefix = "relay peak memory: ";
    for (const std::string& line : split_lines(read_file(error_file))) {
        if (line.rfind(prefix, 0) == 0 && line.size() > prefix.size() + 3 && line.compare(line.size() - 3, 3, " MB") == 0) {
            peak = std::stoull(line.substr(prefix.size(), line.size() - prefix.size() - 3));
            found = true;
        }
    }
    require(found, "the relay's standard error has no 'relay peak memory: <n> MB' line:\n" + read_file(error_file));
    note("relay peak memory: " + std::to_string(peak) + " MB, with eight players joined (budget: under 50 MB)");
    require(peak > 0 && peak < kBudgetMb, "the relay's peak memory is " + std::to_string(peak) + " MB, not under 50 MB");
    note("relay_within_budget: all checks passed");
    return 0;
}
