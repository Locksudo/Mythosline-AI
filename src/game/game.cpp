// build_game: checks a loaded experience against its own schemas and turns it into a Game.
//
// Problems the loader already reported are copied first and are not reported again in another
// form. Four rules keep a loader problem from turning into many derived ones:
// - A file the loader may have left keys out of gets no "missing value" or "missing key" problems,
//   nor any other that something left out could cause (an empty `players`, an action's missing
//   `owner`, an `owner` naming no parameter or given with no audience), since what looks missing
//   may only be unreadable: a syntax error leaves the file empty, and a date is left out, from an
//   array as from a table. Every loader problem in a file counts as one of these except the two
//   that leave all its keys in place: one directory per kind (reported on a file read in full)
//   and a value that is not flat (kept under its own key). They are told apart by the loader's
//   messages.
// - A value the loader reported as not flat gets no further problem, and a declared value it may
//   have been meant to hold (a key inside it, alone or dotted from the top, as the unquoted
//   `attribute.charisma = 3` makes the table 'attribute') is not reported missing.
// - When two files give the same ID (two directories give the same kind, which the loader has
//   reported), the first in path order is the entity, as Experience::find returns it, and the
//   later one is not read.
//
// The build is partial (design section 18, D-026). A file with a problem of its own, found by the
// loader or by a check made in it, is left out: its ID still resolves, since IDs come from paths,
// but a check in another file that needs what it says is not made, and one note takes its place
// for each pair of files. Files are read in an order in which every file's own problems are known
// before a check that needs it: experience.toml, schema files, action files, then the other
// entity files (and scripts last, in load_scripts). The checks here that need another file's
// content are these. An entity's values against its kind's schema file: whether each key is a
// value of the kind, each value's kind, range, size and references, and every value missing. With
// problems in the schema file none of these is made, and the note is at the entity's first key, or
// at 1:1 if it has none. From stage six, a schema's `seen_through` against the schema file of each
// player character's kind, made once every schema file is read (the note is at its value); and
// experience.toml's `scene` against its entity's schema file and then its entity's own file, made
// once every entity is read (the note is at `value`). After `scene`, experience.toml's status
// lines and its `[session]` (BRIEF-S6-08): each status line's `value` against the schema file of
// each kind it may show (the note is at `value`); `[session]`'s `opening` and `closing` against
// their action files, for whether each takes a parameter, and its `record` against its kind's
// schema file, for whether the kind is creatable (each note at the key's value). Everything else
// needs only IDs: references, `players`, `start`, `scene`'s `of`, a status line's `of`, whether
// `opening` and `closing` name actions, the kind an ID names, whether a kind has a schema at all,
// and a value named by an entity ID. (A schema that cannot be read, its file emptied by a syntax
// error or its `values` not a table, always has problems.)
//
// lint.toml, the rule file (design section 18, D-060), is read last: it needs only the schemas, to
// know which value names are declared. A name no schema declares is a problem in it, unless a
// schema file has problems and so may be what declares it: then a note takes the problem's place.
// Its rules go into the Game only if it has no problem at all; find_warnings (warnings.cpp)
// applies them.
#include "engine/game.hpp"

#include <algorithm>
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

}  // namespace

std::set<std::string, std::less<>> game_detail::top_level_entries(const Experience& exp) {
    std::set<std::string, std::less<>> entries;
    auto add_first_name = [&entries](std::string_view path) {
        const std::string_view name = path.substr(0, path.find('/'));
        if (!name.empty() && name[0] != '.') entries.emplace(name);
    };
    for (const Document& doc : exp.documents) add_first_name(doc.path);
    for (const auto& [path, text] : exp.scripts) add_first_name(path);
    // On disk, a directory holding no .toml or .lua file, or a file the loader does not read (a
    // README.md), may still be owned. Asking the file system whether root / key exists would ignore
    // case on Windows, so the names are listed. A root that cannot be listed adds nothing.
    if (!exp.root.empty()) {
        namespace fs = std::filesystem;
        std::error_code ec;
        fs::directory_iterator it(exp.root, ec);
        for (; !ec && it != fs::directory_iterator(); it.increment(ec)) {
            const std::optional<std::string> name = utf8_name(it->path().filename());
            if (!name || name->empty() || (*name)[0] == '.') continue;
            entries.insert(*name);
        }
    }
    return entries;
}

namespace {

// One kind's schema as read, with the declarations that could not be used kept by name.
struct KindInfo {
    std::string path;  // the schema file: if it has problems, its kind's entities are not checked
    std::map<std::string, Declared> values;
    // `seen_through`, when it names a value: checked once every schema file is read, since it needs
    // the schemas of the player characters' kinds (check_seen_through).
    const Node* seen_through = nullptr;
};

// One status line whose own reads passed (read_status_line), waiting for its value to be checked
// against the schemas (check_status).
struct PendingStatus {
    StatusDecl decl;
    const Node* value = nullptr;  // its `value`, where a problem or a note about it goes
};

// Space, tab, carriage return and line feed only, or nothing at all.
bool is_blank(std::string_view text) {
    return text.find_first_not_of(" \t\r\n") == std::string_view::npos;
}

// What an action file's `params` declared, usable or not, for checking its `owner` against:
// ActionDecl::params holds only the usable ones.
struct ParamNames {
    bool refused = false;           // `params` is not a table
    std::set<std::string> declared;  // every parameter's name
};

// By file, then line, then column, then the file it needed. std::string compares as unsigned char:
// byte order.
bool note_before(const Note& a, const Note& b) {
    return std::tie(a.pos.file, a.pos.line, a.pos.column, a.depends_on) <
           std::tie(b.pos.file, b.pos.line, b.pos.column, b.depends_on);
}

// "a <kind>", or "an integer", as src/store/store.cpp words a kind.
std::string a_kind(ValueKind kind) {
    return std::string(kind == ValueKind::Integer ? "an " : "a ") + kind_name(kind);
}

class Builder {
public:
    Builder(const Experience& exp, std::vector<Problem>& problems, std::vector<Note>* notes)
        : exp_(exp), problems_(problems), notes_(notes) {}

