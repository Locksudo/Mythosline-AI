// The relay's platform code on Windows (system.hpp).
#include "system.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <utility>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <windows.h>
#include <bcrypt.h>
#include <psapi.h>

namespace relay::system {

namespace {

constexpr std::uint64_t kBytesPerMb = 1024 * 1024;

std::function<void()>* interrupt_callback = nullptr;

// UTF-16 to UTF-8; a lone surrogate becomes U+FFFD.
std::string narrow(const wchar_t* text, std::size_t length) {
    if (length == 0) return std::string();
    const int size = static_cast<int>(length);
    const int n = WideCharToMultiByte(CP_UTF8, 0, text, size, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string utf8(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, size, utf8.data(), n, nullptr, nullptr);
    return utf8;
}

// The system's text for an error code, as UTF-8, without the line end FormatMessage puts after it.
std::string error_text(DWORD code) {
    wchar_t buffer[512];
    const DWORD n = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0,
                                   buffer, static_cast<DWORD>(sizeof(buffer) / sizeof(buffer[0])), nullptr);
    std::string text = narrow(buffer, n);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) text.pop_back();
    return text.empty() ? "error " + std::to_string(code) : text;
}

bool read_open_file(std::FILE* file, std::string& bytes, std::string& reason) {
    bytes.clear();
    char buffer[16384];
    std::size_t n = 0;
    while ((n = std::fread(buffer, 1, sizeof buffer, file)) > 0) bytes.append(buffer, n);
    const bool failed = std::ferror(file) != 0;
    const int error = errno;
    std::fclose(file);
    if (failed) {
        reason = std::strerror(error);
        return false;
    }
    return true;
}

// Reads the whole of the file at a path in UTF-16.
bool read_wide(const std::wstring& path, std::string& bytes, std::string& reason) {
    std::FILE* file = _wfopen(path.c_str(), L"rb");
    if (file == nullptr) {
        reason = std::strerror(errno);
        return false;
    }
    return read_open_file(file, bytes, reason);
}

// The directory a full path is in, without the separator after it.
std::wstring parent(const std::wstring& path) {
    const std::size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash);
}

BOOL WINAPI on_console_event(DWORD event) {
    switch (event) {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
        (*interrupt_callback)();
        return TRUE;
    case CTRL_CLOSE_EVENT:
    case CTRL_LOGOFF_EVENT:
    case CTRL_SHUTDOWN_EVENT:
        // Windows ends the program once this returns, or a few seconds after the event at the
        // latest, so wait here while the relay closes the engine's input and finishes; it exits
        // the program itself when it has.
        (*interrupt_callback)();
        Sleep(10000);
        return TRUE;
    default:
        return FALSE;
    }
}

}  // namespace

bool random_bytes(unsigned char* bytes, std::size_t size, std::string& reason) {
    const NTSTATUS status = BCryptGenRandom(nullptr, bytes, static_cast<ULONG>(size), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if (status < 0) {
        reason = "BCryptGenRandom failed with status " + std::to_string(static_cast<unsigned long>(status));
        return false;
    }
    return true;
}

bool read_file(const std::string& path, std::string& bytes, std::string& reason) {
    std::FILE* file = std::fopen(path.c_str(), "rb");
    if (file == nullptr) {
        reason = std::strerror(errno);
        return false;
    }
    return read_open_file(file, bytes, reason);
}

bool read_own_page(std::string& bytes, std::string& reason) {
    // The program's own path in UTF-16, so that a directory named outside the code page is read too.
    std::wstring program(32768, L'\0');
    const DWORD n = GetModuleFileNameW(nullptr, program.data(), static_cast<DWORD>(program.size()));
    if (n == 0 || n >= program.size()) {
        reason = "the relay program's own directory cannot be found";
        return false;
    }
    program.resize(n);
    const std::wstring directory = parent(program);
    const std::wstring beside = directory + L"\\page.html";
    const std::wstring installed = parent(directory) + L"\\share\\mythosline\\page.html";
    std::string beside_reason;
    if (read_wide(beside, bytes, beside_reason) || read_wide(installed, bytes, reason)) return true;
    reason = "neither '" + narrow(beside.data(), beside.size()) + "' (" + beside_reason + ") nor '" +
             narrow(installed.data(), installed.size()) + "' (" + reason + ")";
    return false;
}

void watch_interrupts(std::function<void()> on_interrupt) {
    // Kept for as long as the program runs: the handler may be called until it exits.
    interrupt_callback = new std::function<void()>(std::move(on_interrupt));
    SetConsoleCtrlHandler(on_console_event, TRUE);
}

std::uint64_t peak_memory_mb() {
    // K32GetProcessMemoryInfo is kernel32's own, so no psapi library is linked.
    PROCESS_MEMORY_COUNTERS counters{};
    counters.cb = sizeof(counters);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)) == 0) return 0;
    const std::uint64_t bytes = counters.PeakWorkingSetSize;
    return (bytes + kBytesPerMb - 1) / kBytesPerMb;
}

void listening_socket_options(std::uintptr_t socket) {
    // Without it, Windows lets a second program bind the same address with SO_REUSEADDR, which
    // cpp-httplib sets by default, and take the relay's connections.
    const BOOL one = TRUE;
    setsockopt(static_cast<SOCKET>(socket), SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&one),
               sizeof one);
}

void clear_socket_error() {
    WSASetLastError(0);
}

std::string socket_error() {
    const int code = WSAGetLastError();
    return code == 0 ? std::string() : error_text(static_cast<DWORD>(code));
}

}  // namespace relay::system
