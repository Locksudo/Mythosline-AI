// relay_close_and_flags (BRIEF-S6-16, test 1): the host's `/close`, the pairing of protocol 3's new
// answers with the queue of lines, and narration flags, against the client's stand-in engine playing
// scripts in relay/tests/scripts/.
//
//   relay_close_and_flags <mythosline-relay> <stand-in engine> <scripts directory> <scratch directory>
//
// 1. close_and_flags.txt: a flag after turn 1 reaches no seat, and appears on the relay's standard
//    error, as one line, and in its log. Two corrections and a line, posted one after another, wait
//    in the queue together; the two runs of `correction` copies each take their own entry off it, so
//    the engine's refusal of the line that follows reaches Ash, whose line it was, alone. `/close`
//    typed at the relay's standard input writes `close`; the stand-in refuses the first, and that
//    refusal goes to the relay's standard error and to no seat, and the seats play on. While the
//    second close waits for its answer, a line and a correction are refused by the relay itself
//    (409, and a `refused` message to the seat), and a third `/close` only says that the session is
//    already closing. Every seat then receives the closing, the closing turn and `ended`, and the
//    relay exits with the stand-in's 5.
// 2. budget_spent.txt: once a turn_end has reported the session's budget spent, a correction gets
//    409 and a `refused` message on its seat's stream, and nothing is written to the engine.
#include <map>
#include <string>
#include <vector>

#include "support.hpp"

using namespace relay_test;
using nlohmann::json;

