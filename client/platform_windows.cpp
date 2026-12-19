// The client's platform code on Windows (platform.hpp): the engine started with CreateProcessA over
// two pipes, and a console read and written in UTF-16.
#include "platform.hpp"

#include <cerrno>
#include <cstring>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <fcntl.h>
#include <io.h>

#include "lines.hpp"

namespace client::platform {

namespace {

// Each pipe's buffer, as a suggestion to the system: Linux's default, rather than Windows' few
// kilobytes, so a large message does not leave the engine waiting on the client.
constexpr DWORD kPipeSize = 65536;

// Reads and writes go in pieces of at most this many bytes, as a DWORD counts them.
constexpr std::size_t kMostAtOnce = 1 << 30;

bool is_console(HANDLE h) {
    DWORD mode = 0;
    return h != nullptr && h != INVALID_HANDLE_VALUE && GetConsoleMode(h, &mode) != 0;
}

// UTF-8 to UTF-16; an ill-formed sequence becomes U+FFFD.
std::wstring widen(std::string_view text) {
    if (text.empty()) return std::wstring();
    const int size = static_cast<int>(text.size());
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), size, nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring wide(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), size, wide.data(), n);
    return wide;
}

// UTF-16 to UTF-8; a lone surrogate becomes U+FFFD, so the result is always valid UTF-8.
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

void write_stream(DWORD which, std::FILE* file, std::string_view text) {
    const HANDLE h = GetStdHandle(which);
    if (is_console(h)) {
        write_console(h, widen(text));
        return;
    }
    std::fwrite(text.data(), 1, text.size(), file);
    std::fflush(file);
}

// One line from the console, with ReadConsoleW, as UTF-8 without its line end. False at the end of
// input: a line that starts with Ctrl+Z, or a failed read. `entered` is true if what was read ends
// in the line end that the player's Enter puts there.
bool read_console_line(HANDLE h, std::string& line, bool& entered) {
    std::wstring text;
    wchar_t buffer[1024];
    entered = false;
    // A line longer than the buffer comes in several reads; it is complete at its '\n'.
    while (text.empty() || text.back() != L'\n') {
        DWORD got = 0;
        if (ReadConsoleW(h, buffer, static_cast<DWORD>(sizeof(buffer) / sizeof(buffer[0])), &got, nullptr) == 0 ||
            got == 0) {
            if (text.empty()) return false;
            break;
        }
        text.append(buffer, got);
    }
    entered = text.back() == L'\n';
    if (text.front() == L'\x1A') return false;
    while (!text.empty() && (text.back() == L'\n' || text.back() == L'\r')) text.pop_back();
    line = narrow(text.data(), text.size());
    return true;
}

// Standard input that is not a console, in binary mode since prepare().
std::size_t read_stdin(char* buffer, std::size_t size) {
    const unsigned n = static_cast<unsigned>(size < kMostAtOnce ? size : kMostAtOnce);
    const int got = _read(_fileno(stdin), buffer, n);
    return got > 0 ? static_cast<std::size_t>(got) : 0;
}

// One argument as the Microsoft C runtime splits a command line back into arguments: as it is if
// it is not empty and holds no space, tab, line feed, vertical tab or double quote; otherwise in
// double quotes, each double quote inside as \", and every run of backslashes just before a double
// quote (inside, or the closing one) doubled.
std::string quoted(const std::string& arg) {
    if (!arg.empty() && arg.find_first_of(" \t\n\v\"") == std::string::npos) return arg;
    std::string out = "\"";
    std::size_t backslashes = 0;
    for (const char c : arg) {
        if (c == '\\') {
            ++backslashes;
            continue;
        }
        if (c == '"') {
            out.append(backslashes * 2 + 1, '\\');
        } else {
            out.append(backslashes, '\\');
        }
        out += c;
        backslashes = 0;
    }
    out.append(backslashes * 2, '\\');
    out += '"';
    return out;
}

// <engine> first, with every '/' turned into '\', then each argument, one space apart.
std::string command_line(const std::string& program, const std::vector<std::string>& args) {
    std::string engine = program;
    for (char& c : engine) {
        if (c == '/') c = '\\';
    }
    std::string line = quoted(engine);
    for (const std::string& a : args) {
        line += ' ';
        line += quoted(a);
    }
    return line;
}

void close_handle(HANDLE& h) {
    if (h != nullptr) {
        CloseHandle(h);
        h = nullptr;
    }
}

}  // namespace

void prepare() {
    // In text mode the C library would write "\r\n" for each "\n", and turn "\r\n" read into "\n"
    // and stop at a Ctrl+Z byte, so a file or a pipe would not get the bytes it gets on Linux.
    if (!is_console(GetStdHandle(STD_INPUT_HANDLE))) _setmode(_fileno(stdin), _O_BINARY);
    if (!is_console(GetStdHandle(STD_OUTPUT_HANDLE))) _setmode(_fileno(stdout), _O_BINARY);
    if (!is_console(GetStdHandle(STD_ERROR_HANDLE))) _setmode(_fileno(stderr), _O_BINARY);
}

bool read_input_line(std::string& line, bool& echoed_end) {
    echoed_end = false;
    const HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    if (is_console(h)) {
        bool entered = false;
        const bool got = read_console_line(h, line, entered);
        echoed_end = entered && is_console(GetStdHandle(STD_OUTPUT_HANDLE));
        return got;
    }
    static LineReader input(read_stdin);
    return input.next(line);
}

void write_output(std::string_view text) {
    write_stream(STD_OUTPUT_HANDLE, stdout, text);
}

void write_error(std::string_view text) {
    write_stream(STD_ERROR_HANDLE, stderr, text);
}

