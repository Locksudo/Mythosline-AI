// Tests for PCG32 and Dice (BRIEF-S1-03). Every expected number here is written in by hand and
// must come out the same on Windows and Linux.
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "check.hpp"
#include "engine/dice.hpp"

using namespace engine;

namespace {

// The message of the DiceError that `d.roll(count, sides)` throws, or "" if it does not throw.
std::string roll_error(Dice& d, int count, int sides) {
    try {
        d.roll(count, sides);
    } catch (const DiceError& e) {
        return e.what();
    }
    return "";
}

void test_pcg32_vector() {
    // The reference demo (pcg32-demo) seeded with (42, 54).
    Pcg32 rng(42u, 54u);
    const std::vector<std::uint32_t> want = {0xa15c02b7u, 0x7b47f409u, 0xba1d3330u,
                                             0x83d2f293u, 0xbfa4784bu, 0xcbed606eu};
    std::vector<std::uint32_t> got;
    for (std::size_t i = 0; i < want.size(); ++i) got.push_back(rng.next());
    CHECK(got == want);
    for (std::size_t i = 0; i < want.size(); ++i) CHECK_EQ(got[i], want[i]);
}

void test_pcg32_seeding() {
    const Pcg32 rng(42u, 54u);
    CHECK_EQ(rng.state().inc, std::uint64_t{109});  // (54 << 1) | 1
    CHECK_EQ(rng.state().state, std::uint64_t{0x185706b82c2e03f8u});
    // The sequence defaults to 54.
    CHECK(Pcg32(42u).state() == rng.state());
    // A different sequence is a different stream from the same seed.
    CHECK(Pcg32(42u, 55u).state() != rng.state());
}

void test_pcg32_state_round_trip() {
    Pcg32 a(2024u, 7u);
    for (int i = 0; i < 5; ++i) a.next();
    Pcg32 b(a.state());
    CHECK(b.state() == a.state());
    for (int i = 0; i < 50; ++i) CHECK_EQ(b.next(), a.next());
    for (int i = 0; i < 50; ++i) CHECK_EQ(b.below(6u), a.below(6u));
    CHECK(b.state() == a.state());
}

void test_below_in_range() {
    Pcg32 rng(1u);
    for (const std::uint32_t bound : {1u, 2u, 10u, 20u, 1000u}) {
        std::vector<int> seen(bound, 0);
        bool in_range = true;
        for (int i = 0; i < 20000; ++i) {
            const std::uint32_t r = rng.below(bound);
            if (r >= bound) {
                in_range = false;
            } else {
                ++seen[r];
            }
        }
        CHECK(in_range);
        // Every value turns up for the small bounds.
        if (bound <= 20u) {
            for (std::uint32_t v = 0; v < bound; ++v) CHECK(seen[v] > 0);
        }
    }
    // A bound just over 2^31 rejects almost half of all outputs.
    const std::uint32_t big = 0x80000001u;
    bool in_range = true;
    for (int i = 0; i < 2000; ++i) {
        if (rng.below(big) >= big) in_range = false;
    }
    CHECK(in_range);
    CHECK_EQ(rng.below(0xffffffffu) < 0xffffffffu, true);

    bool threw = false;
    try {
        rng.below(0u);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);
}

void test_below_rejection() {
    // below() draws again while next() is below (2^32 - bound) % bound. These values follow by
    // hand from the reference vector, whose first outputs are 0xa15c02b7, 0x7b47f409, 0xba1d3330.
    // For bound 0x80000001 the threshold is 0x7fffffff, so the second output is rejected.
    Pcg32 r(42u, 54u);
    CHECK_EQ(r.below(0x80000001u), 0x215c02b6u);  // 0xa15c02b7 - 0x80000001
    CHECK_EQ(r.below(0x80000001u), 0x3a1d332fu);  // 0x7b47f409 rejected, then 0xba1d3330 - 0x80000001
    Pcg32 three(42u, 54u);
    for (int i = 0; i < 3; ++i) three.next();
    CHECK(r.state() == three.state());  // two results took three outputs

    // Bound 2^31 divides 2^32, so the threshold is 0 and nothing is rejected.
    Pcg32 p(42u, 54u);
    CHECK_EQ(p.below(0x80000000u), 0x215c02b7u);
    CHECK_EQ(p.below(0x80000000u), 0x7b47f409u);
    CHECK_EQ(p.below(0x80000000u), 0x3a1d3330u);
}

void test_seeded_dice() {
    Dice d = Dice::seeded(7u);
    CHECK(!d.is_list());
    CHECK_EQ(d.list_remaining(), std::size_t{0});
    CHECK(d.roll(10, 10) == (std::vector<int>{4, 9, 4, 1, 1, 10, 7, 4, 6, 10}));
    CHECK(d.roll(5, 6) == (std::vector<int>{1, 3, 5, 1, 3}));

    // Each die is 1 + below(sides) from Pcg32(seed, 54), drawn in order.
    Pcg32 rng(7u, 54u);
    Dice e = Dice::seeded(7u);
    std::vector<int> want;
    for (int i = 0; i < 30; ++i) want.push_back(1 + static_cast<int>(rng.below(20u)));
    CHECK(e.roll(30, 20) == want);
    CHECK(e.rng_state() == rng.state());

    // Rolling no dice draws nothing.
    const Pcg32::State before = e.rng_state();
    CHECK(e.roll(0, 6).empty());
    CHECK(e.rng_state() == before);

    // The largest roll stays in range.
    bool in_range = true;
    for (const int v : e.roll(100, 1000)) {
        if (v < 1 || v > 1000) in_range = false;
    }
    CHECK(in_range);
    CHECK_EQ(e.roll(100, 2).size(), std::size_t{100});
}

void test_dice_state_round_trip() {
    Dice a = Dice::seeded(99u);
    a.roll(3, 10);
    Dice b = Dice::from_state(a.rng_state());
    CHECK(!b.is_list());
    CHECK(b.rng_state() == a.rng_state());
    CHECK(b.roll(20, 6) == a.roll(20, 6));
    CHECK(b.roll(7, 1000) == a.roll(7, 1000));
    CHECK(b.rng_state() == a.rng_state());
}

void test_dice_from_bad_state() {
    // Every seeded stream has an odd inc. An even one, as a damaged save could hold, is refused
    // rather than rolled: State{0, 0} gives only 0s, which below(6) would reject for ever.
    const auto error = [](Pcg32::State s) -> std::string {
        try {
            Dice::from_state(s);
        } catch (const DiceError& e) {
            return e.what();
        }
        return "";
    };
    const std::string even = " is even; a PCG32 stream's inc is always odd";
    CHECK_EQ(error(Pcg32::State{0u, 0u}), "dice state inc 0000000000000000" + even);
    CHECK_EQ(error(Pcg32::State{0x0123456789abcdefu, 0xfeu}), "dice state inc 00000000000000fe" + even);
    // A zero state word is fine with an odd inc.
    CHECK_EQ(error(Pcg32::State{0u, 1u}), std::string());
    CHECK_EQ(Dice::from_state(Pcg32::State{0u, 1u}).roll(3, 6).size(), std::size_t{3});
}

void test_list_dice() {
    Dice d = Dice::from_list({1, 2, 3, 4, 5, 6});
    CHECK(d.is_list());
    CHECK(d.rng_state() == Pcg32::State{});
    CHECK_EQ(d.list_remaining(), std::size_t{6});
    CHECK(d.roll(2, 6) == (std::vector<int>{1, 2}));
    CHECK(d.roll(0, 6).empty());
    CHECK(d.roll(3, 10) == (std::vector<int>{3, 4, 5}));
    CHECK_EQ(d.list_remaining(), std::size_t{1});

    CHECK_EQ(roll_error(d, 3, 6), std::string("the dice list ran out: 3 dice wanted, 1 left"));
    CHECK_EQ(d.list_remaining(), std::size_t{1});  // a refused roll takes nothing
    CHECK_EQ(roll_error(d, 1, 5), std::string("listed die 6 is outside 1..5"));
    CHECK_EQ(d.list_remaining(), std::size_t{1});
    CHECK(d.roll(1, 6) == (std::vector<int>{6}));
    CHECK_EQ(d.list_remaining(), std::size_t{0});
    CHECK_EQ(roll_error(d, 1, 6), std::string("the dice list ran out: 1 dice wanted, 0 left"));
    CHECK(d.roll(0, 6).empty());

    // A value out of range anywhere in the roll refuses the whole roll.
    Dice bad = Dice::from_list({3, 7, 2});
    CHECK_EQ(roll_error(bad, 3, 6), std::string("listed die 7 is outside 1..6"));
    CHECK_EQ(bad.list_remaining(), std::size_t{3});
    CHECK(bad.roll(3, 10) == (std::vector<int>{3, 7, 2}));

    Dice zero = Dice::from_list({0});
    CHECK_EQ(roll_error(zero, 1, 6), std::string("listed die 0 is outside 1..6"));
    Dice negative = Dice::from_list({-2});
    CHECK_EQ(roll_error(negative, 1, 6), std::string("listed die -2 is outside 1..6"));

    Dice empty = Dice::from_list({});
    CHECK(empty.is_list());
    CHECK(empty.roll(0, 10).empty());
    CHECK_EQ(roll_error(empty, 1, 10), std::string("the dice list ran out: 1 dice wanted, 0 left"));
}

void test_limits() {
    Dice d = Dice::seeded(3u);
    CHECK_EQ(roll_error(d, -1, 6), std::string("dice count -1 is outside 0..100"));
    CHECK_EQ(roll_error(d, 101, 6), std::string("dice count 101 is outside 0..100"));
    CHECK_EQ(roll_error(d, 1, 1), std::string("dice sides 1 is outside 2..1000"));
    CHECK_EQ(roll_error(d, 1, 0), std::string("dice sides 0 is outside 2..1000"));
    CHECK_EQ(roll_error(d, 1, 1001), std::string("dice sides 1001 is outside 2..1000"));
    CHECK_EQ(roll_error(d, 0, 2), std::string());
    CHECK_EQ(roll_error(d, 100, 2), std::string());
    CHECK_EQ(roll_error(d, 100, 1000), std::string());

    // A refused roll draws nothing.
    const Pcg32::State before = d.rng_state();
    CHECK_EQ(roll_error(d, 101, 6), std::string("dice count 101 is outside 0..100"));
    CHECK(d.rng_state() == before);

    // The limits hold for a list too, and are checked before the list.
    Dice list = Dice::from_list({1});
    CHECK_EQ(roll_error(list, 101, 6), std::string("dice count 101 is outside 0..100"));
    CHECK_EQ(roll_error(list, 1, 1), std::string("dice sides 1 is outside 2..1000"));
    CHECK_EQ(roll_error(list, 1, 1001), std::string("dice sides 1001 is outside 2..1000"));
    CHECK_EQ(list.list_remaining(), std::size_t{1});
    CHECK(list.roll(1, 2) == (std::vector<int>{1}));
}

}  // namespace

int main() {
    test_pcg32_vector();
    test_pcg32_seeding();
    test_pcg32_state_round_trip();
    test_below_in_range();
    test_below_rejection();
    test_seeded_dice();
    test_dice_state_round_trip();
    test_dice_from_bad_state();
    test_list_dice();
    test_limits();
    return test_result();
}
