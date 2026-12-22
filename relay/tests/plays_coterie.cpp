// relay_plays_coterie (BRIEF-S5-06, test 2): stage five's "done when" for the relay. The
// two-player example's scripted test case, scenes/tests/coterie.toml, is played through the relay
// over HTTP on the local machine, with no other network and no API key, and what each seat receives
// is compared with what `mythosline serve --scripted` sends that viewer, less the digest.
//
//   relay_plays_coterie <engine> <mythosline-relay> <acceptance_player_lines> <examples/v5_coterie>
//                       <page.html beside the relay> <scratch directory>
//
// 1. The four turn lines that acceptance_player_lines --turns writes for the test case are sent to
//    `mythosline serve --scripted` directly, and every message it sends is kept, grouped by viewer:
//    these, less `digest`, are what each seat must receive. `mythosline test` gives the state digest.
// 2. The relay is started with --port 0 and --log on the same test case; it prints two links.
// 3. Wren's seat joins at once; Ash's does not yet.
// 4. A key the relay did not make gets 404 and an empty body on each of the three paths, as does a
//    right key's path with a '/' after it; each seat's page is exactly the page.html the build put
//    beside the relay.
// 5. Ash posts an empty line and one of 4,001 bytes (400 each); Wren posts a line of spaces, which
//    the relay passes on and the engine refuses.
// 6. The four lines are posted, each from its player's seat, each once the previous turn's
//    turn_end has reached Wren's stream.
// 7. After the second turn_end, Wren's stream is closed. The third line is posted while it is
//    closed, and Ash joins, with no Last-Event-ID, once the third turn has ended: he receives
//    everything from his first message. Wren's stream is then opened again with Last-Event-ID set
//    to the last number it received, and receives the third turn, which it missed, and the rest,
//    with no message twice.
// 8. Once the fourth turn_end has reached both seats, the relay's standard input is ended: both
//    open streams receive `ended` and close, and the relay exits with code 0.
// 9. Each seat's messages, less `ended` and its own refusals, are exactly what `mythosline serve` sent
//    that viewer less `digest`; no message holds a digest; the relay's log holds the lines sent,
//    each naming its seat's character, and every line the engine sent, and its last turn_end
//    carries the digest `mythosline test` printed.
#include <map>
#include <string>
#include <vector>

#include "support.hpp"

using namespace relay_test;
using nlohmann::json;

namespace {

const std::string kCase = "scenes/tests/coterie.toml";
const std::string kWren = "character.wren";
const std::string kAsh = "character.ash";

std::string type_of(const json& message) {
    return message.is_object() ? message.value("type", std::string()) : std::string();
}

std::vector<json> messages_of(const std::vector<Event>& events) {
    std::vector<json> messages;
    for (const Event& event : events) messages.push_back(event.message);
    return messages;
}

}  // namespace