    Game build() {
        const std::size_t first = problems_.size();
        const std::size_t first_note = notes_ == nullptr ? 0 : notes_->size();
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
        const Document* lint = nullptr;
        std::map<std::string, const Document*> entities;  // by ID; the first document with an ID
        for (const Document& doc : exp_.documents) {
            if (doc.role == FileRole::Experience && experience == nullptr) experience = &doc;
            if (doc.role == FileRole::Lint && lint == nullptr) lint = &doc;
            if (doc.role == FileRole::Entity) entities.emplace(doc.id, &doc);
        }
        top_entries_ = game_detail::top_level_entries(exp_);
        for (const auto& [id, doc] : entities) {
            if (doc->kind != schema_kind) ids_.insert(id);
            kind_of_.emplace(id, doc->kind);
        }

        if (experience != nullptr) read_experience(*experience);
        for (const auto& [id, doc] : entities) {
            if (doc->kind == schema_kind) read_schema(*doc);
        }
        // `seen_through` needs the player characters' schema files, whose own problems are known now.
        check_seen_through(files_with_problems(first));
        for (const auto& [id, doc] : entities) {
            if (doc->kind == action_kind) read_action(*doc);
        }
        // Every schema file's problems are known now, and an entity file needs nothing else.
        for (std::size_t i = first; i < problems_.size(); ++i) with_problems_.insert(problems_[i].pos.file);
        for (const auto& [id, doc] : entities) {
            if (doc->kind != schema_kind && doc->kind != action_kind) read_entity(*doc);
        }
        // `scene` needs its entity's schema file and its entity's own file, read now.
        if (scene_of_ != nullptr && scene_value_ != nullptr) check_scene(files_with_problems(first));
        // Status lines need the schema files of the kinds they show, and `[session]` its actions'
        // files and its record kind's schema file, all read now.
        check_status(files_with_problems(first));
        if (session_read_) check_session(files_with_problems(first));
        // The rule file needs only the schemas, to know which value names are declared.
        if (lint != nullptr) read_lint(*lint);

        // Everything appended by this call, sorted; anything the caller had before stays as it was.
        std::vector<Problem> added(std::make_move_iterator(problems_.begin() + static_cast<std::ptrdiff_t>(first)),
                                   std::make_move_iterator(problems_.end()));
        problems_.erase(problems_.begin() + static_cast<std::ptrdiff_t>(first), problems_.end());
        sort_problems(added);
        problems_.insert(problems_.end(), std::make_move_iterator(added.begin()),
                         std::make_move_iterator(added.end()));
        if (notes_ != nullptr) {
            std::sort(notes_->begin() + static_cast<std::ptrdiff_t>(first_note), notes_->end(), note_before);
        }
        return std::move(game_);
    }

private:
    void add(const SourcePos& pos, std::string message) {
        problems_.push_back(Problem{pos, std::move(message)});
    }

    // The files with a problem appended since problems_[first].
    std::set<std::string> files_with_problems(std::size_t first) const {
        std::set<std::string> files;
        for (std::size_t i = first; i < problems_.size(); ++i) files.insert(problems_[i].pos.file);
        return files;
    }

    // A check at `pos` that needs `depends_on`, which has problems, is not made. One note for each
    // pair of files: the first check's position is the one kept.
    void add_note(const SourcePos& pos, const std::string& depends_on) {
        if (notes_ == nullptr || !noted_.emplace(pos.file, depends_on).second) return;
        notes_->push_back(Note{pos, depends_on});
    }

    // Where the first check of an entity file against its kind's schema is made: its first key that
    // the loader did not report as not flat, or 1:1 if it has none (the check of missing values).
    SourcePos first_key_pos(const Document& doc) const {
        for (std::size_t i = 0; i < doc.root.keys.size() && i < doc.root.values.size(); ++i) {
            if (!reported_not_flat(doc.path, doc.root.values[i])) return doc.root.values[i].key_pos;
        }
        return at_file(doc.path);
    }

    // The loader may have left keys out of this file (a syntax error or a date).
    bool lossy(const std::string& path) const {
        return lossy_.find(path) != lossy_.end();
    }

