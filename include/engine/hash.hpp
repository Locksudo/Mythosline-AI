// include/engine/hash.hpp
#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace engine {

// 64-bit FNV-1a. Pass the previous result as `h` to hash several pieces in sequence.
std::uint64_t fnv1a64(std::string_view bytes, std::uint64_t h = 0xcbf29ce484222325ull);

// 16 lower-case hexadecimal digits.
std::string to_hex16(std::uint64_t);

}  // namespace engine
