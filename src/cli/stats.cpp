// What differs between Windows and Linux (platform.hpp): the peak memory that `test --stats`
// prints, on Windows the console, and elsewhere the signal of a broken pipe. This is the one file
// of the program that includes <windows.h> (BRIEF-S1-09), so the console's wide-character reading
// and writing live here too, next to the memory figure, rather than in console.cpp.
#include "platform.hpp"

#include <cstddef>
#include <cstdio>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#include <fcntl.h>
#include <io.h>
#else
#include <csignal>
#include <sys/resource.h>
#endif

namespace engine::cli::platform {

namespace {

constexpr std::uint64_t kBytesPerMb = 1024 * 1024;

std::FILE* stream_file(int stream) {
    return stream == 0 ? stdin : stream == 2 ? stderr : stdout;
}

#ifdef _WIN32

HANDLE stream_handle(int stream) {
    return GetStdHandle(stream == 0 ? STD_INPUT_HANDLE : stream == 2 ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
}

bool handle_is_console(HANDLE h) {
    DWORD mode = 0;
    return h != nullptr && h != INVALID_HANDLE_VALUE && GetConsoleMode(h, &mode) != 0;
}

// UTF-8 to UTF-16; an ill-formed sequence becomes U+FFFD.
std::wstring widen(std::string_view text) {
    if (text.empty()) return std::wstring();
    const int size = static_cast<int>(text.size());
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), size, nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring out(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), size, out.data(), n);
    return out;
}

// UTF-16 to UTF-8; a lone surrogate becomes U+FFFD, so the result is always valid UTF-8.
std::string narrow(const std::wstring& text) {
    if (text.empty()) return std::string();
    const int size = static_cast<int>(text.size());
    const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), size, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string out(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), size, out.data(), n, nullptr, nullptr);
    return out;
}

// In pieces, as older consoles refuse one very large write; a piece never ends between the two
// halves of a surrogate pair.
void write_console(HANDLE h, const std::wstring& text) {
    constexpr std::size_t kPiece = 8192;
    std::size_t at = 0;
    while (at < text.size()) {
        std::size_t n = text.size() - at < kPiece ? text.size() - at : kPiece;
        if (at + n < text.size() && text[at + n - 1] >= 0xD800 && text[at + n - 1] <= 0xDBFF) --n;
        DWORD written = 0;
        if (WriteConsoleW(h, text.data() + at, static_cast<DWORD>(n), &written, nullptr) == 0 || written == 0) return;
        at += written;
    }
}

#endif

}  // namespace

std::uint64_t peak_memory_mb() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS counters{};
    counters.cb = sizeof(counters);
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)) == 0) return 0;
    const std::uint64_t bytes = counters.PeakWorkingSetSize;
    return (bytes + kBytesPerMb - 1) / kBytesPerMb;
#else
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) != 0 || usage.ru_maxrss < 0) return 0;
    const std::uint64_t kilobytes = static_cast<std::uint64_t>(usage.ru_maxrss);  // kilobytes on Linux
    return (kilobytes * 1024 + kBytesPerMb - 1) / kBytesPerMb;
#endif
}

void write(int stream, std::string_view text) {
    std::FILE* file = stream_file(stream);
#ifdef _WIN32
    const HANDLE h = stream_handle(stream);
    if (handle_is_console(h)) {
        std::fflush(file);  // nothing is buffered there in practice; this keeps the order if it were
        write_console(h, widen(text));
        return;
    }
#endif
    std::fwrite(text.data(), 1, text.size(), file);
}

void flush(int stream) {
    std::fflush(stream_file(stream));
}

bool is_console([[maybe_unused]] int stream) {
#ifdef _WIN32
    return handle_is_console(stream_handle(stream));
#else
    return false;
#endif
}

void set_binary([[maybe_unused]] int stream) {
#ifdef _WIN32
    _setmode(_fileno(stream_file(stream)), _O_BINARY);
#endif
}

void ignore_broken_pipe() {
#ifndef _WIN32
    std::signal(SIGPIPE, SIG_IGN);
#endif
}

bool read_console_line([[maybe_unused]] std::string& line) {
#ifdef _WIN32
    const HANDLE h = stream_handle(0);
    std::wstring text;
    wchar_t buffer[1024];
    // A line longer than the buffer comes in several reads; the line is complete at its '\n'.
    while (text.empty() || text.back() != L'\n') {
        DWORD got = 0;
        if (ReadConsoleW(h, buffer, static_cast<DWORD>(sizeof(buffer) / sizeof(buffer[0])), &got, nullptr) == 0 ||
            got == 0) {
            if (text.empty()) return false;
            break;
        }
        text.append(buffer, got);
    }
    // Ctrl+Z, then Enter, is how a Windows console ends its input.
    if (!text.empty() && text.front() == L'\x1A') return false;
    while (!text.empty() && (text.back() == L'\n' || text.back() == L'\r')) text.pop_back();
    line = narrow(text);
    return true;
#else
    return false;
#endif
}

}  // namespace engine::cli::platform
