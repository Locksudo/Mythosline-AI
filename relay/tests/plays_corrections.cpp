// relay_plays_corrections (BRIEF-S6-16, choice 7): protocol 3's corrections and the host's close,
// played through the relay over HTTP with the real engine. The two-player example's test case
// scenes/tests/corrections.toml is played on the local machine, with no other network and no API
// key, and what each seat receives is compared with what `mythosline serve --scripted` sends that viewer,
// less the digest.
//
//   relay_plays_corrections <engine> <mythosline-relay> <examples/v5_coterie> <scratch directory>
//
// 1. The test case's three turn lines, its two corrections and a close, as the relay builds them,
//    are sent to `mythosline serve --scripted` directly, and every message it sends is kept: those that
//    name a viewer, less `digest`, are what each seat must receive, and the rest are the narration
//    flags, which no seat may receive. The lines and notes are written out here, since this test
//    reads no TOML, and each is checked to be in the test case's file as it stands. `mythosline test`
//    gives the state digest.
// 2. The relay is started with --port 0, --log and its standard error in a file, on the same test
//    case; it prints two links, and both seats join.
// 3. Every refusal of the correct path: a key the relay did not make and a path with a '/' after it
//    (404, with an empty body); and from Ash's seat, each answered 400 with a `refused` message to
//    Ash alone and nothing written to the engine, a body that is not JSON, a JSON array, an object
//    with no note, one with no turn, one with a third member, a turn of 0, -1, 2.5, 2.0 and "2",
//    a note that is not a string, an empty note, a note of spaces and tabs, and a body of 4,001
//    bytes. (The refusal once the budget is spent is relay_close_and_flags' check 2: the example's
//    budget is never spent.)
// 4. The three turns, each posted from its player's seat once the previous turn has ended. Turn 3's
//    flag reaches the relay's standard error as one line, and no seat.
// 5. Wren corrects turn 2, Ash's, through her seat's correct path: the engine records it only, and
//    both seats receive `correction`. Wren corrects turn 3, her own and the latest: both receive
//    `turn_replaced`, the replay, its turn_end and a fresh state.
// 6. Ash corrects turn 9, which was never played: the relay passes it on and the engine refuses it,
//    and the refusal reaches Ash alone, so the queue is still paired with the engine's answers.
// 7. The host types /close at the relay's standard input, which is never ended: both seats receive
//    `closing` and `ended`, both streams close, and the relay exits with the engine's 0.
// 8. Each seat's messages, less `ended`, Ash's refusals and the engine's refusal of turn 9, are
//    exactly what `mythosline serve` sent that viewer less `digest`, and none is a flag; the relay's log
//    holds the lines sent, each naming its seat's character, then every line the engine sent, flags
//    included; the digest of its last turn_end is the one `mythosline test` prints.
#include <map>
#include <string>
#include <vector>

#include "support.hpp"

using namespace relay_test;
using nlohmann::json;

