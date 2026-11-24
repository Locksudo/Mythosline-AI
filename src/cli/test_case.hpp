// Private to the command-line program: a test case (BRIEF-S1-09's format) read from the loader's
// Node tree, the check of one tool result against what a test case expects, and the run of one
// test case. nlohmann/json stays in test_case.cpp.
#pragma once
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cli.hpp"
#include "engine/doc.hpp"
#include "engine/game.hpp"
#include "engine/model.hpp"
#include "engine/problem.hpp"
#include "engine/scripted_backend.hpp"
#include "engine/value.hpp"

namespace engine::cli {

// One [expect] entry: value `value` of entity `entity` must equal `expected` after the last turn.
struct ExpectedValue {
    std::string key;     // as written: "character.marcus.hunger"
    std::string entity;  // "character.marcus"
    std::string value;   // "hunger"
    Value expected;      // converted by the value's declaration
    SourcePos pos;       // the key
};

struct TestTurn {
    std::string player;
    SourcePos pos;                     // the turn's table: where failures of the whole turn are reported
    SourcePos model_pos;               // its `model` key: where too many or too few replies are reported
    std::vector<Response> replies;     // one per element of `model`, in order
    std::vector<const Node*> results;  // the elements of `results`, in the Document's tree
};

struct TestCase {
    std::string start;                  // empty: the game's start scene
    std::optional<std::uint64_t> seed;  // seeded dice, or else the list `dice`
    std::vector<int> dice;
    std::vector<TestTurn> turns;
    std::vector<ExpectedValue> expect;
};

// Reads the test case `doc` of a runnable experience. Appends a problem for everything wrong with
// the file; the test case may be run only if none were appended.
TestCase read_test_case(const Document& doc, const CheckedExperience& checked, std::vector<Problem>& problems);

// Runs a test case that read_test_case found no problem in, with `backend` (empty) as the model.
// Appends its failures; sets `digest` to the final state's digest if every turn ran; raises
// `slowest` to the longest play_turn call. The test case's file is `path`.
void run_test_case(const Game& game, const TestCase& test, const std::string& path, ScriptedBackend& backend,
                   std::vector<Problem>& failures, std::string& digest, std::chrono::steady_clock::duration& slowest);

// Compares the tool result `actual` (JSON text the session wrote; null if the turn had no such
// result) with the expected table `expected`, as a subset. Appends a failure for each difference,
// at the position of the expected key, its message starting with `prefix`.
void check_result(const Node& expected, const std::string* actual, const std::string& prefix,
                  std::vector<Problem>& failures);

}  // namespace engine::cli
