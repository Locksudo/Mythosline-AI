// Cards, who is present, the index and the look-up (BRIEF-S6-06; design section 14, D-077): what
// the engine writes out from the store for the model each turn, and what engine.look finds. None of
// it changes the store, and none of it knows anything of a rules system: which values give an
// index line, a pronoun, a voice or an alias, and which entities a scene names, are the
// experience's data.
#include <algorithm>
#include <cstddef>
#include <map>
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

using json = nlohmann::json;

const char* const kNotAnObject = "the arguments are not a JSON object";
const char* const kGiveEither = "give either 'id' or 'words'";
const char* const kIdNotText = "parameter 'id': expected a text";
const char* const kWordsNotTexts = "parameter 'words': expected a list of texts";
const char* const kNoWords = "parameter 'words': give at least one word";
const char* const kNothingFound = "nothing found under: ";

// The most cards one look-up returns (choice 9), and the longest index line's text (choice 3).
constexpr std::size_t kMostCards = 20;
constexpr std::size_t kIndexCharacters = 120;

// The IDs joined as "a", "a and b", "a, b and c".
std::string ids_text(const std::vector<std::string>& ids) {
    std::string out;
    for (std::size_t i = 0; i < ids.size(); ++i) {
        if (i > 0) out += i + 1 == ids.size() ? " and " : ", ";
        out += ids[i];
    }
    return out;
}

// Stage four's mark (design section 17) for a value that the players `viewers` may see, some but not
// every player: "(seen by X's player only)" or "(seen by the players of X and Y only)".
std::string mark(const std::vector<std::string>& viewers) {
    if (viewers.size() == 1) return "(seen by " + viewers.front() + "'s player only)";
    return "(seen by the players of " + ids_text(viewers) + " only)";
}

// The names of `e`'s values in the order a card writes them: the value its kind names as
// `pronoun`, then `voice`, then the rest in the schema's order; any the schema's order does not
// hold follow by name (a built game has none).
std::vector<std::string> card_order(const Game& game, const Entity& e) {
    std::vector<std::string> names;
    const auto add = [&](const std::string& name) {
        if (name.empty() || e.values.count(name) == 0) return;
        if (std::find(names.begin(), names.end(), name) != names.end()) return;
        names.push_back(name);
    };
    const auto kind = game.schema.kinds.find(e.kind);
    if (kind != game.schema.kinds.end()) {
        add(kind->second.pronoun);
        add(kind->second.voice);
        for (const std::string& name : kind->second.order) add(name);
    }
    for (const auto& [name, value] : e.values) add(name);
    return names;
}

// Each entity `v` refers to, a reference or a list of references, in order.
template <typename F>
void each_reference(const Value& v, F&& f) {
    if (const auto* ref = std::get_if<Ref>(&v.data)) {
        f(ref->id);
    } else if (const auto* list = std::get_if<List>(&v.data)) {
        for (const Value& item : *list) {
            if (const auto* r = std::get_if<Ref>(&item.data)) f(r->id);
        }
    }
}

bool is_ascii_space(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f' || c == '\r';
}

// The 32 ASCII punctuation characters, as the C locale's ispunct has them.
bool is_ascii_punctuation(unsigned char c) {
    return (c >= 0x21 && c <= 0x2F) || (c >= 0x3A && c <= 0x40) || (c >= 0x5B && c <= 0x60) ||
           (c >= 0x7B && c <= 0x7E);
}

// The text of `e`'s value `name`, if it is a text; null otherwise.
const std::string* text_value(const Entity& e, const std::string& name) {
    if (name.empty()) return nullptr;
    const auto found = e.values.find(name);
    if (found == e.values.end()) return nullptr;
    return std::get_if<std::string>(&found->second.data);
}