    // The loader reported this top-level value of an entity file as not flat.
    bool reported_not_flat(const std::string& path, const Node& node) const {
        return is_not_flat(node) && not_flat_.count(PosKey{path, node.key_pos.line, node.key_pos.column}) != 0;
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
            } else if (key == "players") {
                read_players(doc, node);
            } else if (key == "owners") {
                read_owners(node);
            } else if (key == "budget") {
                read_budget(node);
            } else if (key == "scene") {
                read_scene(doc, node);
            } else if (key == "narrator") {
                read_text(node, game_.narrator);
            } else if (key == "status") {
                read_status(doc, node);
            } else if (key == "session") {
                read_session(doc, node);
            } else {
                add(node.key_pos, "unknown key " + in_quotes(key));
            }
        }
        require(doc, {"name", "players", "start", "storyteller"});
    }

    // `players`: the player characters' IDs, in order (design section 16). An element may name an
    // entity of any kind but a schema or an action, which are not part of the game's state. Each
    // element gets at most one problem, and each that gets none goes into Game::players.
    void read_players(const Document& doc, const Node& node) {
        const auto* players = std::get_if<NodeArray>(&node.data);
        if (players == nullptr) {
            add(node.pos, expected(kind_name(ValueKind::List), node));
            return;
        }
        if (players->items.empty()) {
            // The loader leaves a date out of an array, so a lossy file's list may only look empty.
            if (!lossy(doc.path)) add(node.pos, "'players' must name at least one player character");
            return;
        }
        std::set<std::string> listed;
        for (const Node& element : players->items) {
            const auto* id = std::get_if<std::string>(&element.data);
            if (id == nullptr) {
                add(element.pos, expected(kind_name(ValueKind::Reference), element));
                continue;
            }
            const auto kind = kind_of_.find(*id);
            if (kind == kind_of_.end()) {
                add(element.pos, "unknown reference " + in_quotes(*id));
            } else if (kind->second == schema_kind) {
                add(element.pos, in_quotes(*id) + " is a schema, which no player can play");
            } else if (kind->second == action_kind) {
                add(element.pos, in_quotes(*id) + " is an action, which no player can play");
            } else if (!listed.insert(*id).second) {
                add(element.pos, in_quotes(*id) + " is listed twice");
            } else {
                game_.players.push_back(*id);
            }
        }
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
        } else {
            start_ok_ = true;
        }
    }

    // `scene = { of = "<entity ID>", value = "<value name>" }` (design section 8, D-076): the
    // reference value that holds the current scene. What needs only IDs is checked here; that the
    // value is a reference its kind declares, and that it starts as `start`, once the schemas and
    // entities are read (check_scene). Game::scene is set when `of` and `value` are both texts.
    void read_scene(const Document& doc, const Node& node) {
        const auto* table = std::get_if<NodeTable>(&node.data);
        if (table == nullptr) {
            add(node.key_pos, "'scene' must be a table with 'of' and 'value'");
            return;
        }
        const Node* of = nullptr;
        const Node* value = nullptr;
        for (std::size_t i = 0; i < table->keys.size() && i < table->values.size(); ++i) {
            const std::string& key = table->keys[i];
            const Node& v = table->values[i];
            if (key == "of") {
                of = &v;
            } else if (key == "value") {
                value = &v;
            } else {
                add(v.key_pos, "unknown key " + in_quotes(key));
            }
        }
        if (!lossy(doc.path)) {
            if (of == nullptr) add(node.pos, "missing key 'of'");
            if (value == nullptr) add(node.pos, "missing key 'value'");
        }
        const std::string* of_id = nullptr;
        bool of_ok = false;
        if (of != nullptr) {
            of_id = std::get_if<std::string>(&of->data);
            if (of_id == nullptr) {
                add(of->pos, expected(kind_name(ValueKind::Reference), *of));
            } else if (const auto kind = kind_of_.find(*of_id); kind == kind_of_.end()) {
                add(of->pos, "unknown reference " + in_quotes(*of_id));
            } else if (kind->second == schema_kind) {
                add(of->pos, in_quotes(*of_id) + " is a schema, which cannot hold the scene");
            } else if (kind->second == action_kind) {
                add(of->pos, in_quotes(*of_id) + " is an action, which cannot hold the scene");
            } else {
                of_ok = true;
            }
        }
        const std::string* value_name = nullptr;
        if (value != nullptr) {
            value_name = std::get_if<std::string>(&value->data);
            if (value_name == nullptr) add(value->pos, expected(kind_name(ValueKind::Text), *value));
        }
        if (of_id != nullptr && value_name != nullptr) game_.scene = SceneValue{*of_id, *value_name};
        if (of_ok && value_name != nullptr) {
            scene_of_ = of;
            scene_value_ = value;
        }
    }

    // The rest of `scene`'s checks, once every schema and entity is read: `value` names a reference
    // value of its entity's kind, and that value, as the entity's file or its default gives it,
    // names `start`. `with_problems` holds every file with a problem so far. A check that needs a
    // file with problems is not made, and a note takes its place, at `value`. Nothing is said of
    // `start` when `start` itself has a problem.
    void check_scene(const std::set<std::string>& with_problems) {
        const std::string& of = std::get<std::string>(scene_of_->data);
        const std::string& value = std::get<std::string>(scene_value_->data);
        const std::string& kind = kind_of_.at(of);
        const auto info = kinds_.find(kind);
        if (info != kinds_.end() && with_problems.count(info->second.path) != 0) {
            add_note(scene_value_->pos, info->second.path);
            return;
        }
        const Declared* declared = nullptr;
        if (info != kinds_.end()) {
            const auto it = info->second.values.find(value);
            if (it != info->second.values.end()) declared = &it->second;
        }
        if (declared == nullptr || !declared->usable || declared->decl.kind != ValueKind::Reference) {
            add(scene_value_->pos, "'scene' names " + in_quotes(value) + ", which is not a reference value of kind " +
                                       in_quotes(kind));
            return;
        }
        if (!start_ok_) return;
        const Document* doc = exp_.find(of);
        if (doc != nullptr && with_problems.count(doc->path) != 0) {
            add_note(scene_value_->pos, doc->path);
            return;
        }
        for (const Entity& entity : game_.entities) {
            if (entity.id != of) continue;
            const auto it = entity.values.find(value);
            if (it == entity.values.end()) return;
            const auto* ref = std::get_if<Ref>(&it->second.data);
            if (ref == nullptr || ref->id != game_.start_scene) {
                add(scene_value_->pos, "the current scene, " + of + "." + value + ", must start as " +
                                           in_quotes(game_.start_scene) + ", the experience's start");
            }
            return;
        }
    }

    // [[status]] (design section 15, D-085): an array of tables, each a status line with `label`,
    // `of` and `value`. What needs only IDs is checked here; the value against the schemas once
    // they are read (check_status).
    void read_status(const Document& doc, const Node& node) {
        const auto* lines = std::get_if<NodeArray>(&node.data);
        if (lines == nullptr) {
            add(node.key_pos, "'status' must be an array of tables");
            return;
        }
        for (const Node& item : lines->items) {
            const auto* table = std::get_if<NodeTable>(&item.data);
            if (table == nullptr) {
                add(item.pos, "'status' must be an array of tables");
                continue;
            }
            read_status_line(doc, item, *table);
        }
    }

    // One [[status]] table: exactly `label` (a text that is not empty once spaces are trimmed), `of`
    // (an entity's ID, `player` or `scene`) and `value` (a value's name), all texts and all required.
    // Kept for check_status only when none of these has a problem.
    void read_status_line(const Document& doc, const Node& node, const NodeTable& table) {
        const std::size_t before = problems_.size();
        const Node* label = nullptr;
        const Node* of = nullptr;
        const Node* value = nullptr;
        for (std::size_t i = 0; i < table.keys.size() && i < table.values.size(); ++i) {
            const std::string& key = table.keys[i];
            const Node& v = table.values[i];
            if (key == "label") {
                label = &v;
            } else if (key == "of") {
                of = &v;
            } else if (key == "value") {
                value = &v;
            } else {
                add(v.key_pos, "unknown key " + in_quotes(key));
            }
        }
        if (!lossy(doc.path)) {
            if (label == nullptr) add(node.pos, "missing key 'label'");
            if (of == nullptr) add(node.pos, "missing key 'of'");
            if (value == nullptr) add(node.pos, "missing key 'value'");
        }
        const std::string* label_text = text_of(label);
        const std::string* of_text = text_of(of);
        const std::string* value_text = text_of(value);
        if (label_text != nullptr && is_blank(*label_text)) add(label->pos, "'label' must not be empty");
        if (of_text != nullptr && *of_text != "player" && *of_text != "scene" &&
            kind_of_.find(*of_text) == kind_of_.end()) {
            add(of->pos, "unknown reference " + in_quotes(*of_text));
        }
        if (label_text == nullptr || of_text == nullptr || value_text == nullptr || problems_.size() != before) return;
        status_.push_back(PendingStatus{StatusDecl{*label_text, *of_text, *value_text}, value});
    }

    // The rest of each status line's checks, once every schema is read: its value is one its
    // entity's kind declares; for `of = "player"`, each player character's kind, once for each kind,
    // in the order of `players`; for `of = "scene"`, the kind `scene`. A check that needs a schema
    // file with problems is not made, and a note takes its place, at `value`. Game::status gets
    // every line with no problem, in the order written.
    void check_status(const std::set<std::string>& with_problems) {
        for (const PendingStatus& line : status_) {
            std::vector<std::string> kinds;
            if (line.decl.of == "player") {
                for (const std::string& player : game_.players) {
                    const std::string& kind = kind_of_.at(player);
                    if (std::find(kinds.begin(), kinds.end(), kind) == kinds.end()) kinds.push_back(kind);
                }
            } else if (line.decl.of == "scene") {
                kinds.emplace_back(scene_kind);
            } else {
                kinds.push_back(kind_of_.at(line.decl.of));
            }
            bool ok = true;
            for (const std::string& kind : kinds) {
                const auto info = kinds_.find(kind);
                if (info != kinds_.end() && with_problems.count(info->second.path) != 0) {
                    add_note(line.value->pos, info->second.path);
                    continue;
                }
                if (info == kinds_.end() || info->second.values.count(line.decl.value) == 0) {
                    add(line.value->pos, "'value' names " + in_quotes(line.decl.value) +
                                             ", which is not a value of kind " + in_quotes(kind));
                    ok = false;
                }
            }
            if (ok) game_.status.push_back(line.decl);
        }
    }

    // [session] (design section 16, D-083): exactly `opening` and `closing`, each an action's ID,
    // and `record`, a kind's name, all texts and all required. What needs only IDs is checked here;
    // the actions' parameters and the record's kind once every schema and action is read
    // (check_session).
    void read_session(const Document& doc, const Node& node) {
        const auto* table = std::get_if<NodeTable>(&node.data);
        if (table == nullptr) {
            add(node.key_pos, "'session' must be a table with 'opening', 'closing' and 'record'");
            return;
        }
        const std::size_t before = problems_.size();
        for (std::size_t i = 0; i < table->keys.size() && i < table->values.size(); ++i) {
            const std::string& key = table->keys[i];
            const Node& v = table->values[i];
            if (key == "opening") {
                session_opening_ = &v;
            } else if (key == "closing") {
                session_closing_ = &v;
            } else if (key == "record") {
                session_record_ = &v;
            } else {
                add(v.key_pos, "unknown key " + in_quotes(key));
            }
        }
        if (!lossy(doc.path)) {
            if (session_opening_ == nullptr) add(node.pos, "missing key 'opening'");
            if (session_closing_ == nullptr) add(node.pos, "missing key 'closing'");
            if (session_record_ == nullptr) add(node.pos, "missing key 'record'");
        }
        // Each action ID that names no action, or something else, is left out of check_session.
        for (const Node** action : {&session_opening_, &session_closing_}) {
            const std::string* id = text_of(*action);
            if (id == nullptr) {
                *action = nullptr;
                continue;
            }
            const auto kind = kind_of_.find(*id);
            if (kind == kind_of_.end()) {
                add((*action)->pos, "unknown reference " + in_quotes(*id));
                *action = nullptr;
            } else if (kind->second != action_kind) {
                add((*action)->pos, in_quotes(*id) + " is not an action");
                *action = nullptr;
            }
        }
        if (text_of(session_record_) == nullptr) session_record_ = nullptr;
        session_read_ = true;
        session_ok_ = problems_.size() == before && session_opening_ != nullptr && session_closing_ != nullptr &&
                      session_record_ != nullptr;
    }

    // The rest of [session]'s checks, once every schema and action is read: the opening and closing
    // actions take no parameters, and the record's kind has a schema that makes it creatable. A
    // check that needs a file with problems is not made, and a note takes its place, at the key's
    // value. Game::session is set only when the table has no problem.
    void check_session(const std::set<std::string>& with_problems) {
        const std::size_t before = problems_.size();
        for (const Node* action : {session_opening_, session_closing_}) {
            if (action == nullptr) continue;
            const std::string& id = std::get<std::string>(action->data);
            const Document* doc = exp_.find(id);
            if (doc != nullptr && with_problems.count(doc->path) != 0) {
                add_note(action->pos, doc->path);
                continue;
            }
            const auto it = game_.actions.find(id);
            if (it != game_.actions.end() && !it->second.params.empty()) {
                add(action->pos, in_quotes(id) + " must take no parameters, as an opening or closing action does");
            }
        }
        if (session_record_ != nullptr) {
            const std::string& kind = std::get<std::string>(session_record_->data);
            const auto info = kinds_.find(kind);
            const auto schema = game_.schema.kinds.find(kind);
            if (info == kinds_.end() || schema == game_.schema.kinds.end()) {
                add(session_record_->pos, "no schema declares kind " + in_quotes(kind));
            } else if (with_problems.count(info->second.path) != 0) {
                add_note(session_record_->pos, info->second.path);
            } else if (!schema->second.creatable) {
                add(session_record_->pos, "kind " + in_quotes(kind) +
                                              " must be creatable, since the Storyteller makes each session's "
                                              "record with engine.create");
            }
        }
        if (session_ok_ && problems_.size() == before) {
            game_.session = SessionDecl{std::get<std::string>(session_opening_->data),
                                        std::get<std::string>(session_closing_->data),
                                        std::get<std::string>(session_record_->data)};
        }
    }

    // The text a node holds, or null after "expected text, got <type>" at the node; null for a
    // null node, with no problem.
    const std::string* text_of(const Node* node) {
        if (node == nullptr) return nullptr;
        const auto* text = std::get_if<std::string>(&node->data);
        if (text == nullptr) add(node->pos, expected(kind_name(ValueKind::Text), *node));
        return text;
    }

    // [owners] (design section 18, D-019): each key names an entry at the top level of the
    // experience, a directory or a file, experience.toml included. An entry at the top level is one
    // on disk under Experience::root, or, for an experience built in memory (an empty root), the
    // first name of a path the loader read (a .toml or .lua file). A key with a '/' in it, or one
    // starting with '.', names none.
    void read_owners(const Node& node) {
        const auto* owners = std::get_if<NodeTable>(&node.data);
        if (owners == nullptr) {
            add(node.key_pos, "'owners' must be a table");
            return;
        }
        for (std::size_t i = 0; i < owners->keys.size() && i < owners->values.size(); ++i) {
            const std::string& entry = owners->keys[i];
            const Node& owner = owners->values[i];
            if (top_entries_.find(entry) == top_entries_.end()) {
                add(owner.key_pos, "nothing named " + in_quotes(entry) + " at the top level to own");
            }
            if (const auto* name = std::get_if<std::string>(&owner.data)) {
                game_.owners[entry] = *name;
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

    // rules/schema/<kind>.toml declares <kind>. Its top-level keys are `values` and `audience`, the
    // audience of every value it declares that names none (design section 17).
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
        info.path = doc.path;
        // The file's default first, wherever it stands, since every declaration resolves against it.
        // One that is refused resolves as if it were not there.
        std::optional<Audience> file_audience;
        if (const Node* audience = doc.root.find("audience")) {
            file_audience = game_detail::read_audience(*audience, problems_);
        }
        std::vector<std::string> order;  // every value's name, in the order the file declares them
        std::vector<std::pair<std::string, const Node*>> named;  // stage six's keys, read after the values
        for (std::size_t i = 0; i < doc.root.keys.size() && i < doc.root.values.size(); ++i) {
            const std::string& key = doc.root.keys[i];
            const Node& node = doc.root.values[i];
            if (key == "audience") continue;  // read above
            if (key == "creatable" || key == "index" || key == "pronoun" || key == "voice" || key == "fade" ||
                key == "seen_through") {
                named.emplace_back(key, &node);
                continue;
            }
            if (key != "values") {
                add(node.key_pos, "unknown key " + in_quotes(key));
                continue;
            }
            const auto* values = std::get_if<NodeTable>(&node.data);
            if (values == nullptr) {
                add(node.key_pos, "'values' must be a table");
                continue;
            }
            for (std::size_t j = 0; j < values->keys.size() && j < values->values.size(); ++j) {
                const std::string& name = values->keys[j];
                const Node& decl = values->values[j];
                check_value_name(name, decl);
                Declared declared =
                    game_detail::read_decl(name, decl, DeclRole::Value, !lossy(doc.path), ids_, problems_);
                declared.decl.audience = declared.audience.value_or(file_audience.value_or(Audience::Everyone));
                if (info.values.emplace(name, std::move(declared)).second) order.push_back(name);
            }
        }

        KindSchema schema;
        schema.kind = kind;
        for (const auto& [name, declared] : info.values) {
            if (declared.usable) schema.values.emplace(name, declared.decl);
        }
        for (const std::string& name : order) {
            if (info.values.at(name).usable) schema.order.push_back(name);
        }
        for (const auto& [key, node] : named) read_kind_key(doc, kind, info, key, *node, schema);
        game_.schema.kinds.emplace(kind, std::move(schema));
    }

    // One of stage six's keys at the top level of a schema file (design section 8): `creatable`,
    // `index`, `pronoun`, `voice`, `fade` or `seen_through`. Each that names a value must name one
    // the file declares, of the right kind; one whose declaration could not be used gets no second
    // problem. A key with a problem leaves its member of `schema` at its default. `seen_through` is
    // only noted here, and checked against the player characters' schemas by check_seen_through.
    void read_kind_key(const Document& doc, const std::string& kind, KindInfo& info, const std::string& key,
                       const Node& node, KindSchema& schema) {
        if (key == "creatable") {
            if (const auto* b = std::get_if<bool>(&node.data)) {
                schema.creatable = *b;
            } else {
                add(node.pos, expected(kind_name(ValueKind::Boolean), node));
            }
            return;
        }
        if (key == "index") {
            if (const auto* b = std::get_if<bool>(&node.data); b != nullptr && !*b) {
                schema.indexed = false;
            } else if (const auto* name = std::get_if<std::string>(&node.data)) {
                if (names_value(doc, kind, info, key, *name, node, ValueKind::Text)) schema.index = *name;
            } else {
                add(node.pos, "'index' must name a text value or be false");
            }
            return;
        }
        const auto* name = std::get_if<std::string>(&node.data);
        if (name == nullptr) {
            add(node.pos, expected(kind_name(ValueKind::Text), node));
            return;
        }
        if (key == "pronoun") {
            if (names_value(doc, kind, info, key, *name, node, ValueKind::Text)) schema.pronoun = *name;
        } else if (key == "voice") {
            if (names_value(doc, kind, info, key, *name, node, ValueKind::Text)) schema.voice = *name;
        } else if (key == "fade") {
            if (names_value(doc, kind, info, key, *name, node, ValueKind::Boolean)) schema.fade = *name;
        } else {
            info.seen_through = &node;  // seen_through
        }
    }

    // Whether `name`, given by the top-level `key` of kind `kind`'s schema file, names a value the
    // file declares as `want`; a problem at the key's value if it does not. A file the loader may
    // have left keys out of gets no problem for a value that looks undeclared.
    bool names_value(const Document& doc, const std::string& kind, const KindInfo& info, const std::string& key,
                     const std::string& name, const Node& node, ValueKind want) {
        const auto it = info.values.find(name);
        if (it == info.values.end()) {
            if (!lossy(doc.path)) {
                add(node.pos, in_quotes(key) + " names " + in_quotes(name) + ", which is not a value of kind " +
                                  in_quotes(kind));
            }
            return false;
        }
        if (!it->second.usable) return false;  // its own problem is reported
        if (it->second.decl.kind != want) {
            add(node.pos, in_quotes(key) + " names " + in_quotes(name) + ", which is " + a_kind(it->second.decl.kind) +
                              ", not " + a_kind(want));
            return false;
        }
        return true;
    }

    // `seen_through = "<value>"` (design section 17, D-080): the value must be a list of references
    // declared on the schema of every player character's kind. One problem for each such kind that
    // does not declare it so, in kind order; a note instead when that kind's schema file, if it is
    // another file, has problems (`with_problems`). KindSchema::seen_through is set when there is
    // no problem.
    void check_seen_through(const std::set<std::string>& with_problems) {
        std::set<std::string> player_kinds;
        for (const std::string& player : game_.players) {
            const auto kind = kind_of_.find(player);
            if (kind != kind_of_.end()) player_kinds.insert(kind->second);
        }
        for (const auto& [kind, info] : kinds_) {
            if (info.seen_through == nullptr) continue;
            const Node& node = *info.seen_through;
            const std::string& name = std::get<std::string>(node.data);
            bool ok = true;
            for (const std::string& player_kind : player_kinds) {
                const auto player_info = kinds_.find(player_kind);
                if (player_info != kinds_.end()) {
                    const KindInfo& p = player_info->second;
                    if (p.path != info.path && with_problems.count(p.path) != 0) {
                        add_note(node.pos, p.path);
                        continue;
                    }
                    const auto value = p.values.find(name);
                    if (value != p.values.end() && !value->second.usable) continue;  // its own problem is reported
                    if (value != p.values.end() && value->second.decl.kind == ValueKind::List &&
                        value->second.decl.items == ValueKind::Reference) {
                        continue;
                    }
                }
                add(node.pos, "'seen_through' names " + in_quotes(name) +
                                  ", which is not a list of references in kind " + in_quotes(player_kind));
                ok = false;
            }
            if (ok) game_.schema.kinds[kind].seen_through = name;
        }
    }

    // A plain name, or an ID that a reference may name, such as a trait's (a value per trait).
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
        const Node* audience = nullptr;
        const Node* owner = nullptr;
        ParamNames params;
        for (std::size_t i = 0; i < doc.root.keys.size() && i < doc.root.values.size(); ++i) {
            const std::string& key = doc.root.keys[i];
            const Node& node = doc.root.values[i];
            if (key == "description") {
                read_text(node, action.description);
            } else if (key == "script") {
                action.pos = node.key_pos;
                read_script(doc, node, action);
            } else if (key == "params") {
                read_params(doc, node, action, params);
            } else if (key == "audience") {
                audience = &node;
            } else if (key == "owner") {
                owner = &node;
            } else {
                add(node.key_pos, "unknown key " + in_quotes(key));
            }
        }
        require(doc, {"description", "script"});
        read_visibility(doc, audience, owner, params, action);  // after `params`, wherever it stands
        game_.schema.actions.insert(action.id);
        game_.actions.emplace(action.id, std::move(action));
    }

    // An action's `audience` and `owner` (design section 17). `owner` names the reference
    // parameter whose character's player sees the action; it is required with audience "owner"
    // and allowed only then. It gets at most one problem, the first that applies, and none at all
    // when `params` was refused or the parameter it names could not be used (that problem is
    // already reported); and none about the audience when the audience is not known: refused, or
    // absent from a file the loader may have left it out of. action.owner is set only when the
    // audience is Owner and `owner` passed every check.
    void read_visibility(const Document& doc, const Node* audience_node, const Node* owner_node,
                         const ParamNames& params, ActionDecl& action) {
        bool audience_unknown = audience_node == nullptr && lossy(doc.path);
        if (audience_node != nullptr) {
            const std::optional<Audience> audience = game_detail::read_audience(*audience_node, problems_);
            if (audience) {
                action.audience = *audience;
            } else {
                audience_unknown = true;
            }
        }
        const bool seen_by_owner = action.audience == Audience::Owner;
        if (params.refused) return;

        if (owner_node == nullptr) {
            if (seen_by_owner && !lossy(doc.path)) {
                add(audience_node->key_pos, "an action seen by its owner must name its owner parameter with 'owner'");
            }
            return;
        }
        const auto* name = std::get_if<std::string>(&owner_node->data);
        if (name == nullptr) {
            add(owner_node->pos, expected(kind_name(ValueKind::Text), *owner_node));
            return;
        }
        const auto param = action.params.find(*name);
        if (param == action.params.end() && params.declared.count(*name) != 0) return;  // not usable
        if (!seen_by_owner && !audience_unknown) {
            add(owner_node->key_pos, "'owner' is allowed only with audience = \"owner\"");
            return;
        }
        if (param == action.params.end()) {
            // One the loader left out of a lossy file (a date) may only look missing.
            if (!lossy(doc.path)) add(owner_node->pos, "'owner' names no parameter " + in_quotes(*name));
            return;
        }
        if (param->second.kind != ValueKind::Reference) {
            add(owner_node->pos, "'owner' must name a reference parameter, and " + in_quotes(*name) + " is " +
                                     a_kind(param->second.kind));
            return;
        }
        if (seen_by_owner) action.owner = *name;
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

    void read_params(const Document& doc, const Node& node, ActionDecl& action, ParamNames& names) {
        const auto* params = std::get_if<NodeTable>(&node.data);
        if (params == nullptr) {
            add(node.key_pos, "'params' must be a table");
            names.refused = true;
            return;
        }
        for (std::size_t i = 0; i < params->keys.size() && i < params->values.size(); ++i) {
            const std::string& name = params->keys[i];
            names.declared.insert(name);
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
        if (with_problems_.count(info.path) != 0) {
            add_note(first_key_pos(doc), info.path);
            return;
        }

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

    // lint.toml (design section 18, D-060): an array of tables `rule`, and nothing else. Its rules go
    // into the Game only if the file has no problem at all; otherwise its problems are the report.
    // A file the loader may have left keys out of gets no problem for a key that looks missing.
    void read_lint(const Document& doc) {
        const std::size_t first = problems_.size();
        std::vector<LintRule> rules;
        for (std::size_t i = 0; i < doc.root.keys.size() && i < doc.root.values.size(); ++i) {
            const std::string& key = doc.root.keys[i];
            const Node& node = doc.root.values[i];
            if (key != "rule") {
                add(node.key_pos, "unknown key " + in_quotes(key));
                continue;
            }
            const auto* array = std::get_if<NodeArray>(&node.data);
            if (array == nullptr) {
                add(node.key_pos, "'rule' must be an array of tables");
                continue;
            }
            for (const Node& item : array->items) {
                const auto* table = std::get_if<NodeTable>(&item.data);
                if (table == nullptr) {
                    add(item.pos, "'rule' must be an array of tables");
                    continue;
                }
                rules.push_back(read_rule(doc, item, *table));
            }
        }
        if (problems_.size() == first && !lossy(doc.path)) game_.lint_rules = std::move(rules);
    }

    // One [[rule]]: `files`, and at least one of `require`, `name`, `max_length` and `max_items`;
    // `message` may be added.
    LintRule read_rule(const Document& doc, const Node& node, const NodeTable& table) {
        LintRule rule;
        rule.line = node.pos.line;
        bool files = false;
        bool checks = false;
        for (std::size_t i = 0; i < table.keys.size() && i < table.values.size(); ++i) {
            const std::string& key = table.keys[i];
            const Node& value = table.values[i];
            if (key == "files") {
                files = true;
                read_pattern(value, false, rule.files);
            } else if (key == "name") {
                checks = true;
                std::string pattern;
                if (read_pattern(value, true, pattern)) rule.name = std::move(pattern);
            } else if (key == "require") {
                checks = true;
                read_require(value, rule.require);
            } else if (key == "max_length") {
                checks = true;
                read_limits(key, value, 1, rule.max_length);
            } else if (key == "max_items") {
                checks = true;
                read_limits(key, value, 0, rule.max_items);
            } else if (key == "message") {
                read_text(value, rule.message);
            } else {
                add(value.key_pos, "unknown key " + in_quotes(key) + " in a rule");
            }
        }
        if (!lossy(doc.path)) {
            if (!files) add(node.pos, "missing key 'files'");
            if (!checks) {
                add(node.pos, "a rule must check something: give it 'require', 'name', 'max_length' or 'max_items'");
            }
        }
        return rule;
    }

    // A rule's `files` or `name`: text that pattern_problem accepts.
    bool read_pattern(const Node& node, bool for_name, std::string& out) {
        const auto* text = std::get_if<std::string>(&node.data);
        if (text == nullptr) {
            add(node.pos, expected(kind_name(ValueKind::Text), node));
            return false;
        }
        const std::string problem = game_detail::pattern_problem(*text, for_name);
        if (!problem.empty()) {
            add(node.pos, "bad pattern " + in_quotes(*text) + ": " + problem);
            return false;
        }
        out = *text;
        return true;
    }

    // `require`: a list of value names.
    void read_require(const Node& node, std::vector<std::string>& out) {
        const auto* array = std::get_if<NodeArray>(&node.data);
        if (array == nullptr) {
            add(node.pos, expected(kind_name(ValueKind::List), node));
            return;
        }
        for (const Node& item : array->items) {
            const auto* name = std::get_if<std::string>(&item.data);
            if (name == nullptr) {
                add(item.pos, expected(kind_name(ValueKind::Text), item));
                continue;
            }
            check_declared(*name, item.pos);
            out.push_back(*name);
        }
    }

    // `max_length` or `max_items`: a table from a value name to a whole number of at least `least`.
    void read_limits(const std::string& key, const Node& node, std::int64_t least,
                     std::map<std::string, std::int64_t>& out) {
        const auto* limits = std::get_if<NodeTable>(&node.data);
        if (limits == nullptr) {
            add(node.key_pos, in_quotes(key) + " must be a table");
            return;
        }
        for (std::size_t i = 0; i < limits->keys.size() && i < limits->values.size(); ++i) {
            const std::string& name = limits->keys[i];
            const Node& value = limits->values[i];
            check_declared(name, value.key_pos);
            const std::optional<std::int64_t> n = game_detail::read_integer(value, problems_);
            if (!n) continue;
            if (*n < least) {
                add(value.pos, in_quotes(name) + " must be at least " + std::to_string(least) + ", not " +
                                   std::to_string(*n));
                continue;
            }
            out[name] = *n;
        }
    }

    // A value name in the rule file must be one that some schema declares. If none does while a
    // schema file has problems, that file may be what declares it: a note, not a problem.
    void check_declared(const std::string& name, const SourcePos& pos) {
        std::vector<const std::string*> unread;  // schema files with problems
        for (const auto& [kind, info] : kinds_) {
            if (info.values.count(name) != 0) return;
            if (with_problems_.count(info.path) != 0) unread.push_back(&info.path);
        }
        if (unread.empty()) {
            add(pos, "no schema declares a value " + in_quotes(name));
            return;
        }
        for (const std::string* path : unread) add_note(pos, *path);
    }

    const Experience& exp_;
    std::vector<Problem>& problems_;
    std::vector<Note>* notes_;
    std::set<std::pair<std::string, std::string>> noted_;  // (file, file it needed) with a note
    std::set<std::string> with_problems_;  // files with problems, once schemas and actions are read
    Game game_;
    IdSet ids_;                                   // what a reference may name: every ID but a schema's
    std::map<std::string, std::string> kind_of_;  // every file's ID, a schema's included -> kind
    std::set<std::string> lossy_;                 // files the loader may have left keys out of
    std::set<PosKey> not_flat_;                   // where the loader reported a value as not flat
    std::set<std::string, std::less<>> top_entries_;  // names at the top level of the experience
    std::map<std::string, KindInfo> kinds_;       // by kind
    bool start_ok_ = false;                       // `start` names a scene
    const Node* scene_of_ = nullptr;              // `scene`'s `of` and `value`, once what needs only IDs passed
    const Node* scene_value_ = nullptr;
    std::vector<PendingStatus> status_;           // the status lines whose own reads passed, in order
    bool session_read_ = false;                   // experience.toml has a [session] table
    bool session_ok_ = false;                     // ... with all three keys texts, and no problem so far
    const Node* session_opening_ = nullptr;       // [session]'s keys; an action key only if it names an action,
    const Node* session_closing_ = nullptr;       // and each only if it is a text
    const Node* session_record_ = nullptr;
};

}  // namespace

Game build_game(const Experience& exp, std::vector<Problem>& problems, std::vector<Note>* notes) {
    return Builder(exp, problems, notes).build();
}

void sort_notes(std::vector<Note>& notes) {
    std::sort(notes.begin(), notes.end(), note_before);
}

const std::string* owner_of(const Game& game, std::string_view path) {
    const auto it = game.owners.find(std::string(path.substr(0, path.find('/'))));
    return it == game.owners.end() ? nullptr : &it->second;
}

}  // namespace engine