namespace {

const std::string kCase = "scenes/tests/corrections.toml";
const std::string kWren = "character.wren";
const std::string kAsh = "character.ash";

// The test case's lines, in the order it plays them.
struct Sent {
    std::string player;
    std::string text;  // a turn's line, or a correction's note
    int turn = 0;      // the turn a correction names; 0 for a turn
};
const std::vector<Sent> kSent = {
    {kWren, "I show Marcus the Prince's seal on my letter and ask to be let in.", 0},
    {kAsh, "I wait in the shadows by the bins and watch the street.", 0},
    {kWren, "I ask Marcus, quietly, who he is really waiting for tonight.", 0},
    {kWren, "Ash was under the lamp across the street, not by the bins.", 2},
    {kWren,
     "Marcus would never give up his secret to a stranger: that should have been exceptional, difficulty 5, and he "
     "names no one.",
     3},
};

std::string type_of(const json& message) {
    return message.is_object() ? message.value("type", std::string()) : std::string();
}

std::size_t count_type_of(const std::vector<json>& messages, const std::string& type) {
    std::size_t count = 0;
    for (const json& message : messages) count += type_of(message) == type ? 1 : 0;
    return count;
}

// The message the relay builds for `sent`: a turn, or a correction.
json message_for(const Sent& sent) {
    if (sent.turn == 0) return json{{"type", "turn"}, {"player", sent.player}, {"text", sent.text}};
    return json{{"type", "correct"}, {"player", sent.player}, {"turn", sent.turn}, {"note", sent.text}};
}

std::vector<json> messages_of(const Stream& stream, const std::string& what) {
    require(stream.problem().empty(), what + ": " + stream.problem());
    const std::vector<Event> events = stream.events();
    require_numbered(events, 1, what);
    std::vector<json> messages;
    for (const Event& event : events) messages.push_back(event.message);
    return messages;
}

void require_status(int status, int expected, const std::string& what) {
    require(status == expected, what + " was answered " + std::to_string(status) + ", expected " +
                                    std::to_string(expected));
}

// "flag: turn <n>: <kind>: <words joined by ", ">", as the relay writes a flag for the host.
std::string flag_line(const json& flag) {
    std::string line = "flag: turn " + flag["turn"].dump() + ": " + flag["kind"].get<std::string>() + ": ";
    bool first = true;
    for (const json& word : flag["words"]) {
        if (!first) line += ", ";
        line += word.get<std::string>();
        first = false;
    }
    return line + "\n";
}

}  // namespace

