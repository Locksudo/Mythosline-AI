// relay_retry_refusals (BRIEF-S7-14, test 2): asking for a turn that was put back, as far as the relay
// decides it: which place in the queue of lines each answer takes, and every refusal, against the
// client's stand-in engine playing scripts in relay/tests/scripts/.
//
//   relay_retry_refusals <mythosline-relay> <stand-in engine> <scripts directory> <scratch directory>
//
// 1. retry_queue.txt: the opening that `ready` announces takes no line off the queue, and a later one takes
//    the retry it answers, so the engine's refusals of the lines behind them reach Ash, whose lines they
//    were. Of two retries at once, the second is refused to its seat alone. After a closing that was put
//    back a retry is taken; while the host's second close still waits, even after the closing was put back
//    again, a line, a retry and the host's /retry are refused by the relay, and a third /close only says
//    that the session is already closing.
// 2. retry_closing.txt: a key the relay did not make, a GET of the path and a path with a '/' after it are
//    answered 404, with an empty body, and a body of 4,001 bytes 400. Ash's retry of a closing that waited
//    since an earlier run, with a body of 4,000 bytes, is taken; once the closing is played, Wren's retry and
//    Ash's line are refused; and once the host has typed /quit, a retry is answered 410.
// 3. budget_spent.txt: once a turn_end has reported the session's budget spent, a retry and the host's
//    /retry are refused.
// Each refusal by the relay is answered 409, or 400, and is a `refused` message to its seat alone, in the
// words of the line path; the host's is on the relay's standard error. None is written to the engine.
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "support.hpp"

using namespace relay_test;
using nlohmann::json;

namespace {

const std::string kWren = "character.wren";
const std::string kAsh = "character.ash";
const std::string kSpent = "The session's model budget is spent, so no more lines can be played.";
const std::string kClosing = "The session is closing, so no more lines can be played.";
const std::string kHostRefused = "mythosline-relay: the relay refused the host's retry: ";

std::string relay_program;
std::string fake;
std::string scripts;
std::string work;

// A session of two seats on the stand-in playing one script, and what each seat is expected to receive.
class Session {
public:
    Session(const std::string& script, const std::string& what)
        : what_(what), script_(scripts + "/" + script), log_(work + "/" + script + ".log"),
          error_file_(work + "/" + script + ".err"),
          relay_(relay_program, {"--port", "0", "--log", log_, fake, script_}, error_file_) {
        require(relay_.wait_lines(2, 30s), what_ + ": the relay did not print two links within 30 s");
        wren = parse_link(relay_.lines()[0], what_ + ", the first link");
        ash = parse_link(relay_.lines()[1], what_ + ", the second link");
        require(wren.character == kWren && ash.character == kAsh, what_ + ": the links are not Wren's and then Ash's");
        port = wren.port;
        wren_stream = std::make_unique<Stream>(port, wren.key);
        ash_stream = std::make_unique<Stream>(port, ash.key);
        wren_stream->require_open(what_ + ", Wren's stream");
        ash_stream->require_open(what_ + ", Ash's stream");
        wait_both("state", 1);
    }

    void wait_both(const std::string& type, std::size_t count) {
        require(wren_stream->wait_type(type, count, 10s) && ash_stream->wait_type(type, count, 10s),
                what_ + ": both seats did not receive " + std::to_string(count) + " " + type + " messages");
    }

    // Types `line` at the relay, and waits for `error` on its standard error if it is not empty.
    void type(const std::string& line, const std::string& error = {}) {
        require(relay_.write(line + "\n"), what_ + ": cannot type " + line + " at the relay");
        errors_ += error;
        require(error.empty() || wait_for_text(error_file_, error, 1, 10s),
                what_ + ": after " + line + ", the relay's standard error does not hold " + error);
    }

