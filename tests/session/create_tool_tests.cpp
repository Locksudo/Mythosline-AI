// The Storyteller's engine.create (BRIEF-S6-04, test 1): offered last among the tools, with its
// input schema, only where some kind is creatable; an accepted call makes the entity, is answered
// with its ID, is logged as one create line, and is told to the listener's on_create once.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <json.hpp>

#include "made.hpp"
#include "engine/anthropic_backend.hpp"
#include "session_detail.hpp"

using namespace made_test;

namespace {

const std::string kSchema =
    R"({"type":"object","properties":{"kind":{"type":"string","enum":["person"]},"name":{"type":"string"},)"
    R"("values":{"type":"object"}},"required":["kind","name","values"],"additionalProperties":false})";

const std::string kDescription =
    "Make a new entity that the story needs kept, such as someone it introduces. Give its kind in 'kind'; a name "
    "for it in 'name', in lower-case letters, digits and underscores, starting with a letter, that no entity has "
    "yet (the new entity's ID is <kind>.<name>); and its values in 'values', an object from each value's name to "
    "the value, such as 2, true, a text, an entity's ID or a list of these. A value left out takes its default; one "
    "marked \"must be given\" has no default. The kinds you may make, with their values: person: person.attitude "
    "(integer from -3 to 3), person.epithet (text, must be given), person.notes (text, at most 80 characters), "
    "person.pronoun (text), person.voice (text).";

// Each tool of `r` as the Anthropic backend's request body sends it, one per line.
Lines sent_tools(const Request& r) {
    const auto body = nlohmann::ordered_json::parse(anthropic_request_json(r, AnthropicConfig{}));
    Lines out;
    for (const auto& tool : body["tools"]) out.push_back(tool.dump());
    return out;
}

std::vector<std::string> tool_names(const Request& r) {
    std::vector<std::string> names;
    for (const ToolDef& tool : r.tools) names.push_back(tool.name);
    return names;
}

// The first request a session over `game` sends, for one turn of its first player.
Request first_request(const Game& game) {
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed));
    push_narration(model, "Rain falls.");
    session.play_turn(game.players.front(), "I wait.");
    CHECK_EQ(model.requests().size(), std::size_t{1});
    return model.requests().empty() ? Request{} : model.requests().front();
}

// Last of the tools offered before stage six's sixth brief, which puts engine.look after it, and
// BRIEF-S6-10 engine.narrate after that.
void offered_last_with_its_schema() {
    const Game game = made_game();
    const Request request = first_request(game);
    CHECK(tool_names(request) ==
          (std::vector<std::string>{"action.check", "action.contest", "action.damage", "action.feed", "action.learn",
                                    "action.move", "action.rouse", "action.sense", "action.spot", "action.swear",
                                    "engine.set_value", "engine.whisper", "engine.create", "engine.look",
                                    "engine.narrate"}));
    if (request.tools.size() < 3) return;
    const ToolDef& create = request.tools[request.tools.size() - 3];
    CHECK_EQ(create.input_schema, kSchema);
    CHECK(create.params.empty());
    CHECK_EQ(create.description, kDescription);
    for (const char* name : {"person", "person.attitude", "person.epithet", "person.notes", "person.pronoun",
                             "person.voice"}) {
        CHECK(contains(create.description, name));
    }
    for (std::size_t i = 0; i + 3 < request.tools.size(); ++i) CHECK(request.tools[i].input_schema.empty());

    // What the Anthropic backend sends for it: the schema as given, after the name and description.
    const Lines sent = sent_tools(request);
    CHECK_EQ(sent.size(), request.tools.size());
    if (sent.size() >= 3) {
        CHECK_EQ(sent[sent.size() - 3], R"({"name":"engine-create","description":)" +
                                            nlohmann::json(kDescription).dump() + R"(,"input_schema":)" + kSchema +
                                            "}");
    }

    // A tool's estimate counts its input schema as text, as it counts its description.
    using session_detail::estimate;
    CHECK_EQ(estimate(std::vector<ToolDef>{create}),
             50 + estimate(create.name) + estimate(create.description) + estimate(create.input_schema));
}

// Each creatable kind is listed, in byte order, and one with no values says so.
void every_creatable_kind_listed() {
    Game game = made_game();
    game.schema.kinds.at("promise").creatable = true;
    KindSchema lantern;
    lantern.kind = "lantern";
    lantern.creatable = true;
    game.schema.kinds.emplace("lantern", lantern);
    const std::vector<ToolDef> tools = session_detail::tool_defs(game);
    CHECK(tools.size() >= 3 && tools[tools.size() - 3].name == "engine.create");
    if (tools.size() < 3) return;
    const ToolDef& create = tools[tools.size() - 3];
    CHECK(contains(create.input_schema, R"("enum":["lantern","person","promise"])"));
    CHECK(contains(create.description,
                   "The kinds you may make, with their values: lantern: no values; person: person.attitude "));
    CHECK(contains(create.description,
                   "person.voice (text); promise: promise.faded (boolean), promise.owed_to (reference, must be given), "
                   "promise.witnesses (list of references, at most 2 items), promise.words (text, at most 120 "
                   "characters, must be given)."));
}