// Every word `e` is found under (choice 9): those of its ID, of its index value, and of each of its
// values declared `alias = true`, a text or a list of texts.
std::set<std::string> words_of_entity(const Game& game, const Entity& e) {
    std::set<std::string> out;
    const auto add = [&out](std::string_view text) {
        for (std::string& word : words_of(text)) out.insert(std::move(word));
    };
    add(e.id);
    const auto kind = game.schema.kinds.find(e.kind);
    if (kind == game.schema.kinds.end()) return out;
    if (const std::string* index = text_value(e, kind->second.index)) add(*index);
    for (const auto& [name, value] : e.values) {
        const auto decl = kind->second.values.find(name);
        if (decl == kind->second.values.end() || !decl->second.alias) continue;
        if (const auto* text = std::get_if<std::string>(&value.data)) {
            add(*text);
        } else if (const auto* list = std::get_if<List>(&value.data)) {
            for (const Value& item : *list) {
                if (const auto* t = std::get_if<std::string>(&item.data)) add(*t);
            }
        }
    }
    return out;
}

// `text` with each line break (CR LF, LF or CR) as one space.
std::string on_one_line(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\r') {
            if (i + 1 < text.size() && text[i + 1] == '\n') ++i;
            out += ' ';
        } else if (text[i] == '\n') {
            out += ' ';
        } else {
            out += text[i];
        }
    }
    return out;
}

// `text` cut after its `most`th character (code point), with "…" added when it is cut.
std::string cut(const std::string& text, std::size_t most) {
    std::size_t characters = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        if ((c & 0xC0) == 0x80) continue;  // a continuation byte, part of the character before
        if (characters == most) return text.substr(0, i) + "\xE2\x80\xA6";
        ++characters;
    }
    return text;
}

}  // namespace

Citations citations_of(const Store& store) {
    std::map<std::string, std::set<std::string>> found;
    for (const std::string& id : store.ids()) {
        const Entity* e = store.find(id);
        if (e == nullptr) continue;
        for (const auto& [name, value] : e->values) {
            each_reference(value, [&](const std::string& to) {
                if (to != id) found[to].insert(id);
            });
        }
    }
    Citations out;
    for (auto& [to, from] : found) out.emplace(to, std::vector<std::string>(from.begin(), from.end()));
    return out;
}

std::string card(const Game& game, const Store& store, const Entity& e, const Citations& cited) {
    std::string out = "### " + e.id + "\n";
    std::string secret;  // the values no player may see
    for (const std::string& name : card_order(game, e)) {
        std::string line = name + " = " + to_display(e.values.at(name));
        const std::vector<std::string> viewers = viewers_of_value(game, store, e, name);
        if (viewers.empty()) {
            secret += line + "\n";
            continue;
        }
        if (viewers.size() < game.players.size()) line += " " + mark(viewers);
        out += line + "\n";
    }
    if (!secret.empty()) out += "Storyteller only:\n" + secret;
    const auto by = cited.find(e.id);
    if (by != cited.end() && !by->second.empty()) {
        out += "Cited by: ";
        for (std::size_t i = 0; i < by->second.size(); ++i) {
            if (i > 0) out += ", ";
            out += by->second[i];
        }
        out += '\n';
    }
    return out;
}

std::vector<std::string> present(const Game& game, const Store& store, const std::string& scene) {
    std::vector<std::string> out;
    const auto add = [&](const std::string& id) {
        if (store.find(id) == nullptr) return;
        if (std::find(out.begin(), out.end(), id) != out.end()) return;
        out.push_back(id);
    };
    add(scene);
    if (const Entity* e = store.find(scene)) {
        for (const std::string& name : card_order(game, *e)) each_reference(e->values.at(name), add);
    }
    for (const std::string& player : game.players) add(player);
    return out;
}

