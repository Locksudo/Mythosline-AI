// build_game: checks a loaded experience against its own schemas and turns it into a Game.
//
// Problems the loader already reported are copied first and are not reported again in another
// form. Four rules keep a loader problem from turning into many derived ones:
// - A file the loader may have left keys out of gets no "missing value" or "missing key" problems,
//   since what looks missing may only be unreadable: a syntax error leaves the file empty, and a
//   date is left out. Every loader problem in a file counts as one of these except the two that
//   leave all its keys in place: one directory per kind (reported on a file read in full) and a
//   value that is not flat (kept under its own key). They are told apart by the loader's messages.
// - A value the loader reported as not flat gets no further problem, and a declared value it may
//   have been meant to hold (a key inside it, alone or dotted from the top, as the unquoted
//   `attribute.charisma = 3` makes the table 'attribute') is not reported missing.
// - A schema that cannot be read (a syntax error left its file empty, or `values` is not a table)
//   leaves its kind's entities unchecked, since there is nothing to check them against.
// - When two files give the same ID (two directories give the same kind, which the loader has
//   reported), the first in path order is the entity, as Experience::find returns it, and the
//   later one is not read.
#include "engine/game.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "builder.hpp"

namespace engine {
namespace {

using game_detail::Declared;
using game_detail::DeclRole;
using game_detail::IdSet;
using game_detail::expected;

constexpr std::string_view schema_kind = "schema";
constexpr std::string_view action_kind = "action";
constexpr std::string_view scene_kind = "scene";

// The smallest context budget per call [budget] accepts: less cannot hold even standing instructions.
constexpr std::int64_t min_context_tokens = 1000;

std::string in_quotes(std::string_view text) {
    return "'" + std::string(text) + "'";
}

SourcePos at_file(const std::string& path) {
    return SourcePos{path, 1, 1};
}

// [a-z][a-z0-9_]*
bool is_plain_name(std::string_view name) {
    if (name.empty() || name[0] < 'a' || name[0] > 'z') return false;
    for (char c : name) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
    }
    return true;
}

// What the loader reports as not flat in an entity file: a table, or an array holding a table or an
// array.
bool is_not_flat(const Node& node) {
    if (std::holds_alternative<NodeTable>(node.data)) return true;
    if (const auto* array = std::get_if<NodeArray>(&node.data)) {
        for (const Node& item : array->items) {
            if (std::holds_alternative<NodeTable>(item.data) || std::holds_alternative<NodeArray>(item.data)) {
                return true;
            }
        }
    }
    return false;
}

// The loader's two problems that leave every key of their file in place, by the messages
// BRIEF-S1-02 gives them.
bool is_kind_clash_problem(const Problem& p) {
    const std::string_view m = p.message;
    return m.starts_with("kind '") && m.ends_with("'; each kind of entity must live in one directory");
}

bool is_not_flat_problem(const Problem& p) {
    return std::string_view(p.message).starts_with("entity files must be flat: '");
}

using PosKey = std::tuple<std::string, int, int>;  // file, line, column

PosKey key_of(const SourcePos& pos) {
    return PosKey{pos.file, pos.line, pos.column};
}

// The names a value that is not flat may have been meant to give: every key inside it, alone and
// dotted from the top. `path` is the dotted path of `node` itself.
void names_inside(const Node& node, const std::string& path, std::set<std::string>& out) {
    if (const auto* table = std::get_if<NodeTable>(&node.data)) {
        for (std::size_t i = 0; i < table->keys.size() && i < table->values.size(); ++i) {
            const std::string dotted = path + "." + table->keys[i];
            out.insert(table->keys[i]);
            out.insert(dotted);
            names_inside(table->values[i], dotted, out);
        }
    } else if (const auto* array = std::get_if<NodeArray>(&node.data)) {
        for (const Node& item : array->items) names_inside(item, path, out);
    }
}

// The UTF-8 bytes of a file name, as the loader names files; nullopt if the platform cannot
// convert it.
std::optional<std::string> utf8_name(const std::filesystem::path& name) {
    try {
        const std::u8string u8 = name.u8string();
        return std::string(u8.begin(), u8.end());
    } catch (...) {
        return std::nullopt;
    }
}

std::string_view parent_directory(std::string_view path) {
    const std::size_t slash = path.rfind('/');
    return slash == std::string_view::npos ? std::string_view{} : path.substr(0, slash);
}

// `script`, written relative to the directory `dir`, as a path from the experience root with '/'
// separators. "." and empty segments are skipped and ".." goes up one directory. nullopt if the
// path is absolute, goes above the root, or ends in something other than a file name, as
// "check.lua/" and "check.lua/." do.
std::optional<std::string> resolve_script(std::string_view dir, std::string_view script) {
    if (script.empty() || script.front() == '/') return std::nullopt;
    const std::size_t last_slash = script.rfind('/');
    const std::string_view file = last_slash == std::string_view::npos ? script : script.substr(last_slash + 1);
    if (file.empty() || file == "." || file == "..") return std::nullopt;
    std::vector<std::string_view> parts;
    auto push_segments = [&parts](std::string_view path) {
        std::size_t start = 0;
        while (start <= path.size()) {
            std::size_t slash = path.find('/', start);
            if (slash == std::string_view::npos) slash = path.size();
            const std::string_view segment = path.substr(start, slash - start);
            start = slash + 1;
            if (segment.empty() || segment == ".") continue;
            if (segment == "..") {
                if (parts.empty()) return false;
                parts.pop_back();
                continue;
            }
            parts.push_back(segment);
        }
        return true;
    };
    if (!push_segments(dir) || !push_segments(script)) return std::nullopt;
    std::string out;
    for (std::string_view part : parts) {
        if (!out.empty()) out += '/';
        out += part;
    }
    return out;
}

// One kind's schema as read, with the declarations that could not be used kept by name.
struct KindInfo {
    bool readable = true;  // false if its schema file could not be read: its entities are not checked
    std::map<std::string, Declared> values;
};

class Builder {
public:
    Builder(const Experience& exp, std::vector<Problem>& problems) : exp_(exp), problems_(problems) {}

