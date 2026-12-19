// A stand-in engine for the client's tests (BRIEF-S3-02). The client starts it as
// `<fake> serve <script>`, the script's path in place of the experience, and it plays the engine's
// part from the script, line by line, so the client is tested with no engine. It includes no
// engine header either.
//
//   < <text>         writes <text> and "\n" to standard output, and flushes
//   <crlf <text>     writes <text> and "\r\n", and flushes
//   > <text>         reads one line from standard input, a '\r' before its '\n' dropped, and
//                    checks it is exactly <text>
//   eof              checks that standard input has ended
//   close            closes its standard input, so that what the client writes to it then fails;
//                    no '>' or eof line may follow
//   arg <n> <text>   checks that its argument number <n> (0 is the program, 1 is serve) is exactly
//                    <text>
//   exit <n>         exits with code <n> at once
//   sleep <n>        waits <n> milliseconds before the next line (BRIEF-S6-15: a line that comes
//                    later than the client waits for it before a prompt)
//   an empty line, or one starting '#': nothing
//
// At the end of the script it exits with 0. When a check fails, it writes
// "fake_engine: line <k>: expected ..., got ..." to standard error and exits with 3, so the test
// fails on the client's passed-through standard error and exit code. On POSIX it ignores SIGPIPE,
// so a line it writes after the client has stopped reading is lost and does not end it.
#include <cstdio>
#include <cstdlib>
#include <string>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <ctime>
#endif

namespace {

// One line, without its '\n' and a '\r' before it; false at the end with nothing read.
bool read_line(std::FILE* file, std::string& line) {
    line.clear();
    int c = EOF;
    bool any = false;
    while ((c = std::getc(file)) != EOF) {
        any = true;
        if (c == '\n') break;
        line += static_cast<char>(c);
    }
    if (c == '\n' && !line.empty() && line.back() == '\r') line.pop_back();
    return any;
}

[[noreturn]] void stop(const std::string& message) {
    std::fflush(stdout);
    std::fputs(("fake_engine: " + message + "\n").c_str(), stderr);
    std::exit(3);
}

[[noreturn]] void fail(int k, const std::string& expected, const std::string& got) {
    stop("line " + std::to_string(k) + ": expected " + expected + ", got " + got);
}

std::string quoted(const std::string& text) {
    return "'" + text + "'";
}

bool starts_with(const std::string& text, const char* prefix) {
    return text.rfind(prefix, 0) == 0;
}

// Digits only, at most four of them.
bool read_number(const std::string& text, int& n) {
    if (text.empty() || text.size() > 4) return false;
    n = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') return false;
        n = n * 10 + (c - '0');
    }
    return true;
}

void sleep_for(int milliseconds) {
#ifdef _WIN32
    Sleep(static_cast<DWORD>(milliseconds));
#else
    timespec left{milliseconds / 1000, static_cast<long>(milliseconds % 1000) * 1000000L};
    while (nanosleep(&left, &left) != 0 && errno == EINTR) {
    }
#endif
}

void write(const std::string& text, const char* end) {
    std::fwrite(text.data(), 1, text.size(), stdout);
    std::fputs(end, stdout);
    std::fflush(stdout);
}

}  // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stderr), _O_BINARY);
#else
    std::signal(SIGPIPE, SIG_IGN);
#endif
    if (argc < 2 || std::string(argv[1]) != "serve") {
        stop("expected 'serve' as argument 1, got " + (argc < 2 ? std::string("none") : quoted(argv[1])));
    }
    if (argc < 3) stop("expected a script as argument 2, got none");
    std::FILE* script = std::fopen(argv[2], "rb");
    if (script == nullptr) stop("cannot read the script " + quoted(argv[2]));

    std::string line;
    bool input_closed = false;  // by a close line
    for (int k = 1; read_line(script, line); ++k) {
        if (line.empty() || line[0] == '#') continue;
        if (starts_with(line, "< ")) {
            write(line.substr(2), "\n");
        } else if (starts_with(line, "<crlf ")) {
            write(line.substr(6), "\r\n");
        } else if (starts_with(line, "> ")) {
            const std::string expected = line.substr(2);
            if (input_closed) fail(k, quoted(expected), "standard input closed");
            std::string got;
            if (!read_line(stdin, got)) fail(k, quoted(expected), "the end of input");
            if (got != expected) fail(k, quoted(expected), quoted(got));
        } else if (line == "eof") {
            if (input_closed) fail(k, "the end of input", "standard input closed");
            std::string got;
            if (read_line(stdin, got)) fail(k, "the end of input", quoted(got));
        } else if (line == "close") {
            if (!input_closed) std::fclose(stdin);
            input_closed = true;
        } else if (starts_with(line, "arg ")) {
            const std::size_t space = line.find(' ', 4);
            int n = 0;
            if (space == std::string::npos || !read_number(line.substr(4, space - 4), n)) {
                fail(k, "a script line", quoted(line));
            }
            const std::string expected = line.substr(space + 1);
            if (n >= argc) fail(k, quoted(expected), "no argument " + std::to_string(n));
            if (expected != argv[n]) fail(k, quoted(expected), quoted(argv[n]));
        } else if (starts_with(line, "sleep ")) {
            int n = 0;
            if (!read_number(line.substr(6), n)) fail(k, "a script line", quoted(line));
            sleep_for(n);
        } else if (starts_with(line, "exit ")) {
            int n = 0;
            if (!read_number(line.substr(5), n)) fail(k, "a script line", quoted(line));
            std::fflush(stdout);
            std::exit(n);
        } else {
            fail(k, "a script line", quoted(line));
        }
    }
    std::fclose(script);
    return 0;
}