namespace {

const std::string kWren = "character.wren";
const std::string kAsh = "character.ash";

std::string relay_program;
std::string fake;
std::string scripts;
std::string work;

std::string type_of(const json& message) {
    return message.is_object() ? message.value("type", std::string()) : std::string();
}

std::vector<json> messages_of(const Stream& stream, const std::string& what) {
    require(stream.problem().empty(), what + ": " + stream.problem());
    const std::vector<Event> events = stream.events();
    require_numbered(events, 1, what);
    std::vector<json> messages;
    for (const Event& event : events) messages.push_back(event.message);
    return messages;
}

std::vector<std::string> log_lines(const std::string& log, const char* mark) {
    std::vector<std::string> lines;
    for (const std::string& line : split_lines(read_file(log))) {
        if (line.rfind(mark, 0) == 0) lines.push_back(line.substr(2));
    }
    return lines;
}

// A relay started on the stand-in playing `script`, on a free port, with its log and its standard
// error in files, whose two links have been printed, and a stream open for each seat with its ready
// and state received.
struct Session {
    std::unique_ptr<Child> relay;
    Link wren;
    Link ash;
    std::unique_ptr<Stream> wren_stream;
    std::unique_ptr<Stream> ash_stream;
};

Session start_session(const std::string& script, const std::string& log, const std::string& error_file,
                      const std::string& what) {
    Session session;
    session.relay = std::make_unique<Child>(
        relay_program, std::vector<std::string>{"--port", "0", "--log", log, fake, scripts + "/" + script}, error_file);
    require(session.relay->wait_lines(2, 30s), what + ": the relay did not print two links within 30 s");
    session.wren = parse_link(session.relay->lines()[0], what + ", the first link");
    session.ash = parse_link(session.relay->lines()[1], what + ", the second link");
    require(session.wren.character == kWren && session.ash.character == kAsh,
            what + ": the links are not Wren's and then Ash's");
    session.wren_stream = std::make_unique<Stream>(session.wren.port, session.wren.key);
    session.ash_stream = std::make_unique<Stream>(session.ash.port, session.ash.key);
    for (Stream* stream : {session.wren_stream.get(), session.ash_stream.get()}) {
        stream->require_open(what + ", a seat's stream");
        require(stream->wait_type("state", 1, 10s), what + ": a seat received no state");
    }
    return session;
}

void require_status(int status, int expected, const std::string& what) {
    require(status == expected, what + " was answered " + std::to_string(status) + ", expected " +
                                    std::to_string(expected));
}

// 1.
void check_close_and_flags() {
    const std::string what = "check 1 (close and flags)";
    const std::string script = "close_and_flags.txt";
    const std::string log = work + "/close_and_flags.log";
    const std::string error_file = work + "/close_and_flags.err";
    Session session = start_session(script, log, error_file, what);
    const int port = session.wren.port;
    const std::string& wren = session.wren.key;
    const std::string& ash = session.ash.key;
    Stream& wren_stream = *session.wren_stream;
    Stream& ash_stream = *session.ash_stream;

    // Turn 1, and its flag.
    require_status(post_line(port, wren, "One."), 202, what + ": Wren's first line");
    require(wren_stream.wait_type("turn_end", 1, 10s) && ash_stream.wait_type("turn_end", 1, 10s),
            what + ": turn 1 did not end on both seats");
    require(wait_for_text(error_file, "flag: turn 1: unrecorded: Lisbon, 1890\n", 1, 10s),
            what + ": turn 1's flag did not reach the relay's standard error");
    note("check 1: turn 1 played, and its flag is on the relay's standard error");

    // Two corrections and a line, queued together; the keys of a correction in either order.
    require_status(post_correct(port, ash, R"({"turn":1,"note":"It was Porto."})"), 202, what + ": Ash's correction");
    require_status(post_correct(port, wren, R"({"note":"It was 1891.","turn":1})"), 202,
                   what + ": Wren's correction");
    require_status(post_line(port, ash, "Two."), 202, what + ": Ash's line");
    require(ash_stream.wait_type("error", 1, 10s), what + ": the engine's refusal of Ash's line did not reach Ash");
    require(wren_stream.wait_type("correction", 2, 10s) && ash_stream.wait_type("correction", 2, 10s),
            what + ": the two corrections did not reach both seats");
    note("check 1: two corrections recorded, one after the other, and the refusal of the line after them reached Ash");

    // The host's first close, refused by the engine: the seats play on.
    require(session.relay->write("/close\n"), what + ": cannot type /close at the relay");
    require(wait_for_text(error_file, "mythosline-relay: the engine refused the host's close: ", 1, 10s),
            what + ": the refusal of the host's close did not reach the relay's standard error");
    require_status(post_line(port, wren, "Three."), 202, what + ": Wren's line after the refused close");
    require(wren_stream.wait_type("turn_end", 2, 10s) && ash_stream.wait_type("turn_end", 2, 10s),
            what + ": turn 2 did not end on both seats");
    note("check 1: the engine refused the host's first close, and turn 2 was played after it");

    // The host's second close, which waits for its answer until the stand-in's input ends.
    require(session.relay->write("/close\n"), what + ": cannot type /close at the relay again");
    require(wait_for_text(log, "> {\"type\":\"close\"}\n", 2, 10s), what + ": the second close was not written");
    require_status(post_line(port, wren, "Four."), 409, what + ": Wren's line while the session closes");
    require_status(post_correct(port, ash, R"({"turn":2,"note":"Too late."})"), 409,
                   what + ": Ash's correction while the session closes");
    require(session.relay->write("/close\n"), what + ": cannot type /close at the relay a third time");
    require(wait_for_text(error_file, "mythosline-relay: the session is already closing\n", 1, 10s),
            what + ": a third /close did not say that the session is already closing");
    require(wren_stream.wait_type("relay", 1, 10s) && ash_stream.wait_type("relay", 1, 10s),
            what + ": the refusals while the session closes did not reach their seats");
    session.relay->close_input();
    require(wren_stream.wait_ended(10s) && ash_stream.wait_ended(10s),
            what + ": a stream was still open 10 s after the session ended");
    const std::int64_t code = session.relay->finish(30s, what + ", the relay");
    require(code == 5, what + ": the relay exited with " + std::to_string(code) + ", expected the engine's 5");
    note("check 1: the second close was answered with the closing turn, and the relay exited with the engine's 5");

    // What each seat was sent: every message the stand-in addressed to it, less the digest; Ash the
    // refusal of his line; each the relay's refusal of what it sent while the session closed; and
    // `ended`. No flag, and no refusal of the host's close.
    std::map<std::string, std::vector<json>> wanted;
    std::size_t refusals = 0;
    std::size_t closes = 0;
    for (const std::string& line : split_lines(read_file(scripts + "/" + script))) {
        if (line == "> {\"type\":\"close\"}" && ++closes == 2) {
            wanted[kWren].push_back(relay_message("refused", "The session is closing, so no more lines can be played."));
            wanted[kAsh].push_back(
                relay_message("refused", "The session is closing, so no more corrections can be made."));
        }
        if (line.rfind("< ", 0) != 0) continue;
        const json message = json::parse(line.substr(2));
        if (message.contains("viewer")) {
            wanted[message["viewer"].get<std::string>()].push_back(without_digest(message));
        } else if (type_of(message) == "error" && ++refusals == 1) {
            wanted[kAsh].push_back(message);  // the first refuses Ash's line; the second, the host's close
        }
    }
    const json ended = relay_message("ended", "The session is over.");
    wanted[kWren].push_back(ended);
    wanted[kAsh].push_back(ended);
    const std::vector<json> wren_messages = messages_of(wren_stream, what + ", Wren");
    const std::vector<json> ash_messages = messages_of(ash_stream, what + ", Ash");
    for (const auto* messages : {&wren_messages, &ash_messages}) {
        for (const json& message : *messages) {
            require(type_of(message) != "flag", what + ": a seat received a flag: " + message.dump());
        }
    }
    require_same_messages(wren_messages, wanted[kWren], what + ", Wren");
    require_same_messages(ash_messages, wanted[kAsh], what + ", Ash");

    // The relay's standard error holds the two flags, the refusal of the host's close and the third
    // /close, and nothing else; its log holds every line written to the stand-in and every line read
    // from it, both flags whole among them.
    const std::string error = read_file(error_file);
    const std::string error_wanted =
        "flag: turn 1: unrecorded: Lisbon, 1890\n"
        "mythosline-relay: the engine refused the host's close: "
        "{\"type\":\"error\",\"kind\":\"bad_message\",\"text\":\"The session cannot close yet.\"}\n"
        "mythosline-relay: the session is already closing\n"
        "flag: turn 3: possible_leak: Lucien\n";
    require(error == error_wanted, what + ": the relay's standard error is not as expected:\n" + error);
    std::vector<std::string> written;
    std::vector<std::string> read;
    for (const std::string& line : split_lines(read_file(scripts + "/" + script))) {
        if (line.rfind("> ", 0) == 0) written.push_back(line.substr(2));
        if (line.rfind("< ", 0) == 0) read.push_back(line.substr(2));
    }
    require(log_lines(log, "> ") == written, what + ": the lines the log shows written are not the script's");
    require(log_lines(log, "< ") == read, what + ": the lines the log shows read are not the script's");
    note("check 1 passed: flags to standard error and the log only; the new answers paired with the queue; "
         "/close refused, then answered; exit code 5");
}

// 2.
void check_budget_spent() {
    const std::string what = "check 2 (a correction once the budget is spent)";
    const std::string script = "budget_spent.txt";
    const std::string log = work + "/budget_spent.log";
    const std::string error_file = work + "/budget_spent.err";
    Session session = start_session(script, log, error_file, what);
    const int port = session.wren.port;
    require_status(post_line(port, session.wren.key, "First."), 202, what + ": the first line");
    require(session.wren_stream->wait_type("turn_end", 1, 10s), what + ": the first turn did not end");
    require_status(post_line(port, session.ash.key, "Second."), 202, what + ": the second line");
    require(session.wren_stream->wait_type("turn_end", 2, 10s) && session.ash_stream->wait_type("turn_end", 2, 10s),
            what + ": the second turn did not end");
    require_status(post_correct(port, session.ash.key, R"({"turn":1,"note":"It was raining."})"), 409,
                   what + ": Ash's correction");
    require(session.ash_stream->wait_type("relay", 1, 10s), what + ": Ash's stream did not receive the refusal");
    session.relay->close_input();
    require(session.wren_stream->wait_ended(10s) && session.ash_stream->wait_ended(10s),
            what + ": a stream was still open 10 s after the session ended");
    const std::int64_t code = session.relay->finish(30s, what + ", the relay");
    require(code == 0, what + ": the relay exited with " + std::to_string(code) + ", expected 0");

    std::map<std::string, std::vector<json>> wanted;
    for (const std::string& line : split_lines(read_file(scripts + "/" + script))) {
        if (line.rfind("< ", 0) != 0) continue;
        const json message = json::parse(line.substr(2));
        wanted[message["viewer"].get<std::string>()].push_back(without_digest(message));
    }
    const json ended = relay_message("ended", "The session is over.");
    wanted[kWren].push_back(ended);
    wanted[kAsh].push_back(
        relay_message("refused", "The session's model budget is spent, so no more corrections can be made."));
    wanted[kAsh].push_back(ended);
    require_same_messages(messages_of(*session.wren_stream, what + ", Wren"), wanted[kWren], what + ", Wren");
    require_same_messages(messages_of(*session.ash_stream, what + ", Ash"), wanted[kAsh], what + ", Ash");
    require(log_lines(log, "> ").size() == 2, what + ": the log shows more than the two lines written to the engine");
    require(read_file(error_file).empty(), what + ": the relay wrote on its standard error:\n" + read_file(error_file));
    note("check 2 passed: 409 and a refusal to Ash alone, and nothing written to the engine");
}

}  // namespace

int main(int argc, char** argv) {
    start_test("relay_close_and_flags");
    require(argc == 5, "usage: relay_close_and_flags <mythosline-relay> <stand-in engine> <scripts directory> "
                       "<scratch directory>");
    relay_program = argv[1];
    fake = argv[2];
    scripts = argv[3];
    work = argv[4];
    fresh_directory(work);
    check_close_and_flags();
    check_budget_spent();
    note("relay_close_and_flags: all checks passed");
    return 0;
}
