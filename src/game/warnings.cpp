// find_warnings: the seven fixed warnings and the breaches of lint.toml's rules (design section 18,
// D-060). A warning marks something that is probably a mistake but does not stop the experience
// working; validate prints them, and --strict makes them fail its run. Five are stage five's; the
// last two, "names no entity" and "no pronoun", are stage six's (BRIEF-S6-17; D-091, items 9 and 17).
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <variant>
#include <vector>

#include "builder.hpp"
#include "engine/game.hpp"

namespace engine {
namespace {

constexpr std::string_view schema_kind = "schema";
constexpr std::string_view action_kind = "action";

std::string in_quotes(std::string_view text) {
    return "'" + std::string(text) + "'";
}

SourcePos at_file(const std::string& path) {
    return SourcePos{path, 1, 1};
}

// Spaces, tabs and line ends only, or nothing at all.
bool is_blank(std::string_view text) {
    return text.find_first_not_of(" \t\r\n") == std::string_view::npos;
}

// Every entity ID that `value` holds as a reference, itself or as an item of a list.
void references_in(const Value& value, std::set<std::string>& out) {
    if (const auto* ref = std::get_if<Ref>(&value.data)) {
        out.insert(ref->id);
    } else if (const auto* list = std::get_if<List>(&value.data)) {
        for (const Value& item : *list) references_in(item, out);
    }
}

// Lower-case ASCII letters, digits, underscores and dots: what a run of an ID-shaped word is made of.
bool in_run(char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
}

// A lower-case letter followed by lower-case letters, digits and underscores (section 7's names).
bool is_name(std::string_view text) {
    if (text.empty() || text.front() < 'a' || text.front() > 'z') return false;
    for (const char c : text) {
        if (c == '.' || !in_run(c)) return false;
    }
    return true;
}

// The file name of `path` without its extension: "marcus" for "characters/marcus.toml".
std::string_view stem_of(std::string_view path) {
    const std::size_t slash = path.rfind('/');
    std::string_view name = slash == std::string_view::npos ? path : path.substr(slash + 1);
    const std::size_t dot = name.rfind('.');
    return dot == std::string_view::npos ? name : name.substr(0, dot);
}

class Finder {
public:
    Finder(const Experience& exp, const Game& game, const std::set<std::string>& with_problems)
        : exp_(exp), game_(game), with_problems_(with_problems) {}

    std::vector<Warning> find() {
        // The two that look across the whole experience could be wrong while any file is left out.
        if (with_problems_.empty()) {
            unreferenced_entities();
            uncalled_actions();
        }
        unused_scripts();
        empty_texts();
        unowned_entries();
        names_no_entity();
        no_pronoun();
        for (const LintRule& rule : game_.lint_rules) apply(rule);
        std::sort(out_.begin(), out_.end(), [](const Warning& a, const Warning& b) {
            return std::tie(a.pos.file, a.pos.line, a.pos.column, a.message) <
                   std::tie(b.pos.file, b.pos.line, b.pos.column, b.message);
        });
        return std::move(out_);
    }

private:
    bool clean(const std::string& file) const {
        return with_problems_.count(file) == 0;
    }

    void add(const SourcePos& pos, std::string message) {
        out_.push_back(Warning{pos, std::move(message)});
    }

    // 1. Named by another file as a reference value or an item of a list of references, as `start`,
    // in `players`, as the entity `scene` keeps the current scene on (from stage six), or as the name
    // of a value a schema declares (a trait). A value an entity takes from its schema's default is
    // named by the schema file, not the entity's own.
    void unreferenced_entities() {
        std::set<std::string> named(game_.players.begin(), game_.players.end());
        named.insert(game_.start_scene);
        if (game_.scene) named.insert(game_.scene->of);
        for (const auto& [kind, schema] : game_.schema.kinds) {
            for (const auto& [name, decl] : schema.values) {
                if (name.find('.') != std::string::npos) named.insert(name);
                if (decl.default_value) references_in(*decl.default_value, named);
            }
        }
        for (const Entity& entity : game_.entities) {
            const Document* doc = exp_.find(entity.id);
            std::set<std::string> refs;
            for (const auto& [name, value] : entity.values) {
                if (doc != nullptr && doc->root.find(name) == nullptr) continue;  // the schema's default
                references_in(value, refs);
            }
            refs.erase(entity.id);
            named.insert(refs.begin(), refs.end());
        }
        for (const Document& doc : exp_.documents) {
            if (doc.role != FileRole::Entity || doc.kind == schema_kind || doc.kind == action_kind) continue;
            if (named.count(doc.id) == 0) add(at_file(doc.path), "nothing refers to this entity");
        }
    }

