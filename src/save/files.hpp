// Private to engine_save: the file access the save code shares.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <string_view>

#include "engine/save.hpp"

namespace engine::save_detail {

// A failure to read a save that may pass when another program is playing it: a file that is missing
// or cannot be opened, or two snapshots that disagree. load_save begins again when it meets one.
struct MayPass : SaveError {
    explicit MayPass(const std::string& what, bool missing = false)
        : SaveError(what, SaveProblem::Unreadable), missing(missing) {}
    bool missing;  // the file was not there
};

// The path as UTF-8 with '/' separators, for messages.
std::string path_text(const std::filesystem::path& p);

// The C library's text for an errno value.
std::string errno_text(int e);

// std::fopen, with the path passed as UTF-16 on Windows so that any file name opens.
// Returns nullptr with errno set on failure.
std::FILE* open_file(const std::filesystem::path& p, const char* mode);

// open_file(p, "rb"), except that on Windows another program may rename the file while it is open,
// and it opens while another program is renaming it, as on Linux.
std::FILE* open_to_read(const std::filesystem::path& p);

#ifdef _WIN32
// The system's text for a Windows error code (a DWORD), as UTF-8, followed by the code.
std::string windows_error_text(unsigned long code);
#endif

// The whole file. Throws SaveError("<label>: cannot read <path>: <reason>"), Unreadable, which is a
// MayPass when the file cannot be opened.
std::string read_file(const std::filesystem::path& p, const std::string& label);

// Writes `bytes` as the whole of the file `p`, then flushes and closes it. On failure removes
// what was written and throws SaveError("<label>: cannot write <path>: <reason>"), Other.
void write_file(const std::filesystem::path& p, std::string_view bytes, const std::string& label);

struct LineCount {
    std::size_t lines = 0;              // '\n' bytes in the file
    std::uintmax_t complete_bytes = 0;  // bytes up to and including the last '\n'
    std::uintmax_t bytes = 0;           // the file's size
};

// Counts the lines of `p` without holding the file in memory. Throws SaveError as read_file.
LineCount count_lines(const std::filesystem::path& p, const std::string& label);

}  // namespace engine::save_detail
