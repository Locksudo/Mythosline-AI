// What values an experience's entities have (BRIEF-S7-12, test 5; choice 10; design section 15, D-113), as one
// line of JSON: whole, for the two samples and for fixtures/described, whose schemas use every key a value
// may have. The starter's is checked by its form alone, since its sheet changes. An experience with problems
// writes nothing on standard output, and on standard error the problems as validate prints them.
#include <string>
#include <vector>

#include "command.hpp"

namespace {

using namespace turns_test;

Ran describe(const std::string& experience) {
    return mythosline({"describe", experience});
}

void whole() {
    for (const std::string& name : {std::string("v5_sample"), std::string("v5_coterie"), std::string("described")}) {
        const bool fixture = name == "described";
        const Ran ran = describe((fixture ? "fixtures/" : "../../examples/") + name);
        CHECK_EQ(ran.code, 0);
        CHECK_EQ(ran.err, "");
        CHECK_EQ(lines_in(ran.out).size(), std::size_t{1});
        check_expected(ran.out, "describe_" + name + ".json");
    }
}

// The fields of a description, in their order, and the kinds in the order of their names.
void form() {
    using ordered = nlohmann::ordered_json;
    const std::vector<std::string> experiences = {"../../examples/v5_starter", "fixtures/described"};
    for (const std::string& experience : experiences) {
        const Ran ran = describe(experience);
        CHECK_EQ(ran.code, 0);
        CHECK_EQ(lines_in(ran.out).size(), std::size_t{1});
        const ordered d = ordered::parse(ran.out, nullptr, false);
        CHECK(d.is_object());
        if (!d.is_object()) return;
        std::vector<std::string> fields;
        for (const auto& [field, value] : d.items()) fields.push_back(field);
        check_lines(fields, {"experience", "players", "kinds"});
        bool character = false;
        std::string before;
        for (const ordered& kind : d["kinds"]) {
            const std::string name = kind.value("kind", "");
            CHECK(before < name);
            before = name;
            character = character || name == "character";
            CHECK(kind["values"].is_array());
        }
        CHECK(character);
    }
}

void with_problems() {
    const Ran ran = describe("fixtures/broken_ref");
    CHECK_EQ(ran.code, 1);
    CHECK_EQ(ran.out, "");
    CHECK_EQ(ran.err, "scenes/elysium_gate.toml:2:9: unknown reference 'character.marcuss'\n");

    const Ran nowhere = describe("fixtures/nowhere");
    CHECK_EQ(nowhere.code, 1);
    CHECK_EQ(nowhere.out, "");
    CHECK_EQ(nowhere.err, "'fixtures/nowhere' is not a readable directory\n");
}

void mistakes_in_the_command_line() {
    const std::string usage = "; usage: mythosline describe <experience>\n";
    CHECK_EQ(mythosline({"describe"}).err, "mythosline: missing <experience>" + usage);
    CHECK_EQ(mythosline({"describe", "a", "b"}).err, "mythosline: unexpected argument 'b'" + usage);
    CHECK_EQ(mythosline({"describe", "a", "--as", "b"}).err, "mythosline: unknown option '--as'" + usage);
    CHECK_EQ(mythosline({"describe"}).code, 2);
}

}  // namespace

int main() {
    whole();
    form();
    with_problems();
    mistakes_in_the_command_line();
    return test_result();
}