int main(int argc, char** argv) {
    start_test("relay_plays_corrections");
    require(argc == 5, "usage: relay_plays_corrections <engine> <mythosline-relay> <examples/v5_coterie> "
                       "<scratch directory>");
    forget_api_key();
    const std::string engine = argv[1];
    const std::string relay = argv[2];
    const std::string coterie = argv[3];
    const std::string work = argv[4];
    const std::string test_case = coterie + "/" + kCase;
    fresh_directory(work);

    // 1. The lines, the engine's own messages for them, and the state digest.
    const std::string toml = read_file(test_case);
    for (const Sent& sent : kSent) {
        const std::string written = sent.turn == 0 ? "player = \"" + sent.text + "\""
                                                   : "correct = { turn = " + std::to_string(sent.turn) +
                                                         ", note = \"" + sent.text + "\" }";
        require(toml.find(written) != std::string::npos, "step 1: " + kCase + " does not hold " + written);
    }
    const json close = json{{"type", "close"}};
    std::vector<std::string> served;
    {
        Child serve(engine, {"serve", coterie, "--scripted", test_case});
        for (const Sent& sent : kSent) require(serve.write(message_for(sent).dump() + "\n"), "cannot write to mythosline serve");
        require(serve.write(close.dump() + "\n"), "cannot write to mythosline serve");
        // After the close, the engine reads nothing more and exits by itself.
        require(serve.finish(60s, "mythosline serve") == 0, "mythosline serve --scripted did not exit with 0");
        served = serve.lines();
    }
    std::map<std::string, std::vector<json>> expected;
    std::vector<json> flags;
    for (const std::string& line : served) {
        const json message = json::parse(line);
        if (message.contains("viewer")) {
            expected[message["viewer"].get<std::string>()].push_back(without_digest(message));
        } else {
            require(type_of(message) == "flag", "mythosline serve sent a message with no viewer: " + line);
            flags.push_back(message);
        }
    }
    require(expected.size() == 2 && expected.count(kWren) == 1 && expected.count(kAsh) == 1,
            "mythosline serve did not address its messages to Wren and Ash alone");
    require(!flags.empty(), "mythosline serve sent no flag, so this test cannot show that no seat receives one");
    for (const char* type : {"correction", "turn_replaced", "closing"}) {
        require(count_type_of(expected[kWren], type) == 1,
                std::string("mythosline serve did not send Wren one ") + type + " message");
    }
    note("mythosline serve sent " + std::to_string(expected[kWren].size()) + " messages to Wren, " +
         std::to_string(expected[kAsh].size()) + " to Ash and " + std::to_string(flags.size()) + " flag(s)");

    std::string digest;
    {
        Child tested(engine, {"test", coterie});
        require(tested.finish(60s, "mythosline test") == 0, "mythosline test did not exit with 0");
        const std::string prefix = "PASS " + kCase + " (state ";
        for (const std::string& line : tested.lines()) {
            if (line.rfind(prefix, 0) == 0 && line.size() == prefix.size() + 17 && line.back() == ')') {
                digest = line.substr(prefix.size(), 16);
            }
        }
        require(!digest.empty(), "mythosline test printed no PASS line for " + kCase);
    }
    note("mythosline test: state " + digest);

    // 2. The relay, and both seats.
    const std::string log_path = work + "/relay.log";
    const std::string error_path = work + "/relay.err";
    Child relayed(relay, {"--port", "0", "--log", log_path, engine, coterie, "--scripted", test_case}, error_path);
    require(relayed.wait_lines(2, 30s), "the relay did not print two links within 30 s");
    const Link wren = parse_link(relayed.lines()[0], "the first link");
    const Link ash = parse_link(relayed.lines()[1], "the second link");
    require(wren.character == kWren && ash.character == kAsh,
            "the links are for " + wren.character + " and " + ash.character + ", expected Wren's then Ash's");
    const int port = wren.port;
    std::map<std::string, std::string> key_of{{kWren, wren.key}, {kAsh, ash.key}};
    Stream wren_stream(port, wren.key);
    Stream ash_stream(port, ash.key);
    wren_stream.require_open("step 2, Wren's stream");
    ash_stream.require_open("step 2, Ash's stream");
    require(wren_stream.wait_type("state", 1, 10s) && ash_stream.wait_type("state", 1, 10s),
            "step 2: a seat did not receive ready and state");
    note("step 2: the relay printed two links on port " + std::to_string(port) + ", and both seats joined");

    // 3. The correct path's refusals.
    {
        std::string unknown = "00112233445566778899aabbccddeeff";
        if (unknown == wren.key || unknown == ash.key) unknown = "ffeeddccbbaa99887766554433221100";
        auto client = request_client(port);
        const auto require_404 = [](const httplib::Result& result, const std::string& request) {
            require(result && result->status == 404,
                    "step 3: " + request + " was answered " + status_of(result) + ", expected 404");
            require(result->body.empty(), "step 3: " + request + " was answered with a body");
        };
        const std::string body = R"({"turn":1,"note":"Wrong."})";
        require_404(client->Post("/play/" + unknown + "/correct", body, "application/json"),
                    "POST /play/<wrong key>/correct");
        require_404(client->Post("/play/" + wren.key + "/correct/", body, "application/json"),
                    "POST /play/<Wren's key>/correct/");
    }
    const std::string unreadable = "The correction could not be read: give a turn number and a note.";
    const std::vector<std::pair<std::string, std::string>> refused = {
        {"turn 1, it rained", "not JSON"},
        {R"([1,"It rained."])", "a JSON array"},
        {R"({"turn":1})", "no note"},
        {R"({"note":"It rained."})", "no turn"},
        {R"({"turn":1,"note":"It rained.","player":"character.wren"})", "a third member"},
        {R"({"turn":0,"note":"It rained."})", "turn 0"},
        {R"({"turn":-1,"note":"It rained."})", "turn -1"},
        {R"({"turn":2.5,"note":"It rained."})", "turn 2.5"},
        {R"({"turn":2.0,"note":"It rained."})", "turn 2.0"},
        {R"({"turn":"2","note":"It rained."})", "turn \"2\""},
        {R"({"turn":1,"note":7})", "a note that is a number"},
        {R"({"turn":1,"note":""})", "an empty note"},
        {"{\"turn\":1,\"note\":\" \\t  \"}", "a note of spaces and a tab"},
    };
    for (const auto& [body, name] : refused) {
        require_status(post_correct(port, ash.key, body), 400, "step 3: a correction with " + name);
    }
    const std::string long_start = "{\"turn\":1,\"note\":\"";
    const std::string long_body = long_start + std::string(4001 - long_start.size() - 2, 'x') + "\"}";
    require(long_body.size() == 4001, "step 3: the long body is not 4,001 bytes");
    require_status(post_correct(port, ash.key, long_body), 400, "step 3: a correction of 4,001 bytes");
    require(ash_stream.wait_type("relay", refused.size() + 1, 10s), "step 3: the relay's refusals did not reach Ash");
    note("step 3: a wrong key and a path with a '/' after it answered 404; " + std::to_string(refused.size() + 1) +
         " corrections refused by the relay");

    // 4. The three turns, and turn 3's flag.
    std::size_t turn_ends = 0;
    for (std::size_t i = 0; i < 3; ++i) {
        require_status(post_line(port, key_of[kSent[i].player], kSent[i].text), 202,
                       "step 4: turn " + std::to_string(i + 1) + "'s line");
        ++turn_ends;
        require(wren_stream.wait_type("turn_end", turn_ends, 10s) && ash_stream.wait_type("turn_end", turn_ends, 10s),
                "step 4: turn " + std::to_string(i + 1) + "'s turn_end did not reach both seats");
    }
    for (const json& flag : flags) {
        require(wait_for_text(error_path, flag_line(flag), 1, 10s),
                "step 4: the relay's standard error does not hold " + flag_line(flag));
    }
    note("step 4: three turns played; the flag is on the relay's standard error");

    // 5. The corrections.
    require_status(post_correct(port, wren.key, json{{"turn", kSent[3].turn}, {"note", kSent[3].text}}.dump()), 202,
                   "step 5: Wren's correction of turn 2");
    require(wren_stream.wait_type("correction", 1, 10s) && ash_stream.wait_type("correction", 1, 10s),
            "step 5: the correction of turn 2 did not reach both seats");
    require_status(post_correct(port, wren.key, json{{"note", kSent[4].text}, {"turn", kSent[4].turn}}.dump()), 202,
                   "step 5: Wren's correction of turn 3");
    require(wren_stream.wait_type("state", 2, 10s) && ash_stream.wait_type("state", 2, 10s),
            "step 5: the rewrite of turn 3 did not end with a fresh state on both seats");
    note("step 5: turn 2's correction recorded only; turn 3 played again, with a fresh state");

    // 6. A correction the engine refuses.
    require_status(post_correct(port, ash.key, R"({"turn":9,"note":"That never happened."})"), 202,
                   "step 6: Ash's correction of turn 9");
    require(ash_stream.wait_type("error", 1, 10s), "step 6: the engine's refusal did not reach Ash");
    note("step 6: the engine's refusal of Ash's correction of turn 9 reached Ash");

    // 7. The host closes the session.
    require(relayed.write("/close\n"), "step 7: cannot type /close at the relay");
    require(wren_stream.wait_ended(10s) && ash_stream.wait_ended(10s),
            "step 7: a stream was still open 10 s after /close");
    const std::int64_t code = relayed.finish(30s, "the relay");
    require(code == 0, "step 7: the relay exited with " + std::to_string(code) + ", expected 0");
    require(relayed.lines().size() == 2, "step 7: the relay printed more than its two links on standard output");
    note("step 7: /close ended the session; both streams ended and the relay exited with 0");

    // 8. What each seat received.
    std::vector<json> wren_messages = messages_of(wren_stream, "step 8, Wren");
    std::vector<json> ash_messages = messages_of(ash_stream, "step 8, Ash");
    for (const auto* messages : {&wren_messages, &ash_messages}) {
        for (const json& message : *messages) {
            require(!message.contains("digest"), "step 8: a message sent by the relay holds a digest: " + message.dump());
            require(type_of(message) != "flag", "step 8: a seat received a flag: " + message.dump());
        }
    }
    const json ended = relay_message("ended", "The session is over.");
    require(!wren_messages.empty() && wren_messages.back() == ended, "step 8: Wren's last message is not `ended`");
    require(!ash_messages.empty() && ash_messages.back() == ended, "step 8: Ash's last message is not `ended`");
    wren_messages.pop_back();
    ash_messages.pop_back();

    // Ash's refusals by the relay came straight after his ready and state, and the engine's refusal of
    // his correction of turn 9 straight before the closing.
    const std::size_t refusals = refused.size() + 1;
    require(ash_messages.size() > 2 + refusals, "step 8: Ash received too few messages");
    for (std::size_t i = 0; i < refusals; ++i) {
        const std::string text = i < refused.size() ? unreadable : "The correction is longer than 4,000 bytes.";
        require(ash_messages[2 + i] == relay_message("refused", text),
                "step 8: Ash's message " + std::to_string(3 + i) + " is not the relay's refusal \"" + text + "\": " +
                    ash_messages[2 + i].dump());
    }
    ash_messages.erase(ash_messages.begin() + 2, ash_messages.begin() + 2 + static_cast<std::ptrdiff_t>(refusals));
    require(ash_messages.size() >= 2 && type_of(ash_messages[ash_messages.size() - 2]) == "error" &&
                ash_messages[ash_messages.size() - 2].value("kind", std::string()) == "bad_message",
            "step 8: the engine's refusal of turn 9's correction is not Ash's message before the closing");
    ash_messages.erase(ash_messages.end() - 2);
    for (const json& message : wren_messages) {
        require(type_of(message) != "relay" && type_of(message) != "error",
                "step 8: Wren received a refusal of Ash's: " + message.dump());
    }
    require_same_messages(wren_messages, expected[kWren], "step 8, Wren's messages against mythosline serve's");
    require_same_messages(ash_messages, expected[kAsh], "step 8, Ash's messages against mythosline serve's");
    note("step 8: Wren received " + std::to_string(wren_messages.size()) + " and Ash " +
         std::to_string(ash_messages.size()) + " of mythosline serve's messages, exactly, less the digest");

    // The log: the lines sent, and every line the engine sent, flags and digests included.
    std::vector<json> sent;
    std::vector<std::string> received;
    for (const std::string& line : split_lines(read_file(log_path))) {
        if (line.rfind("> ", 0) == 0) {
            sent.push_back(json::parse(line.substr(2)));
        } else {
            require(line.rfind("< ", 0) == 0, "step 8: a line of the log is neither sent nor received: " + line);
            received.push_back(line.substr(2));
        }
    }
    std::vector<json> sent_wanted;
    for (std::size_t i = 0; i < 5; ++i) sent_wanted.push_back(message_for(kSent[i]));
    sent_wanted.push_back(json{{"type", "correct"}, {"player", kAsh}, {"turn", 9}, {"note", "That never happened."}});
    sent_wanted.push_back(close);
    require(sent == sent_wanted, "step 8: the lines the log shows sent are not the test case's three turns, its two "
                                 "corrections, Ash's correction of turn 9 and the close");
    std::vector<std::string> engine_lines;
    std::string last_digest;
    for (const std::string& line : received) {
        const json message = json::parse(line);
        if (type_of(message) == "error" && message.value("kind", std::string()) == "bad_message") continue;
        if (type_of(message) == "turn_end") last_digest = message.value("digest", std::string());
        engine_lines.push_back(line);
    }
    require(engine_lines == served, "step 8: the lines the log received, less the refusal, are not mythosline serve's");
    require(last_digest == digest, "step 8: the log's last turn_end carries the digest " + last_digest + ", not " +
                                       digest + " as mythosline test prints");
    std::string flags_wanted;
    for (const json& flag : flags) flags_wanted += flag_line(flag);
    require(read_file(error_path) == flags_wanted,
            "step 8: the relay's standard error holds more than the flags:\n" + read_file(error_path));
    note("step 8: the log holds the seven lines sent and every line received; state " + last_digest);
    note("relay_plays_corrections: all checks passed");
    return 0;
}
