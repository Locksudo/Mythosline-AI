// Minimal assertions for engine tests. A test's main ends with `return test_result();`.
#pragma once
#include <iostream>
#include <type_traits>
#include <utility>

namespace engine_test {

inline int& failures() {
    static int count = 0;
    return count;
}

template <typename T, typename = void>
struct streamable : std::false_type {};
template <typename T>
struct streamable<T, std::void_t<decltype(std::declval<std::ostream&>() << std::declval<const T&>())>>
    : std::true_type {};

inline void fail(const char* expr, const char* file, int line) {
    std::cerr << file << ':' << line << ": CHECK failed: " << expr << '\n';
    ++failures();
}

template <typename T>
void show(const char* side, const T& v) {
    if constexpr (streamable<T>::value) std::cerr << "    " << side << ": " << v << '\n';
}

template <typename A, typename B>
void check_eq(const A& a, const B& b, const char* expr, const char* file, int line) {
    if (a == b) return;
    fail(expr, file, line);
    show("left ", a);
    show("right", b);
}

}  // namespace engine_test

#define CHECK(expr) \
    ((expr) ? void() : ::engine_test::fail(#expr, __FILE__, __LINE__))
#define CHECK_EQ(a, b) \
    ::engine_test::check_eq((a), (b), #a " == " #b, __FILE__, __LINE__)

inline int test_result() {
    return ::engine_test::failures() == 0 ? 0 : 1;
}
