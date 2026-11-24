// Private to engine_save: the file access the save code shares.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <string_view>

namespace engine::save_detail {

// The path as UTF-8 with '/' separators, for messages.
std::string path_text(const std::filesystem::path& p);

// The C library's text for an errno value.
std::string errno_text(int e);

// std::fopen, with the path passed as UTF-16 on Windows so that any file name opens.
// Returns nullptr with errno set on failure.
std::FILE* open_file(const std::filesystem::path& p, const char* mode);

// The whole file. Throws SaveError("<label>: cannot read <path>: <reason>").
std::string read_file(const std::filesystem::path& p, const std::string& label);

// Writes `bytes` as the whole of the file `p`, then flushes and closes it. On failure removes
// what was written and throws SaveError("<label>: cannot write <path>: <reason>").
void write_file(const std::filesystem::path& p, std::string_view bytes, const std::string& label);

struct LineCount {
    std::size_t lines = 0;              // '\n' bytes in the file
    std::uintmax_t complete_bytes = 0;  // bytes up to and including the last '\n'
    std::uintmax_t bytes = 0;           // the file's size
};

// Counts the lines of `p` without holding the file in memory. Throws SaveError as read_file.
LineCount count_lines(const std::filesystem::path& p, const std::string& label);

}  // namespace engine::save_detail
