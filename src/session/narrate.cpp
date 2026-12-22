// The thinker's brief and the narrator (BRIEF-S6-10; design section 10, D-081): the engine.narrate
// tool and its checks, the brief the engine writes from the store, the turn and the thinker's
// fields, and the narrator's system text. None of it changes the store, and none of it knows
// anything of a rules system: which values give a scene's line, a pronoun or a voice are the
// experience's data.
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <json.hpp>

#include "session_detail.hpp"

namespace engine::session_detail {

namespace {

using json = nlohmann::json;
using ojson = nlohmann::ordered_json;

// The description of engine.narrate, exactly as choice 3 gives it.
const char* const kNarrateIntro =
    "Hand over this turn's brief, once, after every other call of the turn: the narrator writes what the players "
    "read from the brief alone and sees nothing else. 'beat': what happens, in notes rather than prose. 'spoken': "
    "each line spoken, as \"Name says: ...\", with what it means and any key phrase to be used word for word. "
    "'subtext': what lies under the surface, the only place the narrator may take an interpretation from. 'never': "
    "what the narration must never do or say. Nothing a player must not learn belongs in the brief.";

// The narrator's built-in instructions, exactly as choice 9 gives them, with the line that asks for
// plain text (BRIEF-S7-07), every line ending in '\n'.
const char* const kNarratorInstructions =
    "You are the narrator of a tabletop role-playing game. Write what the players read for this turn from the brief "
    "below, and from nothing else.\n"
    "\n"
    "- Put every spoken line in double quotes, and keep each key phrase the brief gives word for word.\n"
    "- Take an interpretation, of a look, a pause or a tone, only from Subtext.\n"
    "- Add nothing the brief does not give: no person, place, name, number or date, and no loyalty, debt, past, "
    "knowledge or want.\n"
    "- Never make a player's character speak, act, think or feel: end where their choice begins.\n"
    "- Write no rules brackets, no asides, no dice and no status block.\n"
    "- Write plain text: no asterisks, underscores or other marks for bold or italic type, and no headings or "
    "lists.\n"
    "- Do nothing that Never forbids.\n";

const char* const kNotAnObject = "the arguments are not a JSON object";

// The four parameters, in the order the input schema lists them.
const char* const kBeat = "beat";
const char* const kSpoken = "spoken";
const char* const kSubtext = "subtext";
const char* const kNever = "never";

// Spaces, tabs, carriage returns and line feeds: what "empty once spaces are trimmed" trims, the
// same set as the game builder's "empty text" (BRIEF-S6-08).
bool is_blank(std::string_view text) {
    return text.find_first_not_of(" \t\r\n") == std::string_view::npos;
}

std::string expected_text(const char* name) {
    return std::string("parameter '") + name + "': expected a text";
}

std::string expected_texts(const char* name) {
    return std::string("parameter '") + name + "': expected a list of texts";
}

std::string empty_item(const char* name) {
    return std::string("parameter '") + name + "': an item is empty";
}

// Reads the list `name` of `obj`, when it is given, into `out`. Returns "" or the reason.
std::string read_texts(const json& obj, const char* name, std::vector<std::string>& out) {
    const auto found = obj.find(name);
    if (found == obj.end()) return "";
    if (!found->is_array()) return expected_texts(name);
    for (const json& item : *found) {
        if (!item.is_string()) return expected_texts(name);
    }
    std::vector<std::string> texts;
    for (const json& item : *found) {
        std::string text = item.get<std::string>();
        if (is_blank(text)) return empty_item(name);
        texts.push_back(std::move(text));
    }
    out = std::move(texts);
    return "";
}

// `text`, then a line feed unless it already ends in one, so that every line ends in '\n'.
void append_line(std::string& out, const std::string& text) {
    out += text;
    if (text.empty() || text.back() != '\n') out += '\n';
}

// The text value `name` of `e`; empty when `name` is empty or `e` holds no such text.
std::string text_of_value(const Entity& e, const std::string& name) {
    if (name.empty()) return "";
    const auto found = e.values.find(name);
    if (found == e.values.end()) return "";
    const auto* text = std::get_if<std::string>(&found->second.data);
    return text != nullptr ? *text : std::string();
}

// One of the thinker's sections: its heading, then its text, or its items as "- <item>".
std::string text_section(const char* heading, const std::string& text) {
    std::string out = std::string(heading) + ":\n";
    append_line(out, text);
    return out;
}

std::string list_section(const char* heading, const std::vector<std::string>& items) {
    std::string out = std::string(heading) + ":\n";
    for (const std::string& item : items) append_line(out, "- " + item);
    return out;
}

}  // namespace

ToolDef narrate_tool() {
    const auto typed = [](const char* type) {
        ojson j = ojson::object();
        j["type"] = type;
        return j;
    };
    const auto texts = [&typed] {
        ojson j = typed("array");
        j["items"] = typed("string");
        return j;
    };
    ojson properties = ojson::object();
    properties[kBeat] = typed("string");
    properties[kSpoken] = texts();
    properties[kSubtext] = typed("string");
    properties[kNever] = texts();
    ojson schema = typed("object");
    schema["properties"] = std::move(properties);
    schema["required"] = ojson::array({kBeat});
    schema["additionalProperties"] = false;

    ToolDef tool;
    tool.name = std::string(kNarrate);
    tool.description = kNarrateIntro;
    tool.input_schema = schema.dump();
    return tool;
}

std::string read_narrate(const std::string& args_json, BriefFields& out) {
    json obj;
    try {
        obj = json::parse(args_json);
    } catch (const json::exception&) {
        return kNotAnObject;
    }
    if (!obj.is_object()) return kNotAnObject;
    for (auto it = obj.begin(); it != obj.end(); ++it) {  // json keeps keys sorted: byte order
        const std::string& key = it.key();
        if (key != kBeat && key != kSpoken && key != kSubtext && key != kNever) {
            return "unknown parameter '" + key + "'";
        }
    }
    if (!obj.contains(kBeat)) return "missing parameter 'beat'";
    for (const char* name : {kBeat, kSubtext}) {
        if (obj.contains(name) && !obj.at(name).is_string()) return expected_text(name);
    }
    BriefFields fields;
    fields.beat = obj.at(kBeat).get<std::string>();
    if (is_blank(fields.beat)) return "parameter 'beat': the beat is empty";
    if (obj.contains(kSubtext)) fields.subtext = obj.at(kSubtext).get<std::string>();
    if (std::string reason = read_texts(obj, kSpoken, fields.spoken); !reason.empty()) return reason;
    if (std::string reason = read_texts(obj, kNever, fields.never); !reason.empty()) return reason;
    out = std::move(fields);
    return "";
}

std::string brief_text(const Game& game, const Store& store, const std::string& scene, const std::string& line,
                       const AppliedResults& results, const BriefFields& fields) {
    std::string out = "Scene: " + scene;
    if (const Entity* e = store.find(scene)) {
        const std::string text = index_text(game, *e);
        if (!text.empty()) out += ": " + text;
    }
    out += '\n';

    // Every present entity whose kind's schema names a pronoun or a voice, with them as their texts.
    std::string present_lines;
    for (const std::string& id : present(game, store, scene)) {
        const Entity* e = store.find(id);
        if (e == nullptr) continue;
        const auto kind = game.schema.kinds.find(e->kind);
        if (kind == game.schema.kinds.end()) continue;
        const KindSchema& schema = kind->second;
        if (schema.pronoun.empty() && schema.voice.empty()) continue;
        std::vector<std::string> parts;
        for (const std::string* name : {&schema.pronoun, &schema.voice}) {
            std::string text = text_of_value(*e, *name);
            if (!text.empty()) parts.push_back(std::move(text));
        }
        present_lines += "- " + id;
        if (!parts.empty()) {
            present_lines += " (";
            for (std::size_t i = 0; i < parts.size(); ++i) {
                if (i > 0) present_lines += "; ";
                present_lines += parts[i];
            }
            present_lines += ')';
        }
        present_lines += '\n';
    }
    out += present_lines.empty() ? std::string("Present: none\n") : "Present:\n" + present_lines;

    append_line(out, "Player: " + line);

    if (results.empty()) {
        out += "Results: none\n";
    } else {
        out += "Results:\n";
        for (const auto& [action, result] : results) append_line(out, "- " + action + ": " + result);
    }

    // The thinker's fields, each section but the last followed by a blank line.
    std::vector<std::string> sections;
    sections.push_back(text_section("Beat", fields.beat));
    if (!fields.spoken.empty()) sections.push_back(list_section("Spoken", fields.spoken));
    if (!fields.subtext.empty()) sections.push_back(text_section("Subtext", fields.subtext));
    if (!fields.never.empty()) sections.push_back(list_section("Never", fields.never));
    out += '\n';
    for (std::size_t i = 0; i < sections.size(); ++i) {
        if (i > 0) out += '\n';
        out += sections[i];
    }
    return out;
}

std::string narrator_system(const Game& game) {
    std::string out = kNarratorInstructions;
    if (!game.narrator.empty()) {
        out += "\n## The table's style\n";
        out += game.narrator;
    }
    return out;
}

}  // namespace engine::session_detail