    Game build() {
        const std::size_t first = problems_.size();
        problems_.insert(problems_.end(), exp_.problems.begin(), exp_.problems.end());
        for (const Problem& p : exp_.problems) {
            if (is_not_flat_problem(p)) {
                not_flat_.insert(key_of(p.pos));
            } else if (!is_kind_clash_problem(p)) {
                lossy_.insert(p.pos.file);
            }
        }

        game_.content_hash = exp_.content_hash;
        game_.scripts = exp_.scripts;

        const Document* experience = nullptr;
        std::map<std::string, const Document*> entities;  // by ID; the first document with an ID
        for (const Document& doc : exp_.documents) {
            if (doc.role == FileRole::Experience && experience == nullptr) experience = &doc;
            if (doc.role == FileRole::Entity) entities.emplace(doc.id, &doc);
            const std::string_view dir = parent_directory(doc.path);
            if (!dir.empty()) top_directories_.emplace(dir.substr(0, dir.find('/')));
        }
        for (const auto& [path, text] : exp_.scripts) {
            const std::string_view dir = parent_directory(path);
            if (!dir.empty()) top_directories_.emplace(dir.substr(0, dir.find('/')));
        }
        if (!exp_.root.empty()) add_directories_on_disk();
        for (const auto& [id, doc] : entities) {
            ids_.insert(id);
            kind_of_.emplace(id, doc->kind);
        }

        if (experience != nullptr) read_experience(*experience);
        for (const auto& [id, doc] : entities) {
            if (doc->kind == schema_kind) read_schema(*doc);
        }
        for (const auto& [id, doc] : entities) {
            if (doc->kind == action_kind) read_action(*doc);
        }
        for (const auto& [id, doc] : entities) {
            if (doc->kind != schema_kind && doc->kind != action_kind) read_entity(*doc);
        }

        // Everything appended by this call, sorted; anything the caller had before stays as it was.
        std::vector<Problem> added(std::make_move_iterator(problems_.begin() + static_cast<std::ptrdiff_t>(first)),
                                   std::make_move_iterator(problems_.end()));
        problems_.erase(problems_.begin() + static_cast<std::ptrdiff_t>(first), problems_.end());
        sort_problems(added);
        problems_.insert(problems_.end(), std::make_move_iterator(added.begin()),
                         std::make_move_iterator(added.end()));
        return std::move(game_);
    }

private:
    void add(const SourcePos& pos, std::string message) {
        problems_.push_back(Problem{pos, std::move(message)});
    }

