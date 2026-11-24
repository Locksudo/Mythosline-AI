// include/engine/dice.hpp
#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

namespace engine {

// PCG32 (pcg32_random_r from the PCG reference C implementation, www.pcg-random.org).
class Pcg32 {
public:
    struct State {
        std::uint64_t state = 0;
        std::uint64_t inc = 0;
        friend bool operator==(const State&, const State&) = default;
    };
    Pcg32(std::uint64_t seed, std::uint64_t sequence = 54);  // as pcg32_srandom_r(seed, sequence)
    explicit Pcg32(State s);
    std::uint32_t next();                      // pcg32_random_r
    std::uint32_t below(std::uint32_t bound);  // pcg32_boundedrand_r: uniform in [0, bound), bound >= 1
    State state() const;
private:
    State s_;
};

struct DiceError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// The only source of dice in the engine: either seeded, or an explicit list used in order.
class Dice {
public:
    static Dice seeded(std::uint64_t seed);
    static Dice from_state(Pcg32::State s);
    static Dice from_list(std::vector<int> values);

    // Rolls `count` dice of `sides` sides, in order. Seeded: each die is 1 + below(sides).
    // List: takes the next `count` values. Throws DiceError if count is outside 0..100, sides is
    // outside 2..1000, the list runs out, or a listed value is outside 1..sides.
    std::vector<int> roll(int count, int sides);

    bool is_list() const;
    Pcg32::State rng_state() const;    // seeded only; a default State for a list
    std::size_t list_remaining() const;

private:
    std::optional<Pcg32> rng_;
    std::vector<int> list_;
    std::size_t next_ = 0;
};

}  // namespace engine
