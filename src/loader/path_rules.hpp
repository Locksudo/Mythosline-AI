// Private to the loader: the naming rule shared by .toml and .lua paths.
#pragma once
#include <optional>
#include <string>
#include <string_view>

namespace engine::loader_detail {

// [a-z][a-z0-9_]*
bool is_valid_name(std::string_view name);

// "names must use lower-case letters, digits and underscores, starting with a letter: '<name>'"
std::string bad_name_message(std::string_view name);

// True if any directory in `relative_path` (not the file name) is named "tests".
bool is_under_tests(std::string_view relative_path);

// The first name in `relative_path` ('/' separators) that breaks the naming rule, checking every
// directory and then the file name with `extension` removed. nullopt if every name is good; the
// bad name itself may be empty ("scenes//x.toml").
std::optional<std::string> first_bad_name(std::string_view relative_path, std::string_view extension);

}  // namespace engine::loader_detail