    // 3. validate reads the test cases only for this: each turn's canned replies, and in them the
    // action each `call` names (BRIEF-S1-09's format). Every other check of a test case is mythosline
    // test's.
    void uncalled_actions() {
        std::set<std::string, std::less<>> called;
        for (const Document& doc : exp_.documents) {
            if (doc.role != FileRole::TestCase) continue;
            const Node* turns = doc.root.find("turn");
            const auto* turn_list = turns == nullptr ? nullptr : std::get_if<NodeArray>(&turns->data);
            if (turn_list == nullptr) continue;
            for (const Node& turn : turn_list->items) {
                const auto* turn_table = std::get_if<NodeTable>(&turn.data);
                const Node* model = turn_table == nullptr ? nullptr : turn_table->find("model");
                const auto* replies = model == nullptr ? nullptr : std::get_if<NodeArray>(&model->data);
                if (replies == nullptr) continue;
                for (const Node& reply : replies->items) {
                    const auto* reply_table = std::get_if<NodeTable>(&reply.data);
                    const Node* call = reply_table == nullptr ? nullptr : reply_table->find("call");
                    if (call == nullptr) continue;
                    if (const auto* id = std::get_if<std::string>(&call->data)) called.insert(*id);
                }
            }
        }
        for (const auto& [id, action] : game_.actions) {
            if (called.count(id) != 0) continue;
            if (const Document* doc = exp_.find(id)) add(at_file(doc->path), "no test case calls this action");
        }
    }

    // 2.
    void unused_scripts() {
        std::set<std::string> used;
        for (const auto& [id, action] : game_.actions) used.insert(action.script);
        for (const auto& [path, text] : exp_.scripts) {
            if (clean(path) && used.count(path) == 0) add(at_file(path), "no action uses this script");
        }
    }

    // 4. Every entity file but a schema's, whose text is its declarations.
    void empty_texts() {
        for (const Document& doc : exp_.documents) {
            if (doc.role != FileRole::Entity || doc.kind == schema_kind || !clean(doc.path)) continue;
            for (const Node& value : doc.root.values) {
                if (const auto* text = std::get_if<std::string>(&value.data)) {
                    if (is_blank(*text)) add(value.pos, "empty text");
                } else if (const auto* list = std::get_if<NodeArray>(&value.data)) {
                    for (const Node& item : list->items) {
                        const auto* item_text = std::get_if<std::string>(&item.data);
                        if (item_text != nullptr && is_blank(*item_text)) add(item.pos, "empty text");
                    }
                }
            }
        }
    }

    // 5. Only for an experience with an owners table: one with none has no owners, by design.
    void unowned_entries() {
        const Document* experience = nullptr;
        for (const Document& doc : exp_.documents) {
            if (doc.role == FileRole::Experience) {
                experience = &doc;
                break;
            }
        }
        if (experience == nullptr || !clean(experience->path)) return;
        const Node* owners = experience->root.find("owners");
        if (owners == nullptr || !std::holds_alternative<NodeTable>(owners->data)) return;
        for (const std::string& entry : game_detail::top_level_entries(exp_)) {
            if (game_.owners.count(entry) == 0) add(owners->pos, "no owner for " + in_quotes(entry));
        }
    }

    // 6. Each ID-shaped word that names no entity, in experience.toml's `storyteller` and `narrator`
    // (at the key) and in each text of an entity's file: a value its kind's schema declares as a
    // text (at the value), or an item of a list it declares as a list of texts (at the item).
    // Schema files, action files, scripts, test cases and lint.toml are not read for it, and nor is
    // an entity the build left out because its schema file has a problem, since which of its values
    // are texts is the schema's to say. An entity counts if the experience has its file: one left
    // out of a partial build is not in Game::entities, but its ID still resolves, as it does for
    // every other check.
    void names_no_entity() {
        for (const Entity& entity : game_.entities) known_.insert(entity.id);
        for (const Document& doc : exp_.documents) {
            if (doc.role == FileRole::Entity) known_.insert(doc.id);
        }
        const auto experience = std::find_if(exp_.documents.begin(), exp_.documents.end(),
                                             [](const Document& doc) { return doc.role == FileRole::Experience; });
        if (experience != exp_.documents.end() && clean(experience->path)) {
            for (const char* key : {"storyteller", "narrator"}) {
                const Node* node = experience->root.find(key);
                const auto* text = node == nullptr ? nullptr : std::get_if<std::string>(&node->data);
                if (text != nullptr) unnamed_in(*text, node->key_pos);
            }
        }
        for (const Entity& entity : game_.entities) {
            const Document* doc = exp_.find(entity.id);
            if (doc == nullptr || !clean(doc->path)) continue;
            for (std::size_t i = 0; i < doc->root.keys.size() && i < doc->root.values.size(); ++i) {
                const ValueDecl* decl = game_.schema.find(entity.kind, doc->root.keys[i]);
                const Node& value = doc->root.values[i];
                if (decl == nullptr) continue;
                if (decl->kind == ValueKind::Text) {
                    if (const auto* text = std::get_if<std::string>(&value.data)) unnamed_in(*text, value.pos);
                } else if (decl->kind == ValueKind::List && decl->items == ValueKind::Text) {
                    const auto* list = std::get_if<NodeArray>(&value.data);
                    if (list == nullptr) continue;
                    for (const Node& item : list->items) {
                        if (const auto* item_text = std::get_if<std::string>(&item.data)) unnamed_in(*item_text, item.pos);
                    }
                }
            }
        }
    }

