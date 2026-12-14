// What one run of a script costs now that every run opens a Lua state of its own, sets the sandbox
// up, compiles the script and runs its top level (BRIEF-S5-01, D-028). Loads the solo sample's V5
// check, examples/v5_sample/rules/actions/check.lua (its path comes from CMake as
// SCRIPT_TEST_CHECK_LUA), and runs it 1,000 times with a fixed pool and seed against a store holding
// one character, then prints the mean and the slowest run in microseconds. It passes when the
// slowest run is under 50 ms, the engine's whole budget for one turn (DESIGN.md section 3); the
// figures are printed to be reported, not checked. Test code may read the clock.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "support.hpp"

using namespace script_test;

namespace {

constexpr int kRuns = 1000;
constexpr std::int64_t kBudgetNanoseconds = std::int64_t{50} * 1000 * 1000;  // 50 ms

std::string read_file(const char* path) {
    std::ifstream in(path, std::ios::binary);
    CHECK(in.good());
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

}  // namespace

int main() {
    const std::string source = read_file(SCRIPT_TEST_CHECK_LUA);
    CHECK(!source.empty());
    const std::string path = "rules/actions/check.lua";
    ScriptHost host;
    load_ok(host, path, source);
    CHECK_EQ(host.run_params(path), (std::vector<std::string>{"character", "pool", "difficulty"}));

    // One character, with the traits the pool names and the Hunger the check reads: Strength 3 and
    // Brawl 2 make a pool of five dice, two of them Hunger dice.
    Store store(schema());
    CHECK_EQ(store.insert(character("character.marcus", 3, 2, 2, "Marcus", "character.marcus")), "");
    const std::map<std::string, Value> args{
        {"character", R("character.marcus")},
        {"pool", L({R("attribute.strength"), R("skill.brawl")})},
        {"difficulty", I(3)},
    };
    Dice dice = Dice::seeded(20261214);

    using Clock = std::chrono::steady_clock;
    std::int64_t total_ns = 0;
    std::int64_t slowest_ns = 0;
    int failed = 0;
    for (int i = 0; i < kRuns; ++i) {
        const Clock::time_point start = Clock::now();
        const ActionOutcome out = host.run(path, args, store, dice);
        const Clock::time_point end = Clock::now();
        if (!out.ok || out.rolls.size() != 2) ++failed;
        const std::int64_t ns = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
        total_ns += ns;
        slowest_ns = std::max(slowest_ns, ns);
    }
    CHECK_EQ(failed, 0);

    const double mean_us = static_cast<double>(total_ns) / kRuns / 1000.0;
    const double slowest_us = static_cast<double>(slowest_ns) / 1000.0;
    char line[160];
    std::snprintf(line, sizeof line, "script_run_cost: %d runs of %s: mean %.1f us, slowest %.1f us\n", kRuns,
                  path.c_str(), mean_us, slowest_us);
    std::cout << line;
    CHECK(slowest_ns < kBudgetNanoseconds);
    return test_result();
}
