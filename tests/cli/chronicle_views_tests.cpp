// A saved chronicle read back for one viewer (BRIEF-S7-12, test 2; design sections 15 and 17, D-113): the
// story of tests/session/chronicle.hpp, whole, as each of its two players may see it and as the Storyteller,
// against expected/chronicle_*.jsonl. Nothing that only the Storyteller may see is in a player's messages,
// nothing that only the other player may see is, and nothing that was undone is in anybody's. The save is
// read the same while a session has it open, and is left as it was.
#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "chronicle.hpp"
#include "command.hpp"

namespace {

using namespace chronicle_test;
using turns_test::json;
using turns_test::messages_in;
using turns_test::Ran;

const std::string kSessions = "../game/fixtures/sessions";
const std::string kStoryteller = "storyteller";

// The viewers, with the options that ask for each.
const std::vector<std::pair<std::string, std::vector<std::string>>> kViewers = {
    {kWren, {"--as", kWren}}, {kAsh, {"--as", kAsh}}, {kStoryteller, {"--storyteller"}}};

std::string told_to(const fs::path& save, const std::vector<std::string>& options) {
    std::vector<std::string> args = {"chronicle", kSessions, save.generic_string()};
    args.insert(args.end(), options.begin(), options.end());
    const Ran ran = turns_test::mythosline(args);
    CHECK_EQ(ran.code, 0);
    CHECK_EQ(ran.err, "");
    return ran.out;
}

// The texts in `v`, as JSON writes them, without the quotes.
void texts_in(const Value& v, std::vector<std::string>& out) {
    if (const auto* text = std::get_if<std::string>(&v.data)) {
        const std::string quoted = json(*text).dump();
        if (!text->empty()) out.push_back(quoted.substr(1, quoted.size() - 2));
    } else if (const auto* list = std::get_if<List>(&v.data)) {
        for (const Value& item : *list) texts_in(item, out);
    }
}

// Every text of the chronicle that `player` may not see, by the rules of the experience's files: the texts
// of values, and the actions, whispers and flags of the story.
std::vector<std::string> hidden_from(const Game& game, const Chronicle& c, const std::string& player) {
    const auto sees = [&](const std::vector<std::string>& viewers) {
        return std::find(viewers.begin(), viewers.end(), player) != viewers.end();
    };
    std::vector<std::string> out;
    for (const std::string& id : c.store.ids()) {
        const Entity& entity = *c.store.find(id);
        for (const auto& [name, value] : entity.values) {
            if (!sees(viewers_of_value(game, c.store, entity, name))) texts_in(value, out);
        }
    }
    for (const ChronicleTurn& turn : c.turns) {
        for (const ChronicleEvent& e : turn.events) {
            if (e.whisper && e.whisper->first != player) out.push_back(e.whisper->second);
            if (e.action && !sees(viewers_of(game, game.actions.at(e.action->name).audience, e.action->owner))) {
                out.push_back(e.action->name);
                out.push_back(e.action->args_json);
                out.push_back(e.action->result_json);
            }
        }
        for (const NarrationFlag& flag : turn.flags) {
            out.push_back(flag.kind);
            out.push_back(json(flag.words).dump());
        }
    }
    return out;
}

void check_absent(const std::string& messages, const std::vector<std::string>& texts, const std::string& viewer) {
    for (const std::string& text : texts) {
        if (!contains(messages, text)) continue;
        CHECK(!contains(messages, text));
        std::cerr << "    " << viewer << " is told: " << text << '\n';
    }
}

void three_views() {
    const TempDir tmp("views");
    const Game game = sessions_game();
    const fs::path dir = tmp.path() / "save";
    play_story(game, dir);
    const Chronicle c = read_chronicle(game, dir);

    std::map<std::string, std::string> told;
    for (const auto& [viewer, options] : kViewers) told[viewer] = told_to(dir, options);
    turns_test::check_expected(told[kWren], "chronicle_wren.jsonl");
    turns_test::check_expected(told[kAsh], "chronicle_ash.jsonl");
    turns_test::check_expected(told[kStoryteller], "chronicle_storyteller.jsonl");

    // What each player may not see, and there is something of every sort, is not among their messages, but
    // the Storyteller is told it.
    for (const std::string& player : {kWren, kAsh}) {
        const std::vector<std::string> hidden = hidden_from(game, c, player);
        CHECK(hidden.size() > 10);
        for (const std::string& expected : {std::string("action.spot"), std::string("unrecorded"),
                                            std::string("The first night"), std::string("Ventrue")}) {
            CHECK(std::find(hidden.begin(), hidden.end(), expected) != hidden.end());
        }
        check_absent(told[player], hidden, player);
        for (const std::string& text : hidden) CHECK(contains(told[kStoryteller], text));
        // Nor is the name of a value or of an entity of which they may see nothing.
        check_absent(told[player], {"attitude", "allegiance", "session_record.night_one"}, player);
    }
    CHECK(contains(told[kWren], "Marcus is lying about the list."));
    CHECK(!contains(told[kAsh], "Marcus is lying about the list."));
    for (const auto& [viewer, messages] : told) check_absent(messages, undone(), viewer);
}

// Each message of a player's view is one of the Storyteller's, but for its viewer, a whisper's player, and
// what is each viewer's own: the state and the status lines.
void a_players_view_is_part_of_the_storytellers() {
    const TempDir tmp("part");
    const Game game = sessions_game();
    const fs::path dir = tmp.path() / "save";
    play_story(game, dir);
    const auto shared = [](const std::string& messages) {
        std::multiset<std::string> out;
        for (json m : messages_in(messages)) {
            if (m["type"] == "state") continue;
            m.erase("viewer");
            m.erase("status");
            if (m["type"] == "whisper") m.erase("player");
            out.insert(m.dump());
        }
        return out;
    };
    const std::multiset<std::string> everything = shared(told_to(dir, {"--storyteller"}));
    for (const std::string& player : {kWren, kAsh}) {
        const std::multiset<std::string> seen = shared(told_to(dir, {"--as", player}));
        CHECK(std::includes(everything.begin(), everything.end(), seen.begin(), seen.end()));
        CHECK(seen.size() < everything.size());
    }
}

void read_while_it_is_played() {
    const TempDir tmp("open");
    const Game game = sessions_game();
    const fs::path dir = tmp.path() / "save";
    play_story(game, dir);
    const auto files = [&dir] {
        std::map<std::string, std::string> out;
        for (const fs::directory_entry& e : fs::directory_iterator(dir)) {
            const std::string name = e.path().filename().string();
            out[name] = name == "lock" ? std::string() : read_bytes(e.path());  // no one else can read it on Windows
        }
        return out;
    };
    Models m;
    Session open = Session::resume(game, m.roles(), dir, case_options());
    const auto before = files();
    turns_test::check_expected(told_to(dir, {"--storyteller"}), "chronicle_storyteller.jsonl");
    turns_test::check_expected(told_to(dir, {"--as", kWren}), "chronicle_wren.jsonl");
    CHECK(files() == before);

    // And the session it belongs to goes on: the next reading has the turn it plays.
    push_told(m, "Nothing stirs.");
    CHECK(!open.play_turn(kWren, "I wait.").put_back);
    const std::vector<json> now = messages_in(told_to(dir, {"--as", kAsh}));
    CHECK_EQ(now.back().value("narration", ""), "Nothing stirs.");
    CHECK_EQ(now.front().value("turn", 0), 7);
    CHECK(now.front()["waiting"].is_null());
}

// A save in which no turn stands yet: its first message and the state are all there is, before the opening
// and after one that was put back, which waits but, as in `ready`, is not in `waiting`.
void before_the_story() {
    const TempDir tmp("before");
    const Game game = sessions_game();
    const fs::path dir = tmp.path() / "save";
    {
        Models m;
        Session s(game, m.roles(), Dice::seeded(kSessionSeed), case_options(), dir);
        CHECK_EQ(messages_in(told_to(dir, {"--as", kAsh})).size(), std::size_t{2});
        m.fail();
        CHECK(s.open().put_back);
    }
    const std::vector<json> messages = messages_in(told_to(dir, {"--as", kAsh}));
    CHECK_EQ(messages.size(), std::size_t{2});
    const json& first = messages.front();
    CHECK_EQ(first.value("turn", -1), 0);
    CHECK_EQ(first.value("session_open", true), false);
    CHECK(first["waiting"].is_null());
    CHECK_EQ(first["usage"].dump(), "[]");
}

// With one player character nobody has to be named, and naming them changes nothing. This experience gives
// no ceiling.
void one_player() {
    const TempDir tmp("solo");
    const fs::path solo = fs::path("fixtures") / "sessions_solo";
    const fs::path dir = tmp.path() / "save";
    {
        const Experience exp = load_experience(solo);
        std::vector<Problem> problems;
        const Game game = build_game(exp, problems);
        CHECK(problems.empty());
        Models m;
        Session s(game, m.roles(), Dice::seeded(kSessionSeed), {}, dir);
        push_told(m, "You wake.");
        CHECK(!s.open().put_back);
    }
    const Ran unnamed = turns_test::mythosline({"chronicle", solo.generic_string(), dir.generic_string()});
    const Ran named = turns_test::mythosline({"chronicle", solo.generic_string(), dir.generic_string(), "--as", kWren});
    CHECK_EQ(unnamed.code, 0);
    CHECK_EQ(unnamed.out, named.out);
    const std::vector<json> messages = messages_in(unnamed.out);
    CHECK_EQ(messages.size(), std::size_t{5});  // chronicle, state, opening, action.wake, turn_end
    CHECK_EQ(messages.front().value("viewer", ""), kWren);
    CHECK_EQ(messages.front()["budget"].dump(), R"({"ceiling":null,"spent":false,"total":520,"used":520})");
}

}  // namespace

int main() {
    run("three_views", three_views);
    run("a_players_view_is_part_of_the_storytellers", a_players_view_is_part_of_the_storytellers);
    run("read_while_it_is_played", read_while_it_is_played);
    run("before_the_story", before_the_story);
    run("one_player", one_player);
    return test_result();
}
