// What the model is sent besides the conversation (the system text, the tools and the part sent
// fresh each turn), what a summary call is sent, and the cautious estimate of their size
// (BRIEF-S2-05). The players, the marks on values some player may not see, and whispers are
// BRIEF-S4-04's; the engine.create tool is BRIEF-S6-04's; the index in the system text, the cards
// and the index lines in the fresh part, and the engine.look tool are BRIEF-S6-06's; how the thinker
// is told to act beside a narrator, and engine.narrate's place last among the tools, are BRIEF-S6-10's.
// An index and a "made since" for each session, the last session's record in the fresh part, and the
// opening and closing turns' lines are BRIEF-S6-13's. The sentence on corrections, the line that tells
// of one and what a replay's thinker is told are BRIEF-S6-14's.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <json.hpp>

#include "session_detail.hpp"

namespace engine::session_detail {

namespace {

// The first part of "## How to act" (BRIEF-S6-10, choice 12): the thinker runs the game and a
// narrator writes what the players read. What the brief is given of a hidden action, and what it must
// never hold, are BRIEF-S7-07's (D-111).
const char* const kHowToAct =
    "You run the game, and a narrator writes what the players read. Anything the rules decide, ask the engine for "
    "with a tool call; never invent dice or results. If a tool call is rejected, read the reason and try again or "
    "work around it. No player reads your own text. When the turn's other calls are done, call engine.narrate once, "
    "with the brief: the narrator sees the brief and nothing else, so give it everything the narration needs and "
    "nothing a player must not learn. The engine adds to the brief the result of each action that every player may "
    "see, and of no other: for a hidden one, write only what the players' characters would notice. Never write into "
    "the brief words, choices or feelings for a player's character beyond what their own player's line gives, nor a "
    "secret that the players' characters do not know. Write no rules brackets, asides or status block.";

// Follows kHowToAct after a space (BRIEF-S6-06, choice 7; D-077): the cards win over the summary,
// and the rest is found by look-up.
const char* const kCardsWin =
    "Each turn begins with the cards of the current scene, of everyone and everything it names, and of every player "
    "character, written by the engine from the game's state, so they are exact: where the story so far disagrees "
    "with a card, the card is right. Everything else is one line of the index, or of the entities made since the "
    "session began: call engine.look with an entity's ID, or with words, to read its card. A look-up that finds "
    "nothing means only that nothing was found under those words, not that the thing does not exist.";

const char* const kNothingYet = "(Nothing yet: every earlier turn follows in full.)";
const char* const kNothingMade = "(Nothing yet.)";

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

const char* const kLookIntro =
    "Read cards: give an entity's ID in 'id' for its card, or words in 'words' for the cards of every entity whose "
    "ID, index line or aliases hold all of the words, whatever their case (at most 20). Give one or the other, not "
    "both. A look-up changes nothing. Finding nothing means only that nothing was found under those words, not that "
    "the thing does not exist.";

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

// Whether some value of Game::entities is one that some player may not see by its audience (design
// section 17): when one is, the players section says how to keep a secret, as it has from stage four.
bool any_marked(const Game& game) {
    for (const Entity& e : game.entities) {
        for (const auto& [name, value] : e.values) {
            const ValueDecl* decl = game.schema.find(e.kind, name);
            if (decl == nullptr) continue;
            if (viewers_of(game, decl->audience, e.id).size() < game.players.size()) return true;
        }
    }
    return false;
}

// `text` as it is, then a line break unless it already ends in one, so that every line ends in '\n'.
void append_body(std::string& out, const std::string& text) {
    out += text;
    if (text.empty() || text.back() != '\n') out += '\n';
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

// engine.look's input schema (BRIEF-S6-06, choice 8): `id`, a string, or `words`, an array of
// strings; neither is required, and nothing else is allowed.
std::string look_schema() {
    using ojson = nlohmann::ordered_json;
    ojson id = ojson::object();
    id["type"] = "string";
    ojson item = ojson::object();
    item["type"] = "string";
    ojson words = ojson::object();
    words["type"] = "array";
    words["items"] = std::move(item);
    ojson properties = ojson::object();
    properties["id"] = std::move(id);
    properties["words"] = std::move(words);
    ojson schema = ojson::object();
    schema["type"] = "object";
    schema["properties"] = std::move(properties);
    schema["additionalProperties"] = false;
    return schema.dump();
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
    return is_group(game) && !player.empty() ? player + ": " + line : line;
}

Whispers whispers_of(const std::vector<PlayedTurn>& transcript, std::size_t from, std::size_t to) {
    Whispers out;
    for (std::size_t i = from; i < to && i < transcript.size(); ++i) {
        out.insert(out.end(), transcript[i].whispers.begin(), transcript[i].whispers.end());
    }
    return out;
}

std::string system_text(const Game& game, const Store* began) {
    std::string out = game.storyteller;
    out += "\n\n## How to act\n";
    out += kHowToAct;
    out += ' ';
    out += kCardsWin;
    if (game.session) {
        out += ' ';
        out += kSessionTurns;
    }
    out += ' ';
    out += kCorrectionsSentence;  // BRIEF-S6-14, choice 7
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

    // The index as the session began: the store just before its opening line, or the save's start
    // (BRIEF-S6-13, choice 6).
    out += "\n## The index\n";
    if (began == nullptr) {
        for (const Entity& e : game.entities) out += index_line(game, e);
    } else {
        for (const std::string& id : began->ids()) {
            if (const Entity* e = began->find(id)) out += index_line(game, *e);
        }
    }
    return out;
}

std::set<std::string> initial_ids(const Game& game) {
    std::set<std::string> out;
    for (const Entity& e : game.entities) out.insert(e.id);
    return out;
}

std::string closing_line(const Game& game) {
    const std::string kind = game.session ? game.session->record : std::string();
    return "(The session closes, and no player has spoken. Close it: give out what the session earned, move "
           "offstage threads on, mark to fade each entity made in this session that is not worth carrying forward, "
           "and make this session's record with engine.create, of kind " +
           kind + ", from the story so far. Then hand over the brief.)";
}

std::string session_action_text(const std::string& action, bool opening, const std::string& outcome) {
    return "The engine ran " + action + (opening ? " as the session opens: " : " as the session closes: ") + outcome;
}

std::string fresh_part(const Game& game, const Store& store, const std::string& scene,
                       const std::set<std::string>& began, const std::string& summary, const Whispers& whispers,
                       const std::vector<std::string>& told, const std::string& record) {
    std::string out = "## Current scene: ";
    out += scene;
    out += "\n\n## Present\n";
    const Citations cited = citations_of(store);
    for (const std::string& id : present(game, store, scene)) {
        out += card(game, store, *store.find(id), cited);
        out += '\n';
    }
    out += "## Made since the session began\n";
    std::string made;
    for (const std::string& id : store.ids()) {
        if (began.count(id) != 0) continue;
        if (const Entity* e = store.find(id)) made += index_line(game, *e);
    }
    append_body(out, made.empty() ? std::string(kNothingMade) : made);
    out += "\n## The story so far\n";
    append_body(out, summary.empty() ? std::string(kNothingYet) : summary);
    // In an opening turn, the card of the last session's record (BRIEF-S6-13, choice 3).
    if (const Entity* last = record.empty() ? nullptr : store.find(record)) {
        out += "\n## The last session's record\n";
        out += card(game, store, *last, cited);
    }
    // Never as the model's own earlier narration, so that it does not learn to narrate them.
    out += whisper_section(whispers);
    // Last, what the Storyteller has not yet been told of: the narration check's flags (BRIEF-S6-12).
    out += told_section(told);
    return out;
}

std::string told_section(const std::vector<std::string>& told) {
    std::string out;
    if (told.empty()) return out;
    out += "\n## Told since the last turn\n";
    for (const std::string& line : told) {
        out += "- ";
        out += line;
        out += '\n';
    }
    return out;
}

std::string correction_told_line(int turn, const std::string& by, const std::string& note, bool rewrite) {
    return "Turn " + std::to_string(turn) + ": corrected by " + by + (rewrite ? " (the turn was played again)" : "") +
           ": " + note;
}

std::string played_again_section(const std::string& by, const std::string& note) {
    std::string out = "\n## This turn is being played again\n";
    out += by;
    out += " corrected it: ";
    append_body(out, note);
    out += "Play it again from the same line, putting right what the note says. The dice will fall as they fell "
           "before.\n";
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
        if (turn.player.empty()) {
            // An opening or closing turn: its instruction line alone (BRIEF-S6-13, choice 5).
            out += '\n';
        } else if (group) {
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

    // Always (BRIEF-S6-06, choice 8).
    ToolDef look;
    look.name = std::string(kLook);
    look.description = kLookIntro;
    look.input_schema = look_schema();
    tools.push_back(std::move(look));

    // Always, and last of all, after engine.look (BRIEF-S6-10, choice 3).
    tools.push_back(narrate_tool());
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
