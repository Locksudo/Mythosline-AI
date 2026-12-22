// The narration served (BRIEF-S6-10, test 5): `mythosline serve --scripted`, through run_serve, on two
// converted test cases of the samples, examples/v5_sample's gate_guard.toml and examples/v5_coterie's
// coterie.toml, each player line sent as the test case gives it. Every `text` message is the
// narration's, numbered one past the thinker's calls in its turn, which are the turn's `model`
// replies; none is sent for the thinker's replies; each viewer's pieces of a turn, joined, are that
// turn's narration in its turn_end; and the last turn_end's digest is the one `mythosline test` prints.
#include <cstddef>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <json.hpp>

#include "check.hpp"
#include "cli.hpp"
#include "test_case.hpp"

using namespace engine;
using namespace engine::cli;
using json = nlohmann::json;

namespace {

class StringOutput : public Output {
public:
    std::string text;
    void write(std::string_view s) override { text += s; }
};

std::vector<std::string> lines_of(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) out.push_back(line);
    return out;
}

// The digest `mythosline test` prints for `test_case` (a path inside the experience), or "".
std::string engine_test_digest(const std::string& experience, const std::string& test_case) {
    StringOutput out;
    run_tests(experience, "scenes", false, out);
    const std::string start = "PASS " + test_case + " (state ";
    for (const std::string& line : lines_of(out.text)) {
        if (line.compare(0, start.size(), start) == 0) return line.substr(start.size(), line.size() - start.size() - 1);
    }
    return "";
}

void served(const std::string& experience, const std::string& test_case) {
    const std::string where = experience + "/" + test_case;
    const CheckedExperience c = check_experience(experience);
    CHECK(c.runnable);
    const Document* doc = nullptr;
    for (const Document& d : c.exp.documents) {
        if (d.path == test_case) doc = &d;
    }
    CHECK(doc != nullptr);
    if (doc == nullptr) return;
    std::vector<Problem> problems;
    const TestCase test = read_test_case(*doc, c, problems);
    CHECK(problems.empty());

    // The player lines, as a front-end sends them; the reply each turn's narration must come as.
    std::string input;
    std::vector<int> narration_reply;
    for (const TestTurn& turn : test.turns) {
        json line = {{"type", "turn"}};
        if (c.game.players.size() > 1) line["player"] = turn.by;
        line["text"] = turn.player;
        input += line.dump() + "\n";
        narration_reply.push_back(static_cast<int>(turn.replies.size()) + 1);
    }

    ServeOptions opts;
    opts.play.experience = experience;
    opts.scripted_text = where;
    opts.scripted = where;
    std::istringstream in_stream(input);
    StreamInput in(in_stream);
    StringOutput out;
    StringOutput err;
    CHECK_EQ(run_serve(opts, in, out, err), 0);
    CHECK_EQ(err.text, std::string());

    // Each turn, by viewer: the text messages' replies and pieces, and the turn_end's narration.
    std::size_t turn = 0;  // turns ended so far, by the first viewer's turn_end
    std::map<std::string, std::string> joined;           // this turn's pieces, by viewer
    std::map<std::string, std::size_t> ended;            // turn_ends seen, by viewer
    std::set<int> replies_seen;
    std::size_t texts = 0;
    std::string last_digest;
    for (const std::string& line : lines_of(out.text)) {
        const json m = json::parse(line, nullptr, false);
        CHECK(m.is_object());
        if (!m.is_object()) continue;
        const std::string type = m.value("type", "");
        const std::string viewer = m.value("viewer", "");
        if (type == "text") {
            ++texts;
            const std::size_t at = ended[viewer];
            CHECK(at < narration_reply.size());
            if (at < narration_reply.size()) {
                if (m.value("reply", 0) != narration_reply[at]) {
                    std::cerr << where << ": turn " << at + 1 << ": a text message of reply " << m.value("reply", 0)
                              << ", expected " << narration_reply[at] << '\n';
                }
                CHECK_EQ(m.value("reply", 0), narration_reply[at]);
            }
            replies_seen.insert(m.value("reply", 0));
            joined[viewer] += m.value("text", "");
        } else if (type == "discard") {
            CHECK_EQ(m.value("reply", 0), narration_reply[ended[viewer]]);
            joined[viewer].clear();
        } else if (type == "turn_end") {
            CHECK_EQ(joined[viewer], m.value("narration", ""));
            joined[viewer].clear();
            ++ended[viewer];
            turn = ended[viewer];
            last_digest = m.value("digest", "");
        }
    }
    CHECK_EQ(turn, test.turns.size());
    CHECK(texts >= 2);
    // No text message carries the number of one of the thinker's calls.
    for (int reply : replies_seen) {
        bool a_narration = false;
        for (int n : narration_reply) a_narration = a_narration || n == reply;
        CHECK(a_narration);
    }
    const std::string digest = engine_test_digest(experience, test_case);
    CHECK(!digest.empty());
    CHECK_EQ(last_digest, digest);
}

}  // namespace

int main() {
    served("../../examples/v5_sample", "scenes/tests/gate_guard.toml");
    served("../../examples/v5_coterie", "scenes/tests/coterie.toml");
    return test_result();
}
