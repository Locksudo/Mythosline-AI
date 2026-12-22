#include "files.hpp"

#include <cerrno>
#include <cstring>
#include <system_error>
#include <vector>

namespace engine::save_detail {

namespace fs = std::filesystem;

namespace {

constexpr std::size_t kChunk = 64 * 1024;

std::string io_text(const std::string& label, const char* verb, const fs::path& p, int e) {
    return label + ": cannot " + verb + " " + path_text(p) + ": " + errno_text(e);
}

[[noreturn]] void fail_open(const std::string& label, const fs::path& p, int e) {
    throw MayPass(io_text(label, "read", p, e), e == ENOENT);
}

[[noreturn]] void fail_read(const std::string& label, const fs::path& p, int e) {
    throw SaveError(io_text(label, "read", p, e), SaveProblem::Unreadable);
}

[[noreturn]] void fail_write(const std::string& label, const fs::path& p, int e) {
    throw SaveError(io_text(label, "write", p, e));
}

}  // namespace

std::string path_text(const fs::path& p) {
    const std::u8string s = p.generic_u8string();
    return std::string(s.begin(), s.end());
}

std::string errno_text(int e) {
    return std::generic_category().message(e);
}

std::FILE* open_file(const fs::path& p, const char* mode) {
#ifdef _WIN32
    const std::wstring wide_mode(mode, mode + std::strlen(mode));
    return _wfopen(p.c_str(), wide_mode.c_str());
#else
    return std::fopen(p.c_str(), mode);
#endif
}

std::string read_file(const fs::path& p, const std::string& label) {
    std::FILE* f = open_to_read(p);
    if (!f) fail_open(label, p, errno);
    std::string out;
    std::vector<char> buf(kChunk);
    for (;;) {
        const std::size_t n = std::fread(buf.data(), 1, buf.size(), f);
        out.append(buf.data(), n);
        if (n < buf.size()) break;
    }
    const bool failed = std::ferror(f) != 0;
    const int e = errno;
    std::fclose(f);
    if (failed) fail_read(label, p, e);
    return out;
}

void write_file(const fs::path& p, std::string_view bytes, const std::string& label) {
    std::FILE* f = open_file(p, "wb");
    if (!f) fail_write(label, p, errno);
    int e = 0;
    if (std::fwrite(bytes.data(), 1, bytes.size(), f) != bytes.size()) e = errno;
    if (std::fflush(f) != 0 && e == 0) e = errno;
    if (std::fclose(f) != 0 && e == 0) e = errno;
    if (e != 0) {
        std::error_code ignored;
        fs::remove(p, ignored);
        fail_write(label, p, e);
    }
}

LineCount count_lines(const fs::path& p, const std::string& label) {
    std::FILE* f = open_to_read(p);
    if (!f) fail_open(label, p, errno);
    LineCount count;
    std::vector<char> buf(kChunk);
    for (;;) {
        const std::size_t n = std::fread(buf.data(), 1, buf.size(), f);
        for (std::size_t i = 0; i < n; ++i) {
            if (buf[i] == '\n') {
                ++count.lines;
                count.complete_bytes = count.bytes + i + 1;
            }
        }
        count.bytes += n;
        if (n < buf.size()) break;
    }
    const bool failed = std::ferror(f) != 0;
    const int e = errno;
    std::fclose(f);
    if (failed) fail_read(label, p, e);
    return count;
}

}  // namespace engine::save_detail