// With no creatable kind, as in both samples, the tools are exactly those main sent before stage six's
// fourth brief (tests/session/expected/*.jsonl, written by main at cd50510), and then engine.look,
// which stage six's sixth brief offers always (BRIEF-S6-06, choice 8), and engine.narrate, which its
// tenth offers always (BRIEF-S6-10, choice 3).
void samples_send_the_same_tools() {
    const auto then_look = [](Lines lines, const Game& game) {
        const std::vector<ToolDef> tools = session_detail::tool_defs(game);
        Request look;
        look.system = "A system text, which takes the cache point, as every session's request has one.";
        if (tools.size() >= 2) look.tools.assign(tools.end() - 2, tools.end());
        const Lines sent = sent_tools(look);
        lines.insert(lines.end(), sent.begin(), sent.end());
        return lines;
    };
    const Game coterie = example_game("v5_coterie");
    CHECK_LINES(sent_tools(first_request(coterie)),
                then_look(lines_of(read_bytes("expected/coterie_tools.jsonl")), coterie));
    const Game sample = example_game("v5_sample");
    CHECK_LINES(sent_tools(first_request(sample)), then_look(lines_of(read_bytes("expected/sample_tools.jsonl")), sample));
    for (const Game* game : {&coterie, &sample}) {
        const std::vector<ToolDef> tools = session_detail::tool_defs(*game);
        CHECK(tools.size() >= 2 && tools[tools.size() - 2].name == "engine.look" &&
              tools.back().name == "engine.narrate");
        for (std::size_t i = 0; i + 2 < tools.size(); ++i) {
            CHECK(tools[i].name != "engine.create");
            CHECK(tools[i].input_schema.empty());
        }
    }
}

void made_by_the_tool() {
    const Game game = made_game();
    TempDir tmp("create_tool");
    const fs::path dir = tmp / "save";
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir);
    const std::string before = session.store().digest();
    model.push(ask({call("c1", "engine.create", create_args("person", "ilse", kIlseValues))}));
    push_narration(model, "She gives her name as Ilse.");
    Recorder r;
    const TurnResult turn = session.play_turn(kWren, "Who is she?", r.listener());

    CHECK(turn.call_results == std::vector<std::string>{R"({"ok":true,"id":"person.ilse"})"});
    CHECK_EQ(turn.applied_calls, 1);
    CHECK_EQ(turn.rejected_calls, 0);
    const std::vector<ToolResult> results = results_in(model.requests().back().messages.back());
    CHECK(results.size() == 1 && !results[0].is_error && results[0].call_id == "c1");

    // In the store, every value not given at its default.
    const Entity* ilse = session.store().find("person.ilse");
    CHECK(ilse != nullptr && ilse->kind == "person" && ilse->values.size() == 5);
    CHECK_EQ(integer_of(session.store(), "person.ilse", "attitude"), std::int64_t{0});
    CHECK_EQ(display_of(session.store(), "person.ilse", "notes"), std::string("\"\""));
    CHECK_EQ(display_of(session.store(), "person.ilse", "epithet"), std::string("\"the ferryman's widow\""));
    CHECK(session.store().digest() != before);

    // One create line, between the thinker's two usage lines, before the brief, the narrator's usage
    // line and the narration.
    CHECK_LINES(briefs_marked(log_lines(dir)),
                (Lines{player_line(1, kWren, "Who is she?"), kUsage, kIlseLine, kUsage, kBriefMark, kNarratorUsage,
                       narration_line("She gives her name as Ilse.")}));
    const LoadedSave saved = load_save(dir);
    CHECK(saved.snapshot.entities.count("person.ilse") == 1);
    CHECK_EQ(saved.snapshot.log_position, saved.records.size());

    // on_create once, with every value; on_operation not at all.
    CHECK_LINES(r.lines, (Lines{"create person.ilse (person) attitude=0 epithet=\"the ferryman's widow\" "
                                "notes=\"\" pronoun=\"she\" voice=\"slow and dry\""}));
    CHECK_EQ(r.created.size(), std::size_t{1});
    if (r.created.size() == 1) {
        CHECK(r.created[0].type == OpType::Create);
        CHECK_EQ(r.created[0].entity, std::string("person.ilse"));
        CHECK(r.created[0].values == ilse->values);
    }

    // The next turn lists her among the entities made since the session began, by her epithet
    // (BRIEF-S6-06).
    push_narration(model, "The water is still.");
    session.play_turn(kAsh, "I watch her.");
    CHECK(contains(fresh_of(model.requests().back()),
                   "\n## Made since the session began\n- person.ilse: the ferryman's widow\n"));
}

}  // namespace

int main() {
    run("offered_last_with_its_schema", offered_last_with_its_schema);
    run("every_creatable_kind_listed", every_creatable_kind_listed);
    run("samples_send_the_same_tools", samples_send_the_same_tools);
    run("made_by_the_tool", made_by_the_tool);
    return test_result();
}