    // Warning 6 at `pos` for each distinct ID-shaped word of `text` that names no entity, in the
    // order found. A run of lower-case letters, digits, underscores and dots is taken whole, and the
    // dots at its ends dropped; it is ID-shaped when it is two names joined by one dot and the first
    // is a kind the schema declares. So "character.marcus." at the end of a sentence is
    // "character.marcus", and "rules.schema.fact" is not ID-shaped.
    void unnamed_in(std::string_view text, const SourcePos& pos) {
        std::set<std::string_view> given;
        std::size_t i = 0;
        while (i < text.size()) {
            if (!in_run(text[i])) {
                ++i;
                continue;
            }
            std::size_t end = i;
            while (end < text.size() && in_run(text[end])) ++end;
            std::string_view word = text.substr(i, end - i);
            i = end;
            while (!word.empty() && word.front() == '.') word.remove_prefix(1);
            while (!word.empty() && word.back() == '.') word.remove_suffix(1);
            const std::size_t dot = word.find('.');
            if (dot == std::string_view::npos) continue;
            const std::string_view kind = word.substr(0, dot);
            if (!is_name(kind) || !is_name(word.substr(dot + 1))) continue;  // one dot, two names
            if (game_.schema.kinds.find(std::string(kind)) == game_.schema.kinds.end()) continue;
            if (known_.count(word) != 0 || !given.insert(word).second) continue;
            add(pos, "names no entity " + in_quotes(word));
        }
    }

    // 7. Each entity of a kind whose schema names a `pronoun` value, with that value, as built (its
    // own, or the schema's default), empty once spaces, tabs and line ends are trimmed: at the
    // value when the file writes it, and at 1:1 when it does not. An entity the build left out (its
    // schema file has a problem) is not built, so it is not given it.
    void no_pronoun() {
        for (const Entity& entity : game_.entities) {
            const auto schema = game_.schema.kinds.find(entity.kind);
            if (schema == game_.schema.kinds.end() || schema->second.pronoun.empty()) continue;
            const std::string& name = schema->second.pronoun;
            const Document* doc = exp_.find(entity.id);
            if (doc == nullptr || !clean(doc->path)) continue;
            const auto value = entity.values.find(name);
            const auto* text = value == entity.values.end() ? nullptr : std::get_if<std::string>(&value->second.data);
            if (text != nullptr && !is_blank(*text)) continue;
            if (const Node* node = doc->root.find(name)) {
                add(node->pos, "no pronoun: " + in_quotes(name) + " is empty");
            } else {
                add(at_file(doc->path), "no pronoun: " + in_quotes(name) + " is left out");
            }
        }
    }

    // A breach of `rule` in each entity file it covers.
    void apply(const LintRule& rule) {
        std::string tail = " (lint.toml:" + std::to_string(rule.line) + ")";
        if (!rule.message.empty()) tail += ": " + rule.message;
        for (const Document& doc : exp_.documents) {
            if (doc.role != FileRole::Entity || !clean(doc.path) || !game_detail::matches(rule.files, doc.path)) continue;
            for (const std::string& value : rule.require) {
                if (doc.root.find(value) == nullptr) add(at_file(doc.path), "missing " + in_quotes(value) + tail);
            }
            if (rule.name) {
                const std::string_view stem = stem_of(doc.path);
                if (!game_detail::matches(*rule.name, stem)) {
                    add(at_file(doc.path),
                        "the name " + in_quotes(stem) + " does not match " + in_quotes(*rule.name) + tail);
                }
            }
            for (const auto& [value, most] : rule.max_length) {
                const Node* node = doc.root.find(value);
                const auto* text = node == nullptr ? nullptr : std::get_if<std::string>(&node->data);
                if (text == nullptr) continue;
                const std::size_t length = game_detail::code_points(*text);
                if (length > static_cast<std::uint64_t>(most)) {
                    add(node->pos, in_quotes(value) + " is " + std::to_string(length) + " characters long, more than " +
                                       std::to_string(most) + tail);
                }
            }
            for (const auto& [value, most] : rule.max_items) {
                const Node* node = doc.root.find(value);
                const auto* list = node == nullptr ? nullptr : std::get_if<NodeArray>(&node->data);
                if (list == nullptr) continue;
                if (list->items.size() > static_cast<std::uint64_t>(most)) {
                    add(node->pos, in_quotes(value) + " has " + std::to_string(list->items.size()) +
                                       " items, more than " + std::to_string(most) + tail);
                }
            }
        }
    }

    const Experience& exp_;
    const Game& game_;
    const std::set<std::string>& with_problems_;
    std::vector<Warning> out_;
    std::set<std::string, std::less<>> known_;  // every entity ID the experience gives (warning 6)
};

}  // namespace

std::vector<Warning> find_warnings(const Experience& exp, const Game& game, const std::set<std::string>& with_problems) {
    return Finder(exp, game, with_problems).find();
}

}  // namespace engine