std::string index_line(const Game& game, const Entity& e) {
    std::string out;
    const auto kind = game.schema.kinds.find(e.kind);
    const KindSchema* schema = kind != game.schema.kinds.end() ? &kind->second : nullptr;
    if (schema != nullptr && !schema->indexed) return out;
    if (schema != nullptr && !schema->fade.empty()) {
        const auto faded = e.values.find(schema->fade);
        if (faded != e.values.end()) {
            const auto* b = std::get_if<bool>(&faded->second.data);
            if (b != nullptr && *b) return out;
        }
    }
    out = "- " + e.id;
    const std::string text = index_text(game, e);
    if (!text.empty()) out += ": " + text;
    out += '\n';
    return out;
}

std::string index_text(const Game& game, const Entity& e) {
    const auto kind = game.schema.kinds.find(e.kind);
    if (kind == game.schema.kinds.end()) return "";
    const std::string* text = text_value(e, kind->second.index);
    if (text == nullptr || text->empty()) return "";
    return cut(on_one_line(*text), kIndexCharacters);
}

std::vector<std::string> words_of(std::string_view text) {
    std::vector<std::string> out;
    std::string word;
    for (const char ch : text) {
        const auto c = static_cast<unsigned char>(ch);
        if (is_ascii_space(c) || is_ascii_punctuation(c)) {
            if (!word.empty()) out.push_back(std::move(word));
            word.clear();
            continue;
        }
        word += c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : ch;
    }
    if (!word.empty()) out.push_back(std::move(word));
    return out;
}

std::string read_look(const std::string& args_json, bool& by_id, std::string& id, std::vector<std::string>& words) {
    json obj;
    try {
        obj = json::parse(args_json);
    } catch (const json::exception&) {
        return kNotAnObject;
    }
    if (!obj.is_object()) return kNotAnObject;
    for (auto it = obj.begin(); it != obj.end(); ++it) {  // json keeps keys sorted: byte order
        if (it.key() != "id" && it.key() != "words") return "unknown parameter '" + it.key() + "'";
    }
    const bool has_id = obj.contains("id");
    if (has_id == obj.contains("words")) return kGiveEither;
    by_id = has_id;
    if (has_id) {
        const json& given = obj.at("id");
        if (!given.is_string()) return kIdNotText;
        id = given.get<std::string>();
        return "";
    }
    const json& given = obj.at("words");
    if (!given.is_array()) return kWordsNotTexts;
    std::vector<std::string> texts;
    for (const json& item : given) {
        if (!item.is_string()) return kWordsNotTexts;
        texts.push_back(item.get<std::string>());
    }
    bool any = false;
    for (const std::string& text : texts) any = any || !words_of(text).empty();
    if (!any) return kNoWords;
    words = std::move(texts);
    return "";
}

std::string look_text(const Game& game, const Store& store, bool by_id, const std::string& id,
                      const std::vector<std::string>& words) {
    std::vector<const Entity*> found;
    if (by_id) {
        if (const Entity* e = store.find(id)) found.push_back(e);
    } else {
        std::set<std::string> wanted;
        for (const std::string& text : words) {
            for (std::string& word : words_of(text)) wanted.insert(std::move(word));
        }
        for (const std::string& each : store.ids()) {  // byte order of ID
            const Entity* e = store.find(each);
            if (e == nullptr) continue;
            const std::set<std::string> has = words_of_entity(game, *e);
            if (std::includes(has.begin(), has.end(), wanted.begin(), wanted.end())) found.push_back(e);
        }
    }

    if (found.empty()) {
        std::string under;
        if (by_id) {
            under = id;
        } else {
            for (std::size_t i = 0; i < words.size(); ++i) {
                if (i > 0) under += ' ';
                under += words[i];
            }
        }
        return kNothingFound + under;
    }
    const Citations cited = citations_of(store);
    std::string out;
    for (std::size_t i = 0; i < found.size() && i < kMostCards; ++i) {
        out += card(game, store, *found[i], cited);
        out += '\n';
    }
    if (found.size() > kMostCards) out += "and " + std::to_string(found.size() - kMostCards) + " more\n";
    return out;
}

}  // namespace engine::session_detail
