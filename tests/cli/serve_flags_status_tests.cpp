// Narration flags and status lines served (BRIEF-S6-12, test 3): `mythosline serve --scripted`, through
// run_serve, on fixtures/status's flagged.toml, two turns at a table of two. Turn 1's narration names
// Lisbon, which nothing records: one flag, naming no viewer, is sent straight after the turn's
// turn_end copies, and no other flag is sent. Each player's ready and turn_end hold that player's own
// status lines, in experience.toml's order, and no line they may not see: no other player's clan and
// never Marcus's attitude; and the lines follow the store, so Wren's Hunger reads 2 after turn 1.
#include <cstddef>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <json.hpp>

#include "check.hpp"
#include "cli.hpp"

using namespace engine;
using namespace engine::cli;
using json = nlohmann::json;

namespace {

const std::string kExperience = "fixtures/status";
const std::string kCase = "fixtures/status/scenes/tests/flagged.toml";
const std::string kWren = "character.wren";
const std::string kAsh = "character.ash";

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

bool contains(std::string_view text, std::string_view part) {
    return text.find(part) != std::string_view::npos;
}

// The status lines a player is expected to hold: Hunger, clan and the scene's title, in that order.
json status(int hunger, const std::string& clan) {
    return json::array({json{{"label", "Hunger"}, {"text", std::to_string(hunger)}},
                        json{{"label", "Clan"}, {"text", clan}},
                        json{{"label", "Scene"}, {"text", "The Alley"}}});
}

void served() {
    const std::string input =
        R"({"type":"turn","player":"character.wren","text":"I knock at the stage door."})" "\n"
        R"({"type":"turn","player":"character.ash","text":"I listen at the door."})" "\n";
    ServeOptions opts;
    opts.play.experience = kExperience;
    opts.scripted_text = kCase;
    opts.scripted = kCase;
    std::istringstream in_stream(input);
    StreamInput in(in_stream);
    StringOutput out;
    StringOutput err;
    CHECK_EQ(run_serve(opts, in, out, err), 0);
    CHECK_EQ(err.text, std::string());

    const std::vector<std::string> lines = lines_of(out.text);
    std::vector<json> messages;
    for (const std::string& line : lines) {
        json m = json::parse(line, nullptr, false);
        CHECK(m.is_object());
        if (m.is_object()) messages.push_back(std::move(m));
    }

    // ready and turn_end: status last, holding the viewer's own lines.
    std::size_t readies = 0;
    std::size_t turn_ends = 0;
    std::size_t flags = 0;
    for (std::size_t i = 0; i < messages.size(); ++i) {
        const json& m = messages[i];
        const std::string type = m.value("type", "");
        const std::string& line = lines[i];
        if (type == "flag") {
            ++flags;
            // For whoever runs the session: no viewer, once, straight after turn 1's two turn_end copies.
            CHECK(!m.contains("viewer"));
            CHECK_EQ(line, std::string(R"({"type":"flag","turn":1,"kind":"unrecorded","words":["Lisbon"]})"));
            CHECK(i >= 2);
            if (i >= 2) {
                CHECK_EQ(messages[i - 2].value("type", ""), std::string("turn_end"));
                CHECK_EQ(messages[i - 2].value("viewer", ""), kWren);
                CHECK_EQ(messages[i - 1].value("type", ""), std::string("turn_end"));
                CHECK_EQ(messages[i - 1].value("viewer", ""), kAsh);
                CHECK_EQ(messages[i - 1].value("turn", 0), 1);
            }
            continue;
        }
        // Every other message names a viewer, and none holds the flag's word but the narration's own.
        CHECK(m.contains("viewer"));
        CHECK(!contains(line, "unrecorded") && !contains(line, "possible_leak"));
        // No line for a player holds the other's clan or the Marcus line, whatever its type.
        const std::string viewer = m.value("viewer", "");
        CHECK(!contains(line, R"({"label":"Marcus")") && !contains(line, "attitude") && !contains(line, "Ventrue"));
        if (viewer == kWren) CHECK(!contains(line, "Nosferatu"));
        if (viewer == kAsh) CHECK(!contains(line, "Toreador"));
        if (type != "ready" && type != "turn_end") {
            CHECK(!m.contains("status"));
            continue;
        }
        // status is the last field.
        CHECK(contains(line, ",\"status\":["));
        CHECK(line.size() >= 2 && line.compare(line.size() - 2, 2, "]}") == 0);
        CHECK(line.rfind(",\"status\":") > line.rfind("\"digest\":"));
        if (type == "ready") {
            ++readies;
            CHECK_EQ(m.at("status"), viewer == kWren ? status(1, "Toreador") : status(2, "Nosferatu"));
        } else {
            ++turn_ends;
            // Turn 1 raised Wren's Hunger to 2, so both turns' turn_end show it.
            CHECK_EQ(m.at("status"), viewer == kWren ? status(2, "Toreador") : status(2, "Nosferatu"));
        }
    }
    CHECK_EQ(readies, 2u);
    CHECK_EQ(turn_ends, 4u);
    CHECK_EQ(flags, 1u);
    if (flags != 1 || readies != 2) std::cerr << out.text;
}

}  // namespace

int main() {
    served();
    return test_result();
}