std::FILE* open_log(const std::string& path, std::string& reason) {
    std::FILE* file = std::fopen(path.c_str(), "wbN");  // N: not inherited by the engine
    if (file == nullptr) reason = std::strerror(errno);
    return file;
}

struct Engine::Handles {
    HANDLE input = nullptr;   // the client's end of the engine's standard input
    HANDLE output = nullptr;  // the client's end of the engine's standard output
    HANDLE process = nullptr;
};

Engine::Engine() : handles_(std::make_unique<Handles>()) {}

Engine::~Engine() {
    close_handle(handles_->input);
    close_handle(handles_->output);
    close_handle(handles_->process);
}

bool Engine::start(const std::string& program, const std::vector<std::string>& args, std::string& reason,
                   bool own_group) {
    SECURITY_ATTRIBUTES inheritable{};
    inheritable.nLength = sizeof(inheritable);
    inheritable.bInheritHandle = TRUE;
    HANDLE child_input = nullptr;   // the engine's ends, closed in the client once it has started
    HANDLE child_output = nullptr;
    HANDLE child_error = nullptr;
    HANDLE& input = handles_->input;
    HANDLE& output = handles_->output;
    const auto fail = [&](DWORD code) {
        close_handle(child_input);
        close_handle(child_output);
        close_handle(child_error);
        close_handle(input);
        close_handle(output);
        reason = error_text(code);
        return false;
    };

    // Both pipes inheritable, then the client's own ends not.
    if (!CreatePipe(&child_input, &input, &inheritable, kPipeSize)) return fail(GetLastError());
    if (!CreatePipe(&output, &child_output, &inheritable, kPipeSize)) return fail(GetLastError());
    if (!SetHandleInformation(input, HANDLE_FLAG_INHERIT, 0) || !SetHandleInformation(output, HANDLE_FLAG_INHERIT, 0)) {
        return fail(GetLastError());
    }
    // The client's standard error, as an inheritable handle for the engine's; none if it has none.
    const HANDLE error = GetStdHandle(STD_ERROR_HANDLE);
    if (error != nullptr && error != INVALID_HANDLE_VALUE &&
        !DuplicateHandle(GetCurrentProcess(), error, GetCurrentProcess(), &child_error, 0, TRUE,
                         DUPLICATE_SAME_ACCESS)) {
        return fail(GetLastError());
    }

    STARTUPINFOA startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = child_input;
    startup.hStdOutput = child_output;
    startup.hStdError = child_error;
    PROCESS_INFORMATION process{};
    std::string line = command_line(program, args);
    // With own_group, the root of a process group of its own, in which Ctrl+C is turned off, so an
    // interrupt typed at the console reaches the program that started it and not the engine.
    const DWORD creation = own_group ? CREATE_NEW_PROCESS_GROUP : 0;
    if (!CreateProcessA(nullptr, line.data(), nullptr, nullptr, TRUE, creation, nullptr, nullptr, &startup,
                        &process)) {
        return fail(GetLastError());
    }
    close_handle(child_input);
    close_handle(child_output);
    close_handle(child_error);
    CloseHandle(process.hThread);
    handles_->process = process.hProcess;
    return true;
}

bool Engine::write(std::string_view bytes) {
    while (!bytes.empty()) {
        const DWORD n = static_cast<DWORD>(bytes.size() < kMostAtOnce ? bytes.size() : kMostAtOnce);
        DWORD written = 0;
        // ERROR_BROKEN_PIPE or ERROR_NO_DATA once the engine has gone; any failure ends the writing.
        if (handles_->input == nullptr || !WriteFile(handles_->input, bytes.data(), n, &written, nullptr) ||
            written == 0) {
            return false;
        }
        bytes.remove_prefix(written);
    }
    return true;
}

std::size_t Engine::read(char* buffer, std::size_t size) {
    const DWORD n = static_cast<DWORD>(size < kMostAtOnce ? size : kMostAtOnce);
    for (;;) {
        DWORD got = 0;
        // ERROR_BROKEN_PIPE is the end of its output; any other failure is taken as the end too.
        if (handles_->output == nullptr || !ReadFile(handles_->output, buffer, n, &got, nullptr)) return 0;
        if (got > 0) return got;
        // A write of no bytes at the other end reads as nothing, and is not the end.
    }
}

bool Engine::output_waiting(int milliseconds) {
    // An anonymous pipe cannot be waited on, so it is looked at again after each short sleep, which
    // the system rounds up to its timer's tick (often about 16 ms).
    const ULONGLONG start = GetTickCount64();
    for (;;) {
        DWORD available = 0;
        // ERROR_BROKEN_PIPE once the engine has gone: read then finds the end, as it does any failure.
        if (handles_->output == nullptr || !PeekNamedPipe(handles_->output, nullptr, 0, nullptr, &available, nullptr)) {
            return true;
        }
        if (available > 0) return true;
        if (GetTickCount64() - start >= static_cast<ULONGLONG>(milliseconds < 0 ? 0 : milliseconds)) return false;
        Sleep(1);
    }
}

void Engine::close_input() {
    close_handle(handles_->input);
}

std::int64_t Engine::wait() {
    close_handle(handles_->input);
    close_handle(handles_->output);
    if (handles_->process == nullptr) return -1;
    DWORD code = 0;
    const bool waited = WaitForSingleObject(handles_->process, INFINITE) == WAIT_OBJECT_0 &&
                        GetExitCodeProcess(handles_->process, &code) != 0;
    close_handle(handles_->process);
    return waited ? static_cast<std::int64_t>(code) : -1;
}

}  // namespace client::platform