    // Ends the relay's standard input, waits for the session to end, and checks what each seat received:
    // every message the stand-in addressed to it, as a seat is sent it, with `refusals` among them, each
    // after the message of that number, and then `ended`; and that the lines written to the engine and the
    // relay's standard error are the script's and the ones expected, and no others.
    void finish(std::map<std::string, std::vector<std::pair<std::size_t, json>>> refusals) {
        relay_.close_input();
        require(wren_stream->wait_ended(10s) && ash_stream->wait_ended(10s),
                what_ + ": a stream was still open 10 s after the session ended");
        const std::int64_t code = relay_.finish(30s, what_ + ", the relay");
        require(code == 0, what_ + ": the relay exited with " + std::to_string(code) + ", expected 0");
        std::map<std::string, std::vector<json>> wanted;
        std::vector<std::string> written;
        for (const std::string& line : split_lines(read_file(script_))) {
            if (line.rfind("> ", 0) == 0) written.push_back(line.substr(2));
            if (line.rfind("< ", 0) != 0) continue;
            const json message = json::parse(line.substr(2));
            if (message.contains("viewer")) wanted[message["viewer"].get<std::string>()].push_back(as_a_seat_receives(message));
        }
        for (const std::string& seat : {kWren, kAsh}) {
            std::vector<json>& messages = wanted[seat];
            for (const auto& [after, refusal] : refusals[seat]) {
                messages.insert(messages.begin() + static_cast<std::ptrdiff_t>(after), refusal);
            }
            messages.push_back(relay_message("ended", "The session is over."));
        }
        require_same_messages(messages_of(*wren_stream, what_ + ", Wren"), wanted[kWren], what_ + ", Wren");
        require_same_messages(messages_of(*ash_stream, what_ + ", Ash"), wanted[kAsh], what_ + ", Ash");
        require(log_lines(log_, "> ") == written, what_ + ": the lines the log shows written are not the script's");
        require(read_file(error_file_) == errors_,
                what_ + ": the relay's standard error is not as expected:\n" + read_file(error_file_));
    }