int main(int argc, char** argv) {
    start_test("relay_plays_coterie");
    require(argc == 7, "usage: relay_plays_coterie <engine> <mythosline-relay> <acceptance_player_lines> "
                       "<examples/v5_coterie> <page.html> <scratch directory>");
    forget_api_key();
    const std::string engine = argv[1];
    const std::string relay = argv[2];
    const std::string player_lines = argv[3];
    const std::string coterie = argv[4];
    const std::string page_path = argv[5];
    const std::string work = argv[6];
    const std::string test_case = coterie + "/" + kCase;
    fresh_directory(work);

    // 1. The turn lines, the engine's own messages for them, and the state digest.
    const std::string turns_file = work + "/turns.jsonl";
    {
        Child helper(player_lines, {coterie, test_case, turns_file, "--turns"});
        require(helper.finish(60s, "acceptance_player_lines") == 0, "acceptance_player_lines --turns failed");
    }
    const std::vector<std::string> turn_lines = split_lines(read_file(turns_file));
    require(turn_lines.size() == 4, "acceptance_player_lines wrote " + std::to_string(turn_lines.size()) +
                                        " turns, expected 4");
    std::vector<json> turns;
    for (const std::string& line : turn_lines) turns.push_back(json::parse(line));

    std::vector<std::string> served;
    {
        Child serve(engine, {"serve", coterie, "--scripted", test_case});
        for (const std::string& line : turn_lines) require(serve.write(line + "\n"), "cannot write to mythosline serve");
        serve.close_input();
        require(serve.finish(60s, "mythosline serve") == 0, "mythosline serve --scripted did not exit with 0");
        served = serve.lines();
    }
    std::map<std::string, std::vector<json>> expected;
    for (const std::string& line : served) {
        const json message = json::parse(line);
        require(message.contains("viewer"), "mythosline serve sent a message with no viewer: " + line);
        expected[message["viewer"].get<std::string>()].push_back(without_digest(message));
    }
    require(expected.size() == 2 && expected.count(kWren) == 1 && expected.count(kAsh) == 1,
            "mythosline serve did not address its messages to Wren and Ash alone");
    note("mythosline serve sent " + std::to_string(expected[kWren].size()) + " messages to Wren and " +
         std::to_string(expected[kAsh].size()) + " to Ash");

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

    // 2. The relay.
    const std::string log_path = work + "/relay.log";
    Child relayed(relay, {"--port", "0", "--log", log_path, engine, coterie, "--scripted", test_case});
    require(relayed.wait_lines(2, 30s), "the relay did not print two links within 30 s");
    const Link wren = parse_link(relayed.lines()[0], "the first link");
    const Link ash = parse_link(relayed.lines()[1], "the second link");
    require(wren.character == kWren && ash.character == kAsh,
            "the links are for " + wren.character + " and " + ash.character + ", expected Wren's then Ash's");
    require(wren.port == ash.port, "the two links name different ports");
    require(wren.key != ash.key, "the two seats have the same key");
    const int port = wren.port;
    std::map<std::string, std::string> key_of{{kWren, wren.key}, {kAsh, ash.key}};
    note("step 2: the relay printed two links on port " + std::to_string(port));

    // 3. Wren joins at once.
    auto wren_first = std::make_unique<Stream>(port, wren.key);
    wren_first->require_open("step 3, Wren's stream");
    require(wren_first->wait_type("state", 1, 10s), "step 3: Wren's stream did not receive ready and state");
    require(wren_first->header("Cache-Control") == "no-store", "step 3: the stream has no Cache-Control: no-store");
    require(wren_first->header("Referrer-Policy") == "no-referrer",
            "step 3: the stream has no Referrer-Policy: no-referrer");
    require(wren_first->header("X-Accel-Buffering") == "no", "step 3: the stream has no X-Accel-Buffering: no");
    note("step 3: Wren joined");

    // 4. A wrong key, and the page.
    {
        std::string unknown = "00112233445566778899aabbccddeeff";
        if (unknown == wren.key || unknown == ash.key) unknown = "ffeeddccbbaa99887766554433221100";
        auto client = request_client(port);
        const auto require_404 = [](const httplib::Result& result, const std::string& request) {
            require(result && result->status == 404,
                    "step 4: " + request + " was answered " + status_of(result) + ", expected 404");
            require(result->body.empty(), "step 4: " + request + " was answered with a body");
            require(result->get_header_value("Cache-Control") == "no-store",
                    "step 4: " + request + "'s answer has no Cache-Control: no-store");
        };
        require_404(client->Get("/play/" + unknown), "GET /play/<wrong key>");
        require_404(client->Get("/play/" + unknown + "/events"), "GET /play/<wrong key>/events");
        require_404(client->Post("/play/" + unknown + "/line", "I walk in.", "text/plain; charset=utf-8"),
                    "POST /play/<wrong key>/line");
        // cpp-httplib's routes also match a path with a '/' after it; the relay answers only the three.
        require_404(client->Get("/play/" + wren.key + "/"), "GET /play/<Wren's key>/");
        require_404(client->Get("/play/" + wren.key + "/events/"), "GET /play/<Wren's key>/events/");
        const std::string page = read_file(page_path);
        for (const Link* link : {&wren, &ash}) {
            const auto result = client->Get("/play/" + link->key);
            require(result && result->status == 200,
                    "step 4: " + link->character + "'s page was answered " + status_of(result));
            require(result->body == page, "step 4: " + link->character + "'s page is not the page.html beside the relay");
            require(result->get_header_value("Content-Type") == "text/html; charset=utf-8",
                    "step 4: the page's Content-Type is " + result->get_header_value("Content-Type"));
            require(result->get_header_value("Referrer-Policy") == "no-referrer",
                    "step 4: the page has no Referrer-Policy: no-referrer");
        }
    }
    note("step 4: a wrong key, and a path with a '/' after it, answered 404; each seat's page is page.html");

    // 5. Lines refused by the relay, and one refused by the engine.
    require(post_line(port, ash.key, "") == 400, "step 5: Ash's empty line was not answered 400");
    require(post_line(port, ash.key, std::string(4001, 'x')) == 400,
            "step 5: Ash's line of 4,001 bytes was not answered 400");
    require(post_line(port, wren.key, "   ") == 202, "step 5: Wren's line of spaces was not answered 202");
    require(wren_first->wait_type("error", 1, 10s), "step 5: the engine's refusal did not reach Wren's stream");
    note("step 5: two lines refused by the relay, one by the engine");

    // 6 and 7. The four turns.
    const auto post_turn = [&](std::size_t i) {
        const std::string player = turns[i]["player"].get<std::string>();
        require(key_of.count(player) == 1, "turn " + std::to_string(i + 1) + " is by " + player + ", who has no seat");
        const int status = post_line(port, key_of[player], turns[i]["text"].get<std::string>());
        require(status == 202, "step 6: turn " + std::to_string(i + 1) + "'s line was answered " +
                                   std::to_string(status) + ", not 202");
    };
    post_turn(0);
    require(wren_first->wait_type("turn_end", 1, 10s), "step 6: turn 1's turn_end did not reach Wren");
    post_turn(1);
    require(wren_first->wait_type("turn_end", 2, 10s), "step 6: turn 2's turn_end did not reach Wren");
    note("step 6: turns 1 and 2 played");

    const std::vector<Event> wren_before = wren_first->events();
    wren_first->close();
    const std::uint64_t last_id = wren_before.back().id;
    post_turn(2);
    auto ash_stream = std::make_unique<Stream>(port, ash.key);
    ash_stream->require_open("step 7, Ash's stream");
    require(ash_stream->wait_type("turn_end", 3, 10s), "step 7: Ash did not receive three turn_end messages");
    auto wren_again = std::make_unique<Stream>(port, wren.key, std::to_string(last_id));
    wren_again->require_open("step 7, Wren's stream opened again");
    require(wren_again->wait_type("turn_end", 1, 10s), "step 7: Wren's stream, opened again, did not receive turn 3");
    note("step 7: Wren left after message " + std::to_string(last_id) + " and came back; Ash joined after turn 3");
    post_turn(3);
    require(wren_again->wait_type("turn_end", 2, 10s), "step 7: turn 4's turn_end did not reach Wren");
    require(ash_stream->wait_type("turn_end", 4, 10s), "step 7: turn 4's turn_end did not reach Ash");

    // 8. The host ends the session.
    relayed.close_input();
    require(wren_again->wait_ended(10s), "step 8: Wren's stream was still open 10 s after the session ended");
    require(ash_stream->wait_ended(10s), "step 8: Ash's stream was still open 10 s after the session ended");
    const std::int64_t code = relayed.finish(30s, "the relay");
    require(code == 0, "step 8: the relay exited with " + std::to_string(code) + ", expected 0");
    require(relayed.lines().size() == 2, "step 8: the relay printed more than its two links on standard output");
    note("step 8: both streams ended and the relay exited with 0");

    // 9. What each seat received.
    for (const auto* stream : {wren_again.get(), ash_stream.get()}) {
        require(stream->problem().empty(), "step 9: " + stream->problem());
    }
    std::vector<Event> wren_events = wren_before;
    const std::vector<Event> wren_after = wren_again->events();
    wren_events.insert(wren_events.end(), wren_after.begin(), wren_after.end());
    const std::vector<Event> ash_events = ash_stream->events();
    require_numbered(wren_events, 1, "step 9, Wren");
    require(!wren_after.empty() && wren_after.front().id == last_id + 1,
            "step 9: Wren's stream opened again did not carry on from message " + std::to_string(last_id + 1));
    require_numbered(ash_events, 1, "step 9, Ash");

    std::vector<json> wren_messages = messages_of(wren_events);
    std::vector<json> ash_messages = messages_of(ash_events);
    for (const auto& messages : {wren_messages, ash_messages}) {
        for (const json& message : messages) {
            require(!message.contains("digest"), "step 9: a message sent by the relay holds a digest: " + message.dump());
        }
    }
    const json ended = relay_message("ended", "The session is over.");
    require(!wren_messages.empty() && wren_messages.back() == ended, "step 9: Wren's last message is not `ended`");
    require(!ash_messages.empty() && ash_messages.back() == ended, "step 9: Ash's last message is not `ended`");
    wren_messages.pop_back();
    ash_messages.pop_back();

    // Wren's one refusal, the engine's, came straight after her ready and state; Ash's two, the
    // relay's, straight after his.
    require(wren_messages.size() > 2 && type_of(wren_messages[2]) == "error" &&
                wren_messages[2].value("kind", std::string()) == "bad_message",
            "step 9: Wren's third message is not the engine's bad_message");
    wren_messages.erase(wren_messages.begin() + 2);
    require(ash_messages.size() > 3 && ash_messages[2] == relay_message("refused", "The line is empty.") &&
                ash_messages[3] == relay_message("refused", "The line is longer than 4,000 bytes."),
            "step 9: Ash's third and fourth messages are not the relay's two refusals");
    ash_messages.erase(ash_messages.begin() + 2, ash_messages.begin() + 4);
    for (const json& message : wren_messages) {
        require(type_of(message) != "relay", "step 9: Wren received a refusal of Ash's: " + message.dump());
    }
    for (const json& message : ash_messages) {
        require(type_of(message) != "error", "step 9: Ash received the engine's refusal of Wren's line");
    }
    require_same_messages(wren_messages, expected[kWren], "step 9, Wren's messages against mythosline serve's");
    require_same_messages(ash_messages, expected[kAsh], "step 9, Ash's messages against mythosline serve's");
    note("step 9: Wren received " + std::to_string(wren_messages.size()) + " and Ash " +
         std::to_string(ash_messages.size()) + " of mythosline serve's messages, exactly, less the digest");

    // The log: the lines sent, and every line the engine sent, digests included.
    std::vector<json> sent;
    std::vector<std::string> received;
    for (const std::string& line : split_lines(read_file(log_path))) {
        if (line.rfind("> ", 0) == 0) {
            sent.push_back(json::parse(line.substr(2)));
        } else {
            require(line.rfind("< ", 0) == 0, "step 9: a line of the log is neither sent nor received: " + line);
            received.push_back(line.substr(2));
        }
    }
    require(sent.size() == 5, "step 9: the log holds " + std::to_string(sent.size()) + " lines sent, expected 5");
    require(sent[0] == json{{"type", "turn"}, {"player", kWren}, {"text", "   "}},
            "step 9: the first line sent is not Wren's line of spaces: " + sent[0].dump());
    for (std::size_t i = 0; i < 4; ++i) {
        require(sent[i + 1] == turns[i], "step 9: line " + std::to_string(i + 2) + " sent is " + sent[i + 1].dump() +
                                             ", expected " + turns[i].dump());
    }
    std::vector<std::string> engine_lines;
    std::string last_digest;
    for (const std::string& line : received) {
        const json message = json::parse(line);
        if (type_of(message) == "error" && message.value("kind", std::string()) == "bad_message") continue;
        if (type_of(message) == "turn_end") last_digest = message.value("digest", std::string());
        engine_lines.push_back(line);
    }
    require(engine_lines == served, "step 9: the lines the log received, less the refusal, are not mythosline serve's");
    require(last_digest == digest, "step 9: the log's last turn_end carries the digest " + last_digest +
                                       ", not " + digest + " as mythosline test prints");
    note("step 9: the log holds the five lines sent and every line received; state " + last_digest);
    note("relay_plays_coterie: all checks passed");
    return 0;
}
