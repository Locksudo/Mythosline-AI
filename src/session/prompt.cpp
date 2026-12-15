// What the model is sent besides the conversation (the system text, the tools and a turn's opening
// block), what a summary call is sent, and the cautious estimate of their size (BRIEF-S2-05). The
// players, the marks on values some player may not see, and whispers are BRIEF-S4-04's; the
// engine.create tool is BRIEF-S6-04's.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <json.hpp>

#include "session_detail.hpp"

namespace engine::session_detail {

namespace {

const char* const kHowToAct =
    "Narrate in your own words. Anything the rules decide, you ask the engine to do with a tool call; "
    "never invent dice or results. If a tool call is rejected, read the reason and try again or narrate "
    "around it.";

// Follows kHowToAct (D-034): the state now replaces the start, and both win over the summary.
const char* const kStateWins =
    " The state given at the start of each turn replaces any value above that it names, and the story so far is a "
    "summary in your own words: where it disagrees with the state, the state is right.";

const char* const kNothingYet = "(Nothing yet: every earlier turn follows in full.)";
const char* const kNothingChanged = "(Nothing has changed since the session began.)";

const char* const kFoldInstructions =
    "Fold the turns below into the story so far. Write the new story so far in a few short paragraphs, in the past "
    "tense: who did what, what was agreed, promised, learned or left unresolved. Leave out dice, numbers and any value "
    "the engine keeps in the state; they are given to you exactly every turn. Do not call any tool. Reply with the new "
    "story so far and nothing else.";
const char* const kNothingFoldedYet = "(Nothing yet.)";

// Follows kFoldInstructions in group play.
const char* const kFoldWhispers =
    " A whisper was heard by one player alone: if the story so far keeps what was whispered, say who heard it.";

const char* const kSetValueIntro =
    "Set a value that no rule decides, as you judge the story calls for, such as a character's attitude. "
    "Give the entity's ID in 'entity', the value's name in 'value', and the new value written out in "
    "'to', such as 2, true or wary. The values you may set: ";

const char* const kWhisperIntro =
    "Tell one player something privately, such as what only their character perceives: only the player of the "
    "character named in 'player' hears it. Give a player character's ID in 'player' and what you tell them in "
    "'text'. The player characters: ";

const char* const kCreateIntro =
    "Make a new entity that the story needs kept, such as someone it introduces. Give its kind in 'kind'; a name "
    "for it in 'name', in lower-case letters, digits and underscores, starting with a letter, that no entity has "
    "yet (the new entity's ID is <kind>.<name>); and its values in 'values', an object from each value's name to "
    "the value, such as 2, true, a text, an entity's ID or a list of these. A value left out takes its default; one "
    "marked \"must be given\" has no default. The kinds you may make, with their values: ";

// The players section of the system text (design sections 16 and 17). In group play the players
// line is "<n> players play, one character each: <IDs>" + kLinesBegin + <first ID> + kHeardByAll.
const char* const kLinesBegin = ". Each player's line begins with the ID of the character who speaks it, such as \"";
const char* const kHeardByAll = ": I wait.\" Everything you narrate is heard by every player.";
const char* const kSecrets =
    "A value marked \"(seen by ...)\" is a secret from every player the mark does not name: never reveal it in "
    "narration to a player who may not see it.";
const char* const kWhisperLine =
    "To tell one player something privately, call engine.whisper: only that player hears it.";

// The IDs joined as "a", "a and b", "a, b and c".
std::string ids_text(const std::vector<std::string>& ids) {
    std::string out;
    for (std::size_t i = 0; i < ids.size(); ++i) {
        if (i > 0) out += i + 1 == ids.size() ? " and " : ", ";
        out += ids[i];
    }
    return out;
}

// The mark of the value `name` of `e` (design section 17): "" when every player character's player
// may see it, or when it has no declaration; else who may.
std::string mark_of(const Game& game, const Entity& e, const std::string& name) {
    const ValueDecl* decl = game.schema.find(e.kind, name);
    if (decl == nullptr) return "";
    const std::vector<std::string> viewers = viewers_of(game, decl->audience, e.id);
    if (viewers.size() >= game.players.size()) return "";
    if (viewers.empty()) return "(seen by the Storyteller only)";
    if (viewers.size() == 1) return "(seen by " + viewers.front() + "'s player only)";
    return "(seen by the players of " + ids_text(viewers) + " only)";
}

// "<prefix><name> = <to_display>\n" for the value `name` of `e`, with its mark, if any, after a space.
void append_value(std::string& out, const Game& game, const std::string& prefix, const Entity& e,
                  const std::string& name, const Value& value) {
    out += prefix;
    out += name;
    out += " = ";
    out += to_display(value);
    const std::string mark = mark_of(game, e, name);
    if (!mark.empty()) {
        out += ' ';
        out += mark;
    }
    out += '\n';
}

// Every value of `e`, in name order, as append_value writes it.
void append_values(std::string& out, const Game& game, const std::string& prefix, const Entity& e) {
    for (const auto& [name, value] : e.values) append_value(out, game, prefix, e, name, value);
}

// Whether any value of Game::entities is marked.
bool any_marked(const Game& game) {
    for (const Entity& e : game.entities) {
        for (const auto& [name, value] : e.values) {
            if (!mark_of(game, e, name).empty()) return true;
        }
    }
    return false;
}

// `text` as it is, then a line break unless it already ends in one, so that every line ends in '\n'.
void append_body(std::string& out, const std::string& text) {
    out += text;
    if (text.empty() || text.back() != '\n') out += '\n';
}

// The entity of Game::entities (sorted by ID) with this ID, or null.
const Entity* initial_entity(const Game& game, const std::string& id) {
    const auto at = std::lower_bound(game.entities.begin(), game.entities.end(), id,
                                     [](const Entity& e, const std::string& key) { return e.id < key; });
    return at != game.entities.end() && at->id == id ? &*at : nullptr;
}

// "integer from -3 to 3", "integer, at least 0", "boolean" and so on.
std::string describe(const ValueDecl& decl) {
    std::string out = kind_name(decl.kind);
    if (decl.kind != ValueKind::Integer) return out;
    if (decl.min && decl.max) return out + " from " + std::to_string(*decl.min) + " to " + std::to_string(*decl.max);
    if (decl.min) return out + ", at least " + std::to_string(*decl.min);
    if (decl.max) return out + ", at most " + std::to_string(*decl.max);
    return out;
}

// What a value of a kind engine.create makes holds: as describe() gives it, with a list's kind of
// item, its size limit, and "must be given" when it has no default, such as "text, at most 80
// characters" or "list of references, at most 2 items".
std::string describe_made(const ValueDecl& decl) {
    std::string out = describe(decl);
    if (decl.kind == ValueKind::List && decl.items) out += std::string(" of ") + kind_name(*decl.items) + "s";
    if (decl.max_length) out += ", at most " + std::to_string(*decl.max_length) + " characters";
    if (decl.max_items) out += ", at most " + std::to_string(*decl.max_items) + " items";
    if (!decl.default_value) out += ", must be given";
    return out;
}

// engine.create's input schema (D-099): `kind`, one of the creatable kinds in byte order; `name`;
// and `values`, an object, which a list of parameters cannot describe. All three are required.
std::string create_schema(const std::vector<std::string>& kinds) {
    using ojson = nlohmann::ordered_json;
    const auto typed = [](const char* type) {
        ojson j = ojson::object();
        j["type"] = type;
        return j;
    };
    ojson kind = typed("string");
    kind["enum"] = kinds;
    ojson properties = ojson::object();
    properties["kind"] = std::move(kind);
    properties["name"] = typed("string");
    properties["values"] = typed("object");
    ojson schema = typed("object");
    schema["properties"] = std::move(properties);
    schema["required"] = ojson::array({"kind", "name", "values"});
    schema["additionalProperties"] = false;
    return schema.dump();
}

ValueDecl parameter(std::string name, ValueKind kind) {
    ValueDecl decl;
    decl.name = std::move(name);
    decl.kind = kind;
    return decl;
}

}  // namespace

bool is_writable(const ValueDecl& decl) {
    return decl.storyteller && decl.kind != ValueKind::List;
}

bool is_group(const Game& game) {
    return game.players.size() >= 2;
}

bool is_player(const Game& game, std::string_view id) {
    return std::find(game.players.begin(), game.players.end(), id) != game.players.end();
}

std::string sent_line(const Game& game, const std::string& player, const std::string& line) {
    return is_group(game) ? player + ": " + line : line;
}

Whispers whispers_of(const std::vector<PlayedTurn>& transcript, std::size_t from, std::size_t to) {
    Whispers out;
    for (std::size_t i = from; i < to && i < transcript.size(); ++i) {
        out.insert(out.end(), transcript[i].whispers.begin(), transcript[i].whispers.end());
    }
    return out;
}

std::string system_text(const Game& game) {
    std::string out = game.storyteller;
    out += "\n\n## The setting when the session began\n";
    for (const Entity& e : game.entities) append_values(out, game, e.id + ".", e);
    out += "\n## How to act\n";
    out += kHowToAct;
    out += kStateWins;
    out += '\n';

    out += "\n## The players\n";
    if (is_group(game)) {
        out += std::to_string(game.players.size());
        out += " players play, one character each: ";
        out += ids_text(game.players);
        out += kLinesBegin;
        out += game.players.front();
        out += kHeardByAll;
    } else {
        out += "One player plays ";
        out += ids_text(game.players);
        out += '.';
    }
    out += '\n';
    if (any_marked(game)) {
        out += kSecrets;
        out += '\n';
    }
    if (is_group(game)) {
        out += kWhisperLine;
        out += '\n';
    }
    return out;
}

std::string opening_block(const Game& game, const Store& store, const std::string& scene, const std::string& summary,
                          const Whispers& whispers) {
    std::string out = "## Current scene: ";
    out += scene;
    out += '\n';
    if (const Entity* e = store.find(scene)) append_values(out, game, "", *e);
    out += "\n## The story so far\n";
    append_body(out, summary.empty() ? std::string(kNothingYet) : summary);
    out += "\n## The state now\n";
    bool changed = false;
    for (const std::string& id : store.ids()) {
        const Entity* now = store.find(id);
        if (now == nullptr) continue;
        const Entity* start = initial_entity(game, id);
        for (const auto& [name, value] : now->values) {
            if (start != nullptr) {
                const auto was = start->values.find(name);
                if (was != start->values.end() && was->second == value) continue;
            }
            append_value(out, game, id + ".", *now, name, value);
            changed = true;
        }
    }
    if (!changed) {
        out += kNothingChanged;
        out += '\n';
    }
    // Never as the model's own earlier narration, so that it does not learn to narrate them.
    out += whisper_section(whispers);
    return out;
}

std::string whisper_section(const Whispers& whispers) {
    std::string out;
    if (whispers.empty()) return out;
    out += "\n## Whispers in the turns below\n";
    for (const auto& [player, text] : whispers) {
        out += "To ";
        out += player;
        out += ": ";
        append_body(out, text);
    }
    return out;
}

std::string fold_prompt(const Game& game, const std::string& summary, const std::vector<PlayedTurn>& transcript,
                        std::size_t from, std::size_t count) {
    const bool group = is_group(game);
    std::string out = kFoldInstructions;
    if (group) out += kFoldWhispers;
    out += "\n\n## The story so far\n";
    append_body(out, summary.empty() ? std::string(kNothingFoldedYet) : summary);
    out += "\n## The turns to fold\n";
    for (std::size_t i = from; i < from + count && i < transcript.size(); ++i) {
        const PlayedTurn& turn = transcript[i];
        out += "### Turn ";
        out += std::to_string(i + 1);
        if (group) {
            out += "\nPlayer (";
            out += turn.player;
            out += "): ";
        } else {
            out += "\nPlayer: ";
        }
        append_body(out, turn.line);
        out += "Storyteller: ";
        append_body(out, turn.narration.empty() ? std::string(kNoNarration) : turn.narration);
        if (!group) continue;
        for (const auto& [player, text] : turn.whispers) {
            out += "Whispered to ";
            out += player;
            out += ": ";
            append_body(out, text);
        }
    }
    return out;
}

std::vector<ToolDef> tool_defs(const Game& game) {
    std::vector<ToolDef> tools;
    for (const auto& [id, action] : game.actions) {
        ToolDef tool;
        tool.name = id;
        tool.description = action.description;
        for (const auto& [name, decl] : action.params) tool.params.push_back(decl);
        tools.push_back(std::move(tool));
    }

    std::string writable;
    for (const auto& [kind, schema] : game.schema.kinds) {
        for (const auto& [name, decl] : schema.values) {
            if (!is_writable(decl)) continue;
            if (!writable.empty()) writable += ", ";
            writable += kind + "." + name + " (" + describe(decl) + ")";
        }
    }
    if (!writable.empty()) {
        ToolDef tool;
        tool.name = std::string(kSetValue);
        tool.description = kSetValueIntro + writable + ".";
        tool.params.push_back(parameter("entity", ValueKind::Reference));
        tool.params.push_back(parameter("value", ValueKind::Text));
        tool.params.push_back(parameter("to", ValueKind::Text));
        tools.push_back(std::move(tool));
    }

    if (is_group(game)) {
        ToolDef tool;
        tool.name = std::string(kWhisper);
        tool.description = kWhisperIntro + ids_text(game.players) + ".";
        tool.params.push_back(parameter("player", ValueKind::Reference));
        tool.params.push_back(parameter("text", ValueKind::Text));
        tools.push_back(std::move(tool));
    }

    // Last, so that the tools offered before stage six keep their order (BRIEF-S6-04).
    std::vector<std::string> creatable;
    std::string made;
    for (const auto& [kind, schema] : game.schema.kinds) {
        if (!schema.creatable) continue;
        creatable.push_back(kind);
        if (!made.empty()) made += "; ";
        made += kind + ": ";
        if (schema.values.empty()) made += "no values";
        bool first = true;
        for (const auto& [name, decl] : schema.values) {
            if (!first) made += ", ";
            first = false;
            made += kind + "." + name + " (" + describe_made(decl) + ")";
        }
    }
    if (!creatable.empty()) {
        ToolDef tool;
        tool.name = std::string(kCreate);
        tool.description = kCreateIntro + made + ".";
        tool.input_schema = create_schema(creatable);
        tools.push_back(std::move(tool));
    }
    return tools;
}

std::int64_t estimate_bytes(std::size_t bytes) {
    return static_cast<std::int64_t>(bytes / 3 + (bytes % 3 != 0 ? 1 : 0));
}

std::int64_t estimate(std::string_view text) {
    return estimate_bytes(text.size());
}

std::int64_t estimate(const std::vector<Message>& messages) {
    std::int64_t total = 0;
    for (const Message& m : messages) {
        for (const Block& block : m.blocks) {
            if (const auto* text = std::get_if<TextBlock>(&block)) total += estimate(text->text);
        }
    }
    return total;
}

std::int64_t estimate(const std::vector<ToolDef>& tools) {
    std::int64_t total = 0;
    for (const ToolDef& tool : tools) {
        total += 50 + estimate(tool.name) + estimate(tool.description) + estimate(tool.input_schema);
    }
    return total;
}

}  // namespace engine::session_detail