    int port = 0;
    Link wren;
    Link ash;
    std::unique_ptr<Stream> wren_stream;
    std::unique_ptr<Stream> ash_stream;

private:
    std::string what_;
    std::string script_;
    std::string log_;
    std::string error_file_;
    std::string errors_;  // what the relay's standard error should hold
    Child relay_;
};

// How many messages a seat has received, for placing a refusal that comes next.
std::size_t received(const Stream& stream) {
    return stream.events().size();
}

json refused_by_engine(const std::string& text) {
    return json{{"type", "error"}, {"kind", "bad_message"}, {"text", text}};
}

// 1.
void check_queue() {
    const std::string what = "check 1 (the queue)";
    Session session("retry_queue.txt", what);
    const int port = session.port;
    const std::string& wren = session.wren.key;
    const std::string& ash = session.ash.key;
    std::map<std::string, std::vector<std::pair<std::size_t, json>>> refusals;
    const auto refused = [&](Stream& stream, const std::string& seat, const std::string& type, std::size_t count,
                             const json& refusal) {
        require(stream.wait_type(type, count, 10s), what + ": " + seat + " did not receive " + refusal.dump());
        refusals[seat].emplace_back(received(stream) - 1, refusal);
    };

    // The announced opening answers nothing; Ash's line, sent before it, is refused after it.
    require_status(post_line(port, ash, "Early."), 202, what + ": Ash's early line");
    refused(*session.ash_stream, kAsh, "error", 1, refused_by_engine("Ash was too early."));
    // The opening asked for again answers Wren's retry, and not Ash's line behind it.
    require_status(post_retry(port, wren), 202, what + ": Wren's retry of the opening");
    require_status(post_line(port, ash, "Behind."), 202, what + ": Ash's line behind it");
    refused(*session.ash_stream, kAsh, "error", 2, refused_by_engine("Ash was behind the opening."));
    note("check 1: neither opening took Ash's place in the queue");

    // Two seats ask for one turn at once.
    require_status(post_line(port, wren, "One."), 202, what + ": Wren's line");
    session.wait_both("state", 3);
    require_status(post_retry(port, ash), 202, what + ": Ash's retry");
    require_status(post_retry(port, wren), 202, what + ": Wren's retry, straight after Ash's");
    refused(*session.wren_stream, kWren, "error", 1, refused_by_engine("Wren was second."));
    note("check 1: of two retries at once, the second was refused to its seat");

    // A closing put back, and put back again while the host's close waits behind the retry.
    session.type("/close");
    session.wait_both("state", 4);
    require_status(post_retry(port, wren), 202, what + ": Wren's retry of the closing");
    session.type("/close");
    session.wait_both("state", 5);
    require_status(post_line(port, ash, "Three."), 409, what + ": Ash's line while the host's close waits");
    refused(*session.ash_stream, kAsh, "relay", 1, relay_message("refused", kClosing));
    require_status(post_retry(port, wren), 409, what + ": Wren's retry while the host's close waits");
    refused(*session.wren_stream, kWren, "relay", 1, relay_message("refused", kClosing));
    session.type("/retry", kHostRefused + kClosing + "\n");
    session.type("/close", "mythosline-relay: the session is already closing\n");
    session.finish(refusals);
    note("check 1 passed: a closing that is put back opens the session again, unless the host's close waits");
}

// 2.
void check_closing_and_over() {
    const std::string what = "check 2 (closing, and over)";
    Session session("retry_closing.txt", what);
    const int port = session.port;
    const std::string& wren = session.wren.key;
    const std::string& ash = session.ash.key;
    std::map<std::string, std::vector<std::pair<std::size_t, json>>> refusals;
    {
        std::string unknown = "00112233445566778899aabbccddeeff";
        if (unknown == wren || unknown == ash) unknown = "ffeeddccbbaa99887766554433221100";
        auto client = request_client(port);
        const auto require_404 = [&](const httplib::Result& result, const std::string& request) {
            require(result && result->status == 404,
                    what + ": " + request + " was answered " + status_of(result) + ", expected 404");
            require(result->body.empty(), what + ": " + request + " was answered with a body");
        };
        require_404(client->Post("/play/" + unknown + "/retry"), "POST /play/<wrong key>/retry");
        require_404(client->Post("/play/" + wren + "/retry/"), "POST /play/<Wren's key>/retry/");
        require_404(client->Get("/play/" + wren + "/retry"), "GET /play/<Wren's key>/retry");
    }
    require_status(post_retry(port, wren, std::string(4001, 'x')), 400, what + ": a retry with a body of 4,001 bytes");
    refusals[kWren].emplace_back(2, relay_message("refused", "The line is longer than 4,000 bytes."));

    require_status(post_retry(port, ash, std::string(4000, 'x')), 202, what + ": Ash's retry of the closing");
    session.wait_both("turn_end", 1);
    require_status(post_retry(port, wren), 409, what + ": Wren's retry once the closing is played");
    refusals[kWren].emplace_back(5, relay_message("refused", kClosing));
    require_status(post_line(port, ash, "Too late."), 409, what + ": Ash's line once the closing is played");
    refusals[kAsh].emplace_back(4, relay_message("refused", kClosing));
    session.type("/quit");
    session.wait_both("notice", 1);
    require_status(post_retry(port, wren), 410, what + ": Wren's retry once the session is over");
    session.finish(refusals);
    note("check 2 passed: 404 for a wrong key, a GET and a '/' too many; 400 for a long body; 409 once a retry "
         "was answered by the closing; 410 once the session was over");
}

// 3.
void check_budget_spent() {
    const std::string what = "check 3 (the budget spent)";
    Session session("budget_spent.txt", what);
    require_status(post_line(session.port, session.wren.key, "First."), 202, what + ": the first line");
    require_status(post_line(session.port, session.ash.key, "Second."), 202, what + ": the second line");
    session.wait_both("turn_end", 2);
    const std::size_t before = received(*session.ash_stream);
    require_status(post_retry(session.port, session.ash.key), 409, what + ": Ash's retry");
    session.type("/retry", kHostRefused + kSpent + "\n");
    session.finish({{kAsh, {{before, relay_message("refused", kSpent)}}}});
    note("check 3 passed: 409 and a refusal to Ash alone, the host's on standard error, and nothing written");
}

}  // namespace

int main(int argc, char** argv) {
    start_test("relay_retry_refusals");
    require(argc == 5, "usage: relay_retry_refusals <mythosline-relay> <stand-in engine> <scripts directory> "
                       "<scratch directory>");
    relay_program = argv[1];
    fake = argv[2];
    scripts = argv[3];
    work = argv[4];
    fresh_directory(work);
    check_queue();
    check_closing_and_over();
    check_budget_spent();
    note("relay_retry_refusals: all checks passed");
    return 0;
}
