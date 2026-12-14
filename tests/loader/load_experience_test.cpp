// load_experience on the fixtures in fixtures/, and on copies written at run time under the build
// directory (LOADER_SCRATCH_DIR) for anything that needs \r\n or a byte-order mark, which a
// committed file could not keep (.gitattributes is eol=lf).
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <variant>
#include <vector>

#include "check.hpp"
#include "engine/loader.hpp"

#ifndef LOADER_SCRATCH_DIR
#error "LOADER_SCRATCH_DIR must name a writable directory in the build tree"
#endif

namespace {

namespace fs = std::filesystem;
using engine::Document;
using engine::Experience;
using engine::FileRole;
using engine::Node;
using engine::NodeArray;
using engine::NodeTable;
using engine::Problem;
using engine::format_problem;
using engine::load_experience;

const std::string flat_hint = "; to name a value with a dot, quote the key, as in \"attribute.charisma\" = 3";

std::vector<std::string> formatted(const std::vector<Problem>& problems) {
    std::vector<std::string> out;
    for (const Problem& p : problems) out.push_back(format_problem(p));
    return out;
}

void expect_problems(const Experience& exp, const std::vector<std::string>& expected) {
    const std::vector<std::string> got = formatted(exp.problems);
    CHECK(got == expected);
    if (got != expected) {
        for (const std::string& line : got) std::cerr << "    got: " << line << '\n';
    }
}

std::string where(const engine::SourcePos& p) {
    return p.file + ':' + std::to_string(p.line) + ':' + std::to_string(p.column);
}

// --- deep comparison, for "two loads give identical results" ---------------------------------

bool same_pos(const engine::SourcePos& a, const engine::SourcePos& b) {
    return a.file == b.file && a.line == b.line && a.column == b.column;
}

bool same_node(const Node& a, const Node& b);

bool same_table(const NodeTable& a, const NodeTable& b) {
    if (a.keys != b.keys || a.values.size() != b.values.size()) return false;
    for (std::size_t i = 0; i < a.values.size(); ++i) {
        if (!same_node(a.values[i], b.values[i])) return false;
    }
    return true;
}

bool same_node(const Node& a, const Node& b) {
    if (!same_pos(a.pos, b.pos) || !same_pos(a.key_pos, b.key_pos)) return false;
    if (a.data.index() != b.data.index()) return false;
    if (const auto* t = std::get_if<NodeTable>(&a.data)) return same_table(*t, std::get<NodeTable>(b.data));
    if (const auto* arr = std::get_if<NodeArray>(&a.data)) {
        const NodeArray& other = std::get<NodeArray>(b.data);
        if (arr->items.size() != other.items.size()) return false;
        for (std::size_t i = 0; i < arr->items.size(); ++i) {
            if (!same_node(arr->items[i], other.items[i])) return false;
        }
        return true;
    }
    if (const auto* i = std::get_if<std::int64_t>(&a.data)) return *i == std::get<std::int64_t>(b.data);
    if (const auto* d = std::get_if<double>(&a.data)) return *d == std::get<double>(b.data);
    if (const auto* v = std::get_if<bool>(&a.data)) return *v == std::get<bool>(b.data);
    return std::get<std::string>(a.data) == std::get<std::string>(b.data);
}

bool same_documents(const Experience& a, const Experience& b) {
    if (a.documents.size() != b.documents.size()) return false;
    for (std::size_t i = 0; i < a.documents.size(); ++i) {
        const Document& x = a.documents[i];
        const Document& y = b.documents[i];
        if (x.path != y.path || x.role != y.role || x.kind != y.kind || x.id != y.id) return false;
        if (!same_table(x.root, y.root)) return false;
    }
    return true;
}

bool same_experience(const Experience& a, const Experience& b) {
    return same_documents(a, b) && formatted(a.problems) == formatted(b.problems) &&
           a.scripts == b.scripts && a.content_hash == b.content_hash;
}

// --- scratch files ----------------------------------------------------------------------------

fs::path scratch(const std::string& name) {
    const fs::path dir = fs::path(LOADER_SCRATCH_DIR) / name;
    fs::remove_all(dir);
    fs::create_directories(dir.parent_path());
    return dir;
}

fs::path copy_fixture(const std::string& fixture, const std::string& name) {
    const fs::path dir = scratch(name);
    fs::copy(fs::path("fixtures") / fixture, dir, fs::copy_options::recursive);
    return dir;
}

std::string read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void write_file(const fs::path& path, std::string_view bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    CHECK(static_cast<bool>(out));
}

std::string to_crlf(std::string_view text) {
    std::string out;
    for (char c : text) {
        if (c == '\n') out.push_back('\r');
        out.push_back(c);
    }
    return out;
}

// --- tests --------------------------------------------------------------------------------------

void test_good_fixture() {
    const Experience exp = load_experience("fixtures/good");
    expect_problems(exp, {});

    struct Expected {
        std::string path;
        FileRole role;
        std::string kind;
        std::string id;
    };
    const std::vector<Expected> expected = {
        {"characters/marcus.toml", FileRole::Entity, "character", "character.marcus"},
        {"experience.toml", FileRole::Experience, "", ""},
        {"rules/actions/check.toml", FileRole::Entity, "action", "action.check"},
        {"rules/attributes/charisma.toml", FileRole::Entity, "attribute", "attribute.charisma"},
        {"rules/schema/character.toml", FileRole::Entity, "schema", "schema.character"},
        {"scenes/elysium_gate.toml", FileRole::Entity, "scene", "scene.elysium_gate"},
        {"scenes/tests/gate_guard.toml", FileRole::TestCase, "", ""},
        {"setting/facts/prince.toml", FileRole::Entity, "fact", "fact.prince"},
    };
    CHECK_EQ(exp.documents.size(), expected.size());
    for (std::size_t i = 0; i < expected.size() && i < exp.documents.size(); ++i) {
        const Document& doc = exp.documents[i];
        CHECK_EQ(doc.path, expected[i].path);
        CHECK(doc.role == expected[i].role);
        CHECK_EQ(doc.kind, expected[i].kind);
        CHECK_EQ(doc.id, expected[i].id);
    }

    const Document* gate = exp.find("scene.elysium_gate");
    CHECK(gate != nullptr);
    if (gate) {
        CHECK_EQ(gate->path, std::string("scenes/elysium_gate.toml"));
        const Node* title = gate->root.find("title");
        CHECK(title != nullptr);
        if (title) CHECK_EQ(std::get<std::string>(title->data), std::string("The Elysium Gate"));
    }
    CHECK(exp.find("scene.nowhere") == nullptr);
    CHECK(exp.find("") == nullptr);

    // Key and value positions, through the loader.
    const Document* marcus = exp.find("character.marcus");
    CHECK(marcus != nullptr);
    if (marcus) {
        const Node* hunger = marcus->root.find("hunger");
        CHECK(hunger != nullptr);
        if (hunger) {
            CHECK_EQ(where(hunger->key_pos), std::string("characters/marcus.toml:3:3"));
            CHECK_EQ(where(hunger->pos), std::string("characters/marcus.toml:3:12"));
        }
        CHECK(marcus->root.find("attribute.charisma") != nullptr);
    }

    // Schema and action files may hold tables.
    const Document* schema = exp.find("schema.character");
    CHECK(schema != nullptr);
    if (schema) CHECK(schema->root.keys == (std::vector<std::string>{"values"}));

    // Scripts: every .lua file, by relative path. Dot directories and other files are ignored.
    CHECK_EQ(exp.scripts.size(), std::size_t{1});
    const auto script = exp.scripts.find("rules/actions/check.lua");
    CHECK(script != exp.scripts.end());
    if (script != exp.scripts.end()) {
        CHECK_EQ(script->second, std::string("return function(args)\n  return args.pool\nend\n"));
    }

    CHECK_EQ(exp.root, fs::path("fixtures/good"));
    CHECK_EQ(exp.content_hash.size(), std::size_t{16});
    CHECK_EQ(exp.content_hash.find_first_not_of("0123456789abcdef"), std::string::npos);
}

void test_syntax_error() {
    const Experience exp = load_experience("fixtures/syntax_error");
    expect_problems(exp, {"scenes/broken.toml:3:10: error while parsing key-value pair: expected '=', saw '\"'"});
    // The file was parsed (and failed), so it is still a document, with an empty table.
    const Document* broken = exp.find("scene.broken");
    CHECK(broken != nullptr);
    if (broken) CHECK(broken->root.keys.empty());
}

void test_flatness() {
    const Experience exp = load_experience("fixtures/flat");
    // Only the character file: the schema, action and test-case files hold the same tables.
    // Sorted by line as a number, so line 10 comes last.
    expect_problems(exp, {
                             "characters/marcus.toml:2:1: entity files must be flat: 'attribute' is a table" + flat_hint,
                             "characters/marcus.toml:3:1: entity files must be flat: 'tags' is an array of arrays",
                             "characters/marcus.toml:4:1: entity files must be flat: 'gear' is a table" + flat_hint,
                             "characters/marcus.toml:7:2: entity files must be flat: 'stats' is a table" + flat_hint,
                             "characters/marcus.toml:10:3: entity files must be flat: 'items' is a table" + flat_hint,
                         });
}

void test_one_directory_per_kind() {
    const Experience exp = load_experience("fixtures/kind_clash");
    const std::string tail = "; each kind of entity must live in one directory";
    expect_problems(exp, {
                             "scenes/actions/alpha.toml:1:1: kind 'action' already comes from directory 'rules/actions'" + tail,
                             "setting/actions/gamma.toml:1:1: kind 'action' already comes from directory 'rules/actions'" + tail,
                             "setting/facts/prince.toml:1:1: kind 'fact' already comes from directory 'lore/fact'" + tail,
                         });
}

void test_missing_experience_file() {
    const Experience exp = load_experience("fixtures/no_experience");
    expect_problems(exp, {"experience.toml:1:1: missing experience.toml"});
    CHECK(exp.find("scene.alone") != nullptr);
}

void test_dates() {
    const Experience exp = load_experience("fixtures/dates");
    // The inline table on line 4 also breaks the flatness rule for a scene.
    expect_problems(exp, {
                             "scenes/dated.toml:2:8: dates and times are not supported",
                             "scenes/dated.toml:3:10: dates and times are not supported",
                             "scenes/dated.toml:4:1: entity files must be flat: 'at' is a table" + flat_hint,
                             "scenes/dated.toml:4:14: dates and times are not supported",
                         });
    const Document* dated = exp.find("scene.dated");
    CHECK(dated != nullptr);
    if (dated) CHECK(dated->root.keys == (std::vector<std::string>{"title", "times", "at"}));
}

void test_bad_paths() {
    const Experience exp = load_experience("fixtures/bad_paths");
    const std::string bad = "names must use lower-case letters, digits and underscores, starting with a letter: ";
    expect_problems(exp, {
                             "Lore/crown.toml:1:1: " + bad + "'Lore'",
                             "engines/core.toml:1:1: the kind 'engine' is reserved for the engine",
                             "notes.toml:1:1: files at the top level must be experience.toml or lint.toml; put "
                             "content in a domain directory",
                             "rules/Helper.lua:1:1: " + bad + "'Helper'",
                             "scenes/2nd_act.toml:1:1: " + bad + "'2nd_act'",
                             "scenes/Bad_Name.toml:1:1: " + bad + "'Bad_Name'",
                             "scenes/tests/Bad_Test.toml:1:1: " + bad + "'Bad_Test'",
                         });
    // Files that break a path rule are not parsed and not stored. scenes/Bad_Name.toml also holds
    // a syntax error, which must not be reported.
    CHECK_EQ(exp.documents.size(), std::size_t{2});
    if (exp.documents.size() == 2) {
        CHECK_EQ(exp.documents[0].path, std::string("experience.toml"));
        CHECK_EQ(exp.documents[1].path, std::string("scenes/fine.toml"));
    }
    // Scripts under tests/ are read too; a badly named one is not.
    CHECK(exp.scripts == (std::map<std::string, std::string>{{"rules/good.lua", "return 2\n"},
                                                             {"rules/tests/check_test.lua", "return 3\n"}}));
}

void test_fixed_hash() {
    // The bytes hashed are
    //   "experience.toml" 0 "name = \"Hash pair\"\n" 0 "scenes/start.toml" 0 "title = \"Start\"\n" 0
    // and FNV-1a 64 of them, worked out with big integers outside the engine, is d32da5f6ae61fa7c.
    const Experience exp = load_experience("fixtures/hash_pair");
    expect_problems(exp, {});
    CHECK_EQ(exp.content_hash, std::string("d32da5f6ae61fa7c"));
}

void test_whole_path_order() {
    // The walk sorts one directory at a time, so it meets the directory scenes/act/ before
    // scenes/act.toml ("act" < "act.toml"). By whole path, scenes/act.toml comes first ('.' < '/').
    const Experience exp = load_experience("fixtures/path_order");
    expect_problems(exp, {});
    std::vector<std::string> paths;
    for (const Document& doc : exp.documents) paths.push_back(doc.path);
    CHECK(paths == (std::vector<std::string>{"experience.toml", "scenes/act.toml", "scenes/act/x.toml"}));
    // FNV-1a 64 of the three files in that order, worked out outside the engine. In the walk's
    // order the hash would be 65b9775e60ac0bcb.
    CHECK_EQ(exp.content_hash, std::string("a2755f6eea32c3a9"));
}

void test_hash_ignores_line_endings_and_tests() {
    const fs::path dir = copy_fixture("good", "hash_good");
    const Experience before = load_experience(dir);
    expect_problems(before, {});

    // Rewrite every file with \r\n line endings: same documents, scripts and hash.
    for (const auto& entry : fs::recursive_directory_iterator(dir)) {
        if (entry.is_regular_file()) write_file(entry.path(), to_crlf(read_file(entry.path())));
    }
    CHECK(read_file(dir / "rules/actions/check.lua").find('\r') != std::string::npos);
    const Experience crlf = load_experience(dir);
    CHECK_EQ(crlf.content_hash, before.content_hash);
    CHECK(same_documents(crlf, before));
    CHECK(crlf.scripts == before.scripts);
    expect_problems(crlf, {});

    // A byte-order mark on a TOML file changes nothing either.
    write_file(dir / "scenes/elysium_gate.toml", "\xEF\xBB\xBF" + read_file(dir / "scenes/elysium_gate.toml"));
    const Experience bom = load_experience(dir);
    CHECK_EQ(bom.content_hash, before.content_hash);
    CHECK(same_documents(bom, before));

    // Files under tests/, files that are neither .toml nor .lua, and dot files do not count.
    write_file(dir / "scenes/tests/gate_guard.toml", "scene = \"scene.elsewhere\"\n");
    write_file(dir / "scenes/tests/another.toml", "x = 1\n");
    write_file(dir / "rules/tests/helper.lua", "return 0\n");
    write_file(dir / "rules/README.md", "changed\n");
    write_file(dir / ".drafts/broken.toml", "changed = \n");
    write_file(dir / ".hidden.lua", "changed\n");
    const Experience unchanged = load_experience(dir);
    CHECK_EQ(unchanged.content_hash, before.content_hash);
}

void test_hash_changes_with_content() {
    const fs::path dir = copy_fixture("good", "hash_changes");
    const std::string original = load_experience(dir).content_hash;
    std::vector<std::string> seen = {original};

    auto expect_new_hash = [&](const char* what) {
        const std::string h = load_experience(dir).content_hash;
        for (const std::string& old : seen) {
            if (h == old) {
                std::cerr << "    hash did not change after: " << what << '\n';
                CHECK(h != old);
            }
        }
        seen.push_back(h);
    };

    write_file(dir / "scenes/elysium_gate.toml", "title = \"The Elysium Gate\"\ncast = []\n");
    expect_new_hash("editing an entity");
    write_file(dir / "rules/actions/check.lua", "return function(args) return 0 end\n");
    expect_new_hash("editing a script");
    write_file(dir / "experience.toml", read_file(dir / "experience.toml") + "# a comment\n");
    expect_new_hash("adding a comment to experience.toml");
    write_file(dir / "scenes/new_scene.toml", "title = \"New\"\n");
    expect_new_hash("adding an entity");
    fs::rename(dir / "scenes/new_scene.toml", dir / "scenes/renamed.toml");
    expect_new_hash("renaming an entity");
    write_file(dir / "rules/extra.lua", "return 1\n");
    expect_new_hash("adding a script");
    // Files that break a path rule are reported, and still count.
    write_file(dir / "notes.toml", "note = 1\n");
    expect_new_hash("adding a top-level file");
    write_file(dir / "rules/Helper.lua", "return 1\n");
    expect_new_hash("adding a badly named script");
}

void test_lua_crlf() {
    const fs::path dir = scratch("lua_crlf");
    write_file(dir / "experience.toml", "name = \"Lua\"\r\n");
    write_file(dir / "rules/actions/check.lua", "local x = 1\r\nreturn x\r\n");
    write_file(dir / "rules/lone_cr.lua", "a\rb\r\n");
    const Experience exp = load_experience(dir);
    expect_problems(exp, {});
    CHECK(exp.scripts == (std::map<std::string, std::string>{{"rules/actions/check.lua", "local x = 1\nreturn x\n"},
                                                             {"rules/lone_cr.lua", "a\rb\n"}}));
}

void test_bom_and_crlf_positions() {
    const fs::path dir = scratch("bom_crlf");
    write_file(dir / "experience.toml", "\xEF\xBB\xBFname = \"Bom\"\r\nstart = \"scene.a\"\r\n");
    write_file(dir / "scenes/a.toml", "\xEF\xBB\xBFtitle = \"\"\"\r\nTwo\r\nlines\"\"\"\r\n  mood = 1\r\n");
    const Experience exp = load_experience(dir);
    expect_problems(exp, {});
    const Document* a = exp.find("scene.a");
    CHECK(a != nullptr);
    if (a) {
        const Node* title = a->root.find("title");
        CHECK(title != nullptr);
        if (title) {
            CHECK_EQ(std::get<std::string>(title->data), std::string("Two\nlines"));
            CHECK_EQ(where(title->key_pos), std::string("scenes/a.toml:1:1"));
        }
        const Node* mood = a->root.find("mood");
        CHECK(mood != nullptr);
        if (mood) CHECK_EQ(where(mood->key_pos), std::string("scenes/a.toml:4:3"));
    }
}

// --- links ------------------------------------------------------------------------------------

// Makes `link` lead to the directory `target`: a symbolic link where the library can make one,
// otherwise (libstdc++ on Windows cannot) a junction made by cmd's mklink. False if neither works.
bool make_directory_link(const fs::path& target, const fs::path& link) {
    std::error_code ec;
    fs::create_directory_symlink(target, link, ec);
    if (!ec) return true;
#ifdef _WIN32
    try {
        const std::string command = "mklink /J \"" + fs::path(link).make_preferred().string() + "\" \"" +
                                    fs::path(target).make_preferred().string() + "\" >NUL";
        return std::system(command.c_str()) == 0;
    } catch (...) {
        return false;
    }
#else
    return false;
#endif
}

// Removes a link without touching what it leads to. fs::remove_all must never meet a link on
// Windows: it sees a junction as a directory and would follow it.
void remove_link(const fs::path& link) {
    std::error_code ec;
    fs::remove(link, ec);
}

void test_directory_links() {
    // Two experiences, one cycle each, so that if cycles stopped being caught the walk would run
    // down one chain until the path got too long, not branch at every level.
    const fs::path base = fs::absolute(fs::path(LOADER_SCRATCH_DIR) / "links");
    const fs::path first = base / "experience";
    const fs::path second = base / "home_link";
    const std::vector<fs::path> links = {first / "scenes/loop", first / "scenes/more", second / "scenes/home"};
    for (const fs::path& link : links) remove_link(link);  // left behind by a run that stopped early
    scratch("links");
    write_file(first / "experience.toml", "name = \"Links\"\n");
    write_file(first / "scenes/a.toml", "title = \"A\"\n");
    write_file(base / "outside/b.toml", "title = \"B\"\n");
    write_file(second / "experience.toml", "name = \"Home link\"\n");
    write_file(second / "scenes/a.toml", "title = \"A\"\n");

    if (make_directory_link(first / "scenes", links[0]) && make_directory_link(base / "outside", links[1]) &&
        make_directory_link(second, links[2])) {
        // A link back to a directory the walk is inside is reported, not entered; any other link to
        // a directory is followed, the same on both platforms.
        const Experience exp = load_experience(first);
        expect_problems(exp, {
            "scenes/loop:1:1: this directory leads back to 'scenes', which contains it, so it is not read",
        });
        std::vector<std::string> paths;
        for (const Document& doc : exp.documents) paths.push_back(doc.path);
        CHECK(paths == (std::vector<std::string>{"experience.toml", "scenes/a.toml", "scenes/more/b.toml"}));
        CHECK(exp.find("more.b") != nullptr);

        const Experience home = load_experience(second);
        expect_problems(home, {
            "scenes/home:1:1: this directory leads back to the experience root, which contains it, so it is not read",
        });
        CHECK_EQ(home.documents.size(), std::size_t{2});
    } else {
        std::cerr << "    note: cannot make a directory link here, so test_directory_links checked nothing\n";
    }
    for (const fs::path& link : links) remove_link(link);
}

void test_unreadable_entry() {
    // A link that leads nowhere is listed but cannot be read; it is reported, not dropped. libstdc++
    // on Windows cannot make a file symlink, so this runs where it can (Linux).
    const fs::path dir = fs::absolute(fs::path(LOADER_SCRATCH_DIR) / "dangling");
    remove_link(dir / "scenes/gone.toml");
    scratch("dangling");
    write_file(dir / "experience.toml", "name = \"Dangling\"\n");
    write_file(dir / "scenes/a.toml", "title = \"A\"\n");
    std::error_code ec;
    fs::create_symlink(dir / "nowhere.toml", dir / "scenes/gone.toml", ec);
    if (ec) {
        std::cerr << "    note: cannot make a symbolic link here, so test_unreadable_entry checked nothing\n";
        return;
    }
    const Experience exp = load_experience(dir);
    expect_problems(exp, {"scenes/gone.toml:1:1: cannot read this file or directory"});
    CHECK(exp.find("scene.a") != nullptr);
    remove_link(dir / "scenes/gone.toml");
}

void test_repeatable() {
    for (const char* fixture : {"fixtures/good", "fixtures/bad_paths", "fixtures/flat", "fixtures/kind_clash"}) {
        const Experience first = load_experience(fixture);
        const Experience second = load_experience(fixture);
        CHECK(same_experience(first, second));
    }
}

void test_not_a_directory() {
    bool threw = false;
    try {
        load_experience("fixtures/does_not_exist");
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);

    threw = false;
    try {
        load_experience("fixtures/good/experience.toml");
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
}

}  // namespace

int main() {
    test_good_fixture();
    test_syntax_error();
    test_flatness();
    test_one_directory_per_kind();
    test_missing_experience_file();
    test_dates();
    test_bad_paths();
    test_fixed_hash();
    test_hash_ignores_line_endings_and_tests();
    test_hash_changes_with_content();
    test_lua_crlf();
    test_bom_and_crlf_positions();
    test_whole_path_order();
    test_directory_links();
    test_unreadable_entry();
    test_repeatable();
    test_not_a_directory();

    const int result = test_result();
    // A passing run leaves nothing behind; a failing one keeps its scratch files to look at.
    if (result == 0) {
        std::error_code ec;
        fs::remove_all(LOADER_SCRATCH_DIR, ec);
    }
    return result;
}
