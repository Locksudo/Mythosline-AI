// relay_plays_put_back (BRIEF-S7-14, test 1): turns that were put back, asked for again through the relay
// over HTTP and by the host, with the real engine. The relay's own two-player experience
// experiences/night_ferry, whose test case scenes/tests/put_back.toml puts back its opening, a player's
// turn and its closing once each, is played on the local machine, with no other network and no API key.
//
//   relay_plays_put_back <engine> <mythosline-relay> <night_ferry> <scratch directory>
//
// 1. The test case's lines, as the relay builds them, are sent to `mythosline serve --scripted` directly:
//    what it sends each viewer, less turn_end's `digest` and `flags`, is what that seat must receive. The
//    line and the note are written out here, since this test reads no TOML, and each is checked to be in
//    the test case's file as it stands. Each of the three turns must be put back once, with the state's
//    digest as it was before it, and then be played with the same actions and dice. `mythosline test` gives
//    the state digest at the end.
// 2. The relay is started on the same test case, and both seats join. The opening is put back.
// 3. While it waits, Ada's line is refused by the engine, to Ada alone. Finn asks for it, and it is played.
// 4. With nothing waiting, Ada's retry is refused to Ada alone, and the host's to the relay's standard
//    error.
// 5. Finn's line is played and put back. Ada asks for it, with a body, which is ignored.
// 6. The host types /close, and the closing is put back: both streams stay open, and Ada's correction of
//    Finn's turn is taken and recorded. The host types /retry: the closing is played, both seats receive
//    `ended`, and the relay exits with the engine's 0.
// 7. Each seat's messages are exactly the expected ones, Ada's with her two refusals and no other's; the
//    relay's log holds the lines sent and every line the engine sent; and the digest of its last turn_end is
//    the one `mythosline test` prints.
#include <map>
#include <string>
#include <vector>

#include "support.hpp"

using namespace relay_test;
using nlohmann::json;

