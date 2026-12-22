// `mythosline describe` (BRIEF-S7-12; design sections 13 and 15, D-113): what values an experience's
// entities have, as one line of JSON, so that a front-end can draw a character sheet for any ruleset
// without reading its files. It says what values there are, never what they hold.
#include <exception>
#include <optional>
#include <string>
#include <utility>

#include "cli.hpp"
#include "engine/schema.hpp"
#include "messages.hpp"

namespace engine::cli {

namespace {

const char* audience_word(Audience audience) {
    switch (audience) {
        case Audience::Everyone:
            return "everyone";
        case Audience::Owner:
            return "owner";
        case Audience::Storyteller:
            return "storyteller";
    }
    return "";  // not reached
}

// One value as its schema file declares it, with those of its limits, and its default, that the file gives.
ojson value_described(const ValueDecl& decl) {
    ojson v = ojson::object();
    v["name"] = decl.name;
    v["type"] = kind_name(decl.kind);
    if (decl.items) v["items"] = kind_name(*decl.items);
    if (decl.min) v["min"] = *decl.min;
    if (decl.max) v["max"] = *decl.max;
    if (decl.max_length) v["max_length"] = *decl.max_length;
    if (decl.max_items) v["max_items"] = *decl.max_items;
    if (decl.default_value) v["default"] = value_json(*decl.default_value);
    v["audience"] = audience_word(decl.audience);
    v["storyteller"] = decl.storyteller;
    return v;
}

// A kind's values in the order its schema file declares them.
ojson kind_described(const KindSchema& kind) {
    ojson k = ojson::object();
    k["kind"] = kind.kind;
    if (!kind.pronoun.empty()) k["pronoun"] = kind.pronoun;
    if (!kind.voice.empty()) k["voice"] = kind.voice;
    ojson values = ojson::array();
    for (const std::string& name : kind.order) values.push_back(value_described(kind.values.at(name)));
    k["values"] = std::move(values);
    return k;
}

}  // namespace

int run_describe(const std::filesystem::path& experience, Output& out, Output& err) {
    // Standard output is for a program to read, so what is wrong goes to standard error.
    std::optional<CheckedExperience> checked;
    try {
        checked.emplace(check_experience(experience));
    } catch (const std::exception& e) {  // it is not a readable directory, above all
        err.line(e.what());
        return 1;
    }
    if (!checked->runnable) {
        for (const Problem& p : checked->problems) err.line(format_problem(p));
        return 1;
    }
    const Game& game = checked->game;
    ojson described = ojson::object();
    described["experience"] = game.name;
    described["players"] = game.players;
    ojson kinds = ojson::array();
    for (const auto& [name, kind] : game.schema.kinds) kinds.push_back(kind_described(kind));
    described["kinds"] = std::move(kinds);
    out.write(json_line(described));
    return 0;
}

}  // namespace engine::cli
