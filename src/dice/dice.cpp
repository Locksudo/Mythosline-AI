#include "engine/dice.hpp"
#include "engine/hash.hpp"

#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>

namespace engine {

// PCG32 as in the minimal C library from www.pcg-random.org (pcg32_srandom_r, pcg32_random_r,
// pcg32_boundedrand_r). All arithmetic is unsigned and fixed-width, so every platform draws
// the same numbers.

Pcg32::Pcg32(std::uint64_t seed, std::uint64_t sequence) {
    s_.state = 0u;
    s_.inc = (sequence << 1u) | 1u;
    next();
    s_.state += seed;
    next();
}

Pcg32::Pcg32(State s) : s_(s) {}

std::uint32_t Pcg32::next() {
    const std::uint64_t old = s_.state;
    s_.state = old * 6364136223846793005ull + s_.inc;
    const auto xorshifted = static_cast<std::uint32_t>(((old >> 18u) ^ old) >> 27u);
    const auto rot = static_cast<std::uint32_t>(old >> 59u);
    return (xorshifted >> rot) | (xorshifted << ((0u - rot) & 31u));
}

std::uint32_t Pcg32::below(std::uint32_t bound) {
    if (bound == 0u) throw std::invalid_argument("Pcg32::below: the bound must be at least 1");
    // Rejecting outputs below 2^32 mod bound leaves a range whose size is a multiple of bound.
    const auto threshold = static_cast<std::uint32_t>(0u - bound) % bound;
    for (;;) {
        const std::uint32_t r = next();
        if (r >= threshold) return r % bound;
    }
}

Pcg32::State Pcg32::state() const {
    return s_;
}

Dice Dice::seeded(std::uint64_t seed) {
    Dice d;
    d.rng_.emplace(seed, 54u);
    return d;
}

Dice Dice::from_state(Pcg32::State s) {
    // Every stream pcg32_srandom_r makes has an odd inc. With an even one the generator can stick
    // on outputs below() rejects for ever (State{0, 0} gives only 0), so a damaged state from a
    // save is refused here instead of hanging the first roll.
    if ((s.inc & 1u) == 0u) {
        throw DiceError("dice state inc " + to_hex16(s.inc) +
                        " is even; a PCG32 stream's inc is always odd");
    }
    Dice d;
    d.rng_.emplace(s);
    return d;
}

Dice Dice::from_list(std::vector<int> values) {
    Dice d;
    d.list_ = std::move(values);
    return d;
}

std::vector<int> Dice::roll(int count, int sides) {
    if (count < 0 || count > 100) {
        throw DiceError("dice count " + std::to_string(count) + " is outside 0..100");
    }
    if (sides < 2 || sides > 1000) {
        throw DiceError("dice sides " + std::to_string(sides) + " is outside 2..1000");
    }
    const auto n = static_cast<std::size_t>(count);
    std::vector<int> out;
    out.reserve(n);
    if (rng_) {
        for (std::size_t i = 0; i < n; ++i) {
            out.push_back(1 + static_cast<int>(rng_->below(static_cast<std::uint32_t>(sides))));
        }
        return out;
    }
    // A list roll is checked in full before any value is taken, so a refused roll consumes nothing.
    const std::size_t left = list_.size() - next_;
    if (n > left) {
        throw DiceError("the dice list ran out: " + std::to_string(count) + " dice wanted, " +
                        std::to_string(left) + " left");
    }
    for (std::size_t i = 0; i < n; ++i) {
        const int v = list_[next_ + i];
        if (v < 1 || v > sides) {
            throw DiceError("listed die " + std::to_string(v) + " is outside 1.." +
                            std::to_string(sides));
        }
    }
    out.assign(list_.begin() + static_cast<std::ptrdiff_t>(next_),
               list_.begin() + static_cast<std::ptrdiff_t>(next_ + n));
    next_ += n;
    return out;
}

bool Dice::is_list() const {
    return !rng_.has_value();
}

Pcg32::State Dice::rng_state() const {
    return rng_ ? rng_->state() : Pcg32::State{};
}

std::size_t Dice::list_remaining() const {
    return list_.size() - next_;
}

}  // namespace engine