    // The loader may have left keys out of this file (a syntax error or a date).
    bool lossy(const std::string& path) const {
        return lossy_.find(path) != lossy_.end();
    }

    // The loader reported this top-level value of an entity file as not flat.
    bool reported_not_flat(const std::string& path, const Node& node) const {
        return is_not_flat(node) && not_flat_.count(PosKey{path, node.key_pos.line, node.key_pos.column}) != 0;
    }

    // Every directory at the top of the experience on disk, so that one holding no .toml or .lua
    // file may still be owned. Names are compared as UTF-8 bytes, as the loader names files (asking
    // the file system whether root / key is a directory would ignore case on Windows), and names
    // starting with '.' are skipped, as the loader skips them. A root that cannot be listed adds
    // nothing.
    void add_directories_on_disk() {
        namespace fs = std::filesystem;
        std::error_code ec;
        fs::directory_iterator it(exp_.root, ec);
        for (; !ec && it != fs::directory_iterator(); it.increment(ec)) {
            std::error_code status_ec;
            const fs::file_status status = it->status(status_ec);
            if (status_ec || !fs::is_directory(status)) continue;
            const std::optional<std::string> name = utf8_name(it->path().filename());
            if (!name || name->empty() || (*name)[0] == '.') continue;
            top_directories_.insert(*name);
        }
    }

    // Required keys of experience.toml and action files: "missing key 'x'" at the file.
    void require(const Document& doc, std::initializer_list<const char*> keys) {
        if (lossy(doc.path)) return;
        for (const char* key : keys) {
            if (doc.root.find(key) == nullptr) add(at_file(doc.path), "missing key " + in_quotes(key));
        }
    }

    // A text node into `out`, or "expected text, got <type>".
    void read_text(const Node& node, std::string& out) {
        if (const auto* s = std::get_if<std::string>(&node.data)) {
            out = *s;
        } else {
            add(node.pos, expected(kind_name(ValueKind::Text), node));
        }
    }

    void read_experience(const Document& doc) {
        const NodeTable& root = doc.root;
        for (std::size_t i = 0; i < root.keys.size() && i < root.values.size(); ++i) {
            const std::string& key = root.keys[i];
            const Node& node = root.values[i];
            if (key == "name") {
                read_text(node, game_.name);
            } else if (key == "storyteller") {
                read_text(node, game_.storyteller);
            } else if (key == "start") {
                read_start(node);
            } else if (key == "owners") {
                read_owners(node);
            } else if (key == "budget") {
                read_budget(node);
            } else {
                add(node.key_pos, "unknown key " + in_quotes(key));
            }
        }
        require(doc, {"name", "start", "storyteller"});
    }

    void read_start(const Node& node) {
        const auto* id = std::get_if<std::string>(&node.data);
        if (id == nullptr) {
            add(node.pos, expected(kind_name(ValueKind::Reference), node));
            return;
        }
        game_.start_scene = *id;
        const auto kind = kind_of_.find(*id);
        if (kind == kind_of_.end()) {
            add(node.pos, "unknown reference " + in_quotes(*id));
        } else if (kind->second != scene_kind) {
            add(node.pos, in_quotes(*id) + " is not a scene");
        }
    }

    // A top-level directory is one on disk under Experience::root, or, for an experience built in
    // memory (an empty root), one that holds a file the loader read (a .toml or .lua file).
    void read_owners(const Node& node) {
        const auto* owners = std::get_if<NodeTable>(&node.data);
        if (owners == nullptr) {
            add(node.key_pos, "'owners' must be a table");
            return;
        }
        for (std::size_t i = 0; i < owners->keys.size() && i < owners->values.size(); ++i) {
            const std::string& dir = owners->keys[i];
            const Node& owner = owners->values[i];
            if (top_directories_.find(dir) == top_directories_.end()) {
                add(owner.key_pos, "no directory " + in_quotes(dir) + " to own");
            }
            if (const auto* name = std::get_if<std::string>(&owner.data)) {
                game_.owners[dir] = *name;
            } else {
                add(owner.pos, expected(kind_name(ValueKind::Text), owner));
            }
        }
    }