namespace {

const std::string kCase = "scenes/tests/put_back.toml";
const std::string kAda = "character.ada";
const std::string kFinn = "character.finn";
const std::string kLine = "I lean out over the rail to see what is following us.";
const std::string kNote = "Finn was at the stern, not the rail.";

std::vector<json> of_type(const std::vector<json>& messages, const std::string& type) {
    std::vector<json> found;
    for (const json& message : messages) {
        if (type_of(message) == type) found.push_back(message);
    }
    return found;
}

// Requires that the messages `mythosline serve` sent one viewer, digests included, hold three turns, each put
// back once and then played: numbered 1, 1, 2, 2, 3 and 3, the put-back ones leaving the digest as it was
// and followed by a fresh state, and each second try holding the same actions, dice and all, as the first.
void require_three_put_back(const std::vector<json>& messages) {
    std::vector<std::vector<json>> actions(1);  // of each turn, in order
    std::vector<json> ends;
    std::string digest;  // after the last turn that was played, or ready's
    for (std::size_t i = 0; i < messages.size(); ++i) {
        const json& message = messages[i];
        if (type_of(message) == "ready") digest = message["digest"].get<std::string>();
        if (type_of(message) == "action") actions.back().push_back(message);
        if (type_of(message) != "turn_end") continue;
        ends.push_back(message);
        actions.emplace_back();
        if (ends.size() % 2 == 1) {
            require(message["digest"] == digest, "step 1: a turn that was put back changed the state: " + message.dump());
            require(i + 1 < messages.size() && type_of(messages[i + 1]) == "state",
                    "step 1: no fresh state follows a turn that was put back");
        }
        digest = message["digest"].get<std::string>();
    }
    require(ends.size() == 6, "step 1: mythosline serve ended " + std::to_string(ends.size()) + " turns, expected 6");
    for (std::size_t i = 0; i < ends.size(); ++i) {
        require(ends[i]["turn"] == static_cast<int>(i / 2 + 1) && ends[i]["put_back"] == (i % 2 == 0),
                "step 1: turn_end " + std::to_string(i + 1) + " is not as expected: " + ends[i].dump());
        if (i % 2 == 1) {
            require(!actions[i].empty() && actions[i] == actions[i - 1],
                    "step 1: turn " + std::to_string(i / 2 + 1) + " did not have the same actions both times");
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    start_test("relay_plays_put_back");
    require(argc == 5, "usage: relay_plays_put_back <engine> <mythosline-relay> <night_ferry> <scratch directory>");
    forget_api_key();
    const std::string engine = argv[1];
    const std::string relay = argv[2];
    const std::string ferry = argv[3];
    const std::string work = argv[4];
    const std::string test_case = ferry + "/" + kCase;
    fresh_directory(work);

    // 1. The lines, the engine's own messages for them, and the state digest.
    const std::string toml = read_file(test_case);
    for (const std::string& written : {"player = \"" + kLine + "\"", "correct = { turn = 2, note = \"" + kNote + "\" }"}) {
        require(toml.find(written) != std::string::npos, "step 1: " + kCase + " does not hold " + written);
    }
    const json retry = {{"type", "retry"}};
    const json line = {{"type", "turn"}, {"player", kFinn}, {"text", kLine}};
    const json close = {{"type", "close"}};
    const json correct = {{"type", "correct"}, {"player", kAda}, {"turn", 2}, {"note", kNote}};
    std::vector<std::string> served;
    {
        Child serve(engine, {"serve", ferry, "--scripted", test_case});
        for (const json& message : {retry, line, retry, close, correct, retry}) {
            require(serve.write(message.dump() + "\n"), "cannot write to mythosline serve");
        }
        // Once the closing has been played, the engine reads nothing more and exits by itself.
        require(serve.finish(60s, "mythosline serve") == 0, "mythosline serve --scripted did not exit with 0");
        served = serve.lines();
    }
    std::map<std::string, std::vector<json>> sent_to;
    std::map<std::string, std::vector<json>> expected;
    for (const std::string& text : served) {
        const json message = json::parse(text);
        require(message.contains("viewer"), "step 1: mythosline serve sent a message with no viewer: " + text);
        const std::string viewer = message["viewer"].get<std::string>();
        sent_to[viewer].push_back(message);
        expected[viewer].push_back(as_a_seat_receives(message));
    }
    require(expected.size() == 2 && expected.count(kAda) == 1 && expected.count(kFinn) == 1,
            "step 1: mythosline serve did not address its messages to Ada and Finn alone");
    for (const std::string& viewer : {kAda, kFinn}) {
        require_three_put_back(sent_to[viewer]);
        for (const char* type : {"opening", "turn_start", "closing"}) {
            require(of_type(expected[viewer], type).size() == 2,
                    "step 1: mythosline serve did not send " + viewer + " two " + type + " messages");
        }
        require(of_type(expected[viewer], "correction").size() == 1,
                "step 1: mythosline serve did not send " + viewer + " one correction");
    }
    std::string digest;
    {
        Child tested(engine, {"test", ferry});
        require(tested.finish(60s, "mythosline test") == 0, "mythosline test did not exit with 0");
        const std::string prefix = "PASS " + kCase + " (state ";
        for (const std::string& printed : tested.lines()) {
            if (printed.rfind(prefix, 0) == 0) digest = printed.substr(prefix.size(), 16);
        }
        require(digest.size() == 16, "mythosline test printed no PASS line for " + kCase);
    }
    note("step 1: mythosline serve put three turns back and played each again; mythosline test: state " + digest);

    // 2. The relay, and both seats.
    const std::string log_path = work + "/relay.log";
    const std::string error_path = work + "/relay.err";
    Child relayed(relay, {"--port", "0", "--log", log_path, engine, ferry, "--scripted", test_case}, error_path);
    require(relayed.wait_lines(2, 30s), "the relay did not print two links within 30 s");
    const Link ada = parse_link(relayed.lines()[0], "the first link");
    const Link finn = parse_link(relayed.lines()[1], "the second link");
    require(ada.character == kAda && finn.character == kFinn,
            "the links are for " + ada.character + " and " + finn.character + ", expected Ada's then Finn's");
    const int port = ada.port;
    Stream ada_stream(port, ada.key);
    Stream finn_stream(port, finn.key);
    ada_stream.require_open("step 2, Ada's stream");
    finn_stream.require_open("step 2, Finn's stream");
    const auto wait_both = [&](const std::string& type, std::size_t count, const std::string& what) {
        require(ada_stream.wait_type(type, count, 10s) && finn_stream.wait_type(type, count, 10s),
                what + ": both seats did not receive " + std::to_string(count) + " " + type + " messages");
    };
    wait_both("state", 2, "step 2, the opening put back");
    note("step 2: both seats joined, and the opening was put back");

    // 3. The opening waits.
    require_status(post_line(port, ada.key, "I sit down by the lantern."), 202, "step 3: Ada's line");
    require(ada_stream.wait_type("error", 1, 10s), "step 3: the engine's refusal of Ada's line did not reach Ada");
    require_status(post_retry(port, finn.key), 202, "step 3: Finn's retry of the opening");
    wait_both("turn_end", 2, "step 3, the opening played again");
    note("step 3: Ada's line was refused while the opening waited, and Finn had the opening played again");

    // 4. Nothing waits.
    require_status(post_retry(port, ada.key), 202, "step 4: Ada's retry");
    require(ada_stream.wait_type("error", 2, 10s), "step 4: the engine's refusal of Ada's retry did not reach Ada");
    const std::string nothing_waits =
        R"({"type":"error","kind":"bad_message","text":"no turn is waiting to be played again"})";
    const std::string host_refused = "mythosline-relay: the engine refused the host's retry: " + nothing_waits + "\n";
    require(relayed.write("/retry\n"), "step 4: cannot type /retry at the relay");
    require(wait_for_text(error_path, host_refused, 1, 10s),
            "step 4: the engine's refusal of the host's retry did not reach the relay's standard error");
    note("step 4: with nothing waiting, Ada's retry was refused to her, and the host's on standard error");

    // 5. A player's turn.
    require_status(post_line(port, finn.key, kLine), 202, "step 5: Finn's line");
    wait_both("state", 3, "step 5, Finn's turn put back");
    require_status(post_retry(port, ada.key, "This body is ignored."), 202, "step 5: Ada's retry of Finn's turn");
    wait_both("turn_end", 4, "step 5, Finn's turn played again");
    note("step 5: Finn's turn was put back, and Ada had it played again");

    // 6. The closing.
    require(relayed.write("/close\n"), "step 6: cannot type /close at the relay");
    wait_both("state", 4, "step 6, the closing put back");
    require_status(post_correct(port, ada.key, json{{"turn", 2}, {"note", kNote}}.dump()), 202,
                   "step 6: Ada's correction after the closing was put back");
    wait_both("correction", 1, "step 6, Ada's correction");
    require(relayed.write("/retry\n"), "step 6: cannot type /retry at the relay");
    require(ada_stream.wait_ended(10s) && finn_stream.wait_ended(10s),
            "step 6: a stream was still open 10 s after the closing was asked for again");
    const std::int64_t code = relayed.finish(30s, "the relay");
    require(code == 0, "step 6: the relay exited with " + std::to_string(code) + ", expected 0");
    note("step 6: the closing was put back, the session went on, and the host's /retry closed it; exit code 0");

    // 7. What each seat received: Ada's two refusals, each straight after the last state or turn_end.
    const json ended = relay_message("ended", "The session is over.");
    const auto refusal = [](const std::string& text) {
        return json{{"type", "error"}, {"kind", "bad_message"}, {"text", text}};
    };
    std::vector<json> ada_wanted;
    std::size_t turns = 0;
    std::size_t states = 0;
    for (const json& message : expected[kAda]) {
        ada_wanted.push_back(message);
        if (type_of(message) == "state" && ++states == 2) {
            ada_wanted.push_back(refusal("the session's opening has not been played yet; send retry"));
        }
        if (type_of(message) == "turn_end" && ++turns == 2) ada_wanted.push_back(json::parse(nothing_waits));
    }
    ada_wanted.push_back(ended);
    std::vector<json> finn_wanted = expected[kFinn];
    finn_wanted.push_back(ended);
    require_same_messages(messages_of(ada_stream, "step 7, Ada"), ada_wanted, "step 7, Ada's messages");
    require_same_messages(messages_of(finn_stream, "step 7, Finn"), finn_wanted, "step 7, Finn's messages");

    std::vector<json> sent;
    for (const std::string& text : log_lines(log_path, "> ")) sent.push_back(json::parse(text));
    const json early = {{"type", "turn"}, {"player", kAda}, {"text", "I sit down by the lantern."}};
    require(sent == std::vector<json>{early, retry, retry, retry, line, retry, close, correct, retry},
            "step 7: the lines the log shows sent are not the nine sent");
    std::vector<std::string> received;
    std::string last_digest;
    for (const std::string& text : log_lines(log_path, "< ")) {
        const json message = json::parse(text);
        if (type_of(message) == "error") continue;  // the three refusals
        if (type_of(message) == "turn_end") last_digest = message.value("digest", std::string());
        received.push_back(text);
    }
    require(received == served, "step 7: the lines the log received, less the refusals, are not mythosline serve's");
    require(last_digest == digest, "step 7: the log's last turn_end carries the digest " + last_digest + ", not " +
                                       digest + " as mythosline test prints");
    require(read_file(error_path) == host_refused,
            "step 7: the relay's standard error holds more than the host's refusal:\n" + read_file(error_path));
    note("step 7: each seat received exactly what mythosline serve sent it, less digest and flags; state " + last_digest);
    note("relay_plays_put_back: all checks passed");
    return 0;
}
