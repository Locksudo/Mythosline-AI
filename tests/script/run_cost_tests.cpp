// What one run of a script costs now that every run opens a Lua state of its own, sets the sandbox
// up, compiles the script and runs its top level (BRIEF-S5-01, D-028). Loads the solo sample's V5
// check, examples/v5_sample/rules/actions/check.lua (its path comes from CMake as
// SCRIPT_TEST_CHECK_LUA), and runs it 1,000 times with a fixed pool and seed against a store holding
// one character, then prints the mean and the slowest run in microseconds. It passes when at most
// one of the 1,000 runs takes 50 ms or more, 50 ms being the engine's whole budget for one turn
// (DESIGN.md section 3): one run may stall when a shared machine, such as a CI runner, takes the CPU
// away for a moment, as one Windows run did at 68 ms against a mean of 211 us, but scripts that are
// really too slow take the budget again and again. The project's owner allowed the one stall
// (2026-12-15); the budget itself is unchanged. The figures, and how many runs reached the budget,
// are printed to be reported, not checked. Test code may read the clock.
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
constexpr int kStallsAllowed = 1;  // runs that may reach the budget: one stall of a shared machine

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
    int over_budget = 0;
    for (int i = 0; i < kRuns; ++i) {
        const Clock::time_point start = Clock::now();
        const ActionOutcome out = host.run(path, args, store, dice);
        const Clock::time_point end = Clock::now();
        if (!out.ok || out.rolls.size() != 2) ++failed;
        const std::int64_t ns = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
        total_ns += ns;
        slowest_ns = std::max(slowest_ns, ns);
        if (ns >= kBudgetNanoseconds) ++over_budget;
    }
    CHECK_EQ(failed, 0);

    const double mean_us = static_cast<double>(total_ns) / kRuns / 1000.0;
    const double slowest_us = static_cast<double>(slowest_ns) / 1000.0;
    char line[200];
    std::snprintf(line, sizeof line,
                  "script_run_cost: %d runs of %s: mean %.1f us, slowest %.1f us, %d at 50 ms or more\n", kRuns,
                  path.c_str(), mean_us, slowest_us, over_budget);
    std::cout << line;
    CHECK(over_budget <= kStallsAllowed);
    return test_result();
}