    // [budget]: the context budget per call and the ceiling on tokens per session (design section
    // 14). A key left out, or a value refused, leaves its field empty.
    void read_budget(const Node& node) {
        const auto* budget = std::get_if<NodeTable>(&node.data);
        if (budget == nullptr) {
            add(node.key_pos, "'budget' must be a table");
            return;
        }
        for (std::size_t i = 0; i < budget->keys.size() && i < budget->values.size(); ++i) {
            const std::string& key = budget->keys[i];
            const Node& value = budget->values[i];
            if (key == "context_tokens") {
                game_.budget.context_tokens = read_tokens(key, value, min_context_tokens);
            } else if (key == "session_tokens") {
                game_.budget.session_tokens = read_tokens(key, value, 1);
            } else {
                add(value.key_pos, "unknown key " + in_quotes(key));
            }
        }
    }

    // A token count of at least `least`, or nullopt after a problem at the value.
    std::optional<std::int64_t> read_tokens(const std::string& key, const Node& node, std::int64_t least) {
        const std::optional<std::int64_t> n = game_detail::read_integer(node, problems_);
        if (!n) return std::nullopt;
        if (*n < least) {
            add(node.pos, in_quotes(key) + " must be at least " + std::to_string(least) + ", not " + std::to_string(*n));
            return std::nullopt;
        }
        return n;
    }

    // rules/schema/<kind>.toml declares <kind>; its only top-level key is `values`.
    void read_schema(const Document& doc) {
        // The loader always gives "schema.<kind>"; a Document built by hand without the dot is skipped.
        const std::size_t dot = doc.id.find('.');
        if (dot == std::string::npos) return;
        const std::string kind = doc.id.substr(dot + 1);
        if (kind == schema_kind || kind == action_kind || kind == "engine") {
            add(at_file(doc.path), "kind " + in_quotes(kind) + " cannot have a schema");
            return;
        }
        KindInfo& info = kinds_[kind];
        info.readable = !(doc.root.keys.empty() && lossy(doc.path));
        for (std::size_t i = 0; i < doc.root.keys.size() && i < doc.root.values.size(); ++i) {
            const std::string& key = doc.root.keys[i];
            const Node& node = doc.root.values[i];
            if (key != "values") {
                add(node.key_pos, "unknown key " + in_quotes(key));
                continue;
            }
            const auto* values = std::get_if<NodeTable>(&node.data);
            if (values == nullptr) {
                add(node.key_pos, "'values' must be a table");
                info.readable = false;
                continue;
            }
            for (std::size_t j = 0; j < values->keys.size() && j < values->values.size(); ++j) {
                const std::string& name = values->keys[j];
                const Node& decl = values->values[j];
                check_value_name(name, decl);
                info.values.emplace(name, game_detail::read_decl(name, decl, DeclRole::Value, !lossy(doc.path),
                                                                 ids_, problems_));
            }
        }

        KindSchema schema;
        schema.kind = kind;
        for (const auto& [name, declared] : info.values) {
            if (declared.usable) schema.values.emplace(name, declared.decl);
        }
        game_.schema.kinds.emplace(kind, std::move(schema));
    }

    // A plain name, or an entity ID naming an existing entity (a value per trait).
    void check_value_name(const std::string& name, const Node& decl) {
        if (name.find('.') != std::string::npos) {
            if (ids_.find(name) == ids_.end()) add(decl.key_pos, "unknown reference " + in_quotes(name));
        } else if (!is_plain_name(name)) {
            add(decl.key_pos,
                "value names must use lower-case letters, digits and underscores, starting with a letter, "
                "or be an entity ID: " + in_quotes(name));
        }
    }

    void read_action(const Document& doc) {
        ActionDecl action;
        action.id = doc.id;
        action.pos = at_file(doc.path);
        for (std::size_t i = 0; i < doc.root.keys.size() && i < doc.root.values.size(); ++i) {
            const std::string& key = doc.root.keys[i];
            const Node& node = doc.root.values[i];
            if (key == "description") {
                read_text(node, action.description);
            } else if (key == "script") {
                action.pos = node.key_pos;
                read_script(doc, node, action);
            } else if (key == "params") {
                read_params(doc, node, action);
            } else {
                add(node.key_pos, "unknown key " + in_quotes(key));
            }
        }
        require(doc, {"description", "script"});
        game_.actions.emplace(action.id, std::move(action));
    }

    // `script` is relative to the action file's own directory and must be one of the scripts read.
    void read_script(const Document& doc, const Node& node, ActionDecl& action) {
        const auto* script = std::get_if<std::string>(&node.data);
        if (script == nullptr) {
            add(node.pos, expected(kind_name(ValueKind::Text), node));
            return;
        }
        const std::optional<std::string> path = resolve_script(parent_directory(doc.path), *script);
        if (path) action.script = *path;
        if (!path || exp_.scripts.find(*path) == exp_.scripts.end()) {
            add(node.pos, "no such script " + in_quotes(*script));
        }
    }

    void read_params(const Document& doc, const Node& node, ActionDecl& action) {
        const auto* params = std::get_if<NodeTable>(&node.data);
        if (params == nullptr) {
            add(node.key_pos, "'params' must be a table");
            return;
        }
        for (std::size_t i = 0; i < params->keys.size() && i < params->values.size(); ++i) {
            const std::string& name = params->keys[i];
            Declared declared = game_detail::read_decl(name, params->values[i], DeclRole::Param, !lossy(doc.path),
                                                       ids_, problems_);
            if (declared.usable) action.params.emplace(name, std::move(declared.decl));
        }
    }

    // Checks 1 to 6 for one entity, then fills in defaults.
    void read_entity(const Document& doc) {
        const auto kind = kinds_.find(doc.kind);
        if (kind == kinds_.end()) {
            add(at_file(doc.path), "no schema declares kind " + in_quotes(doc.kind));
            return;
        }
        const KindInfo& info = kind->second;
        if (!info.readable) return;

        Entity entity;
        entity.id = doc.id;
        entity.kind = doc.kind;
        std::set<std::string> hidden;  // what the values the loader reported as not flat may hold
        for (std::size_t i = 0; i < doc.root.keys.size() && i < doc.root.values.size(); ++i) {
            const std::string& key = doc.root.keys[i];
            const Node& node = doc.root.values[i];
            if (reported_not_flat(doc.path, node)) {
                names_inside(node, key, hidden);
                continue;
            }
            const auto declared = info.values.find(key);
            if (declared == info.values.end()) {
                add(node.key_pos, in_quotes(key) + " is not a value of kind " + in_quotes(doc.kind));
                continue;
            }
            if (!declared->second.usable) continue;
            if (std::optional<Value> v = game_detail::read_value(node, declared->second.decl, ids_, key + ": ", problems_)) {
                entity.values.emplace(key, std::move(*v));
            }
        }
        for (const auto& [name, declared] : info.values) {
            if (doc.root.find(name) != nullptr) continue;
            if (declared.decl.default_value) {
                entity.values.emplace(name, *declared.decl.default_value);
            } else if (declared.usable && !declared.default_given && !lossy(doc.path) && hidden.count(name) == 0) {
                add(at_file(doc.path), "missing value " + in_quotes(name));
            }
        }
        game_.entities.push_back(std::move(entity));  // in ID order, since `entities` is a map by ID
    }

    const Experience& exp_;
    std::vector<Problem>& problems_;
    Game game_;
    IdSet ids_;
    std::map<std::string, std::string> kind_of_;  // entity ID -> kind
    std::set<std::string> lossy_;                 // files the loader may have left keys out of
    std::set<PosKey> not_flat_;                   // where the loader reported a value as not flat
    std::set<std::string, std::less<>> top_directories_;
    std::map<std::string, KindInfo> kinds_;       // by kind
};

}  // namespace

Game build_game(const Experience& exp, std::vector<Problem>& problems) {
    return Builder(exp, problems).build();
}

}  // namespace engine
