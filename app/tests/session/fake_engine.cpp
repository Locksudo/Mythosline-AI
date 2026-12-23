// app_fake_engine: a stand-in for `mythosline serve`, for the app's tests. It plays the engine's
// part from a script, so that a test decides every line the app is sent. It uses neither Qt nor
// anything of the engine's.
//
// The app starts it as `<this program> serve <script> ...`: the script's path is given where the
// experience's would be. The script is read whole before its first line is played, so that a test
// may write another in its place for the next run. Its lines are played in order, each one of these:
//
//   < <text>          writes <text> and a line feed to standard output
//   <+ <text>         the same, but keeps it back until the next `<` or `<-`, and writes both at
//                     once: several lines in one piece
//   <- <text>         writes <text> with no line feed: the first piece of a line
//   > <text>          reads one line from standard input, and checks that it is exactly <text>
//   end               checks that standard input has ended
//   ! <text>          writes <text> and a line feed to standard error
//   arg <n> <text>    checks that its argument number <n> is exactly <text>; `serve` is number 1
//   args <n>          checks that it was given <n> arguments
//   env <name> <text> checks that the variable <name> of its environment is exactly <text>
//   sleep <n>         waits for <n> milliseconds
//   close             closes its standard output
//   wait              waits for ever, for a test that stops it. (For ten minutes, in truth, so that
//                     none is left behind by a test that was itself stopped)
//   exit <n>          exits with the code <n> at once
//
// An empty line does nothing, nor does one that starts with `#`. At the end of the script it exits
// with 0. When a check fails, it writes "fake_engine: line <k>: expected ..., got ..." to standard
// error and exits with 3, so that the test finds both in how the run ended.
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <ctime>
#endif

namespace {

// One line, without its line feed; false at the end with nothing read.
bool read_line(std::FILE* file, std::string& line) {
    line.clear();
    int c = EOF;
    while ((c = std::getc(file)) != EOF && c != '\n') line += static_cast<char>(c);
    return c == '\n' || !line.empty();
}

[[noreturn]] void stop(const std::string& message) {
    std::fputs(("fake_engine: " + message + "\n").c_str(), stderr);
    std::exit(3);
}

std::string quoted(const std::string& text) {
    return "'" + text + "'";
}

// What a line of the script says after `word` and a space; false if it is not that kind of line.
bool after(const std::string& line, const std::string& word, std::string& rest) {
    if (line.compare(0, word.size() + 1, word + " ") != 0) return false;
    rest = line.substr(word.size() + 1);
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

void write(const std::string& text) {
    std::fwrite(text.data(), 1, text.size(), stdout);
    std::fflush(stdout);
}

// Plays the script `lines`, given the program's own arguments.
class Player {
public:
    Player(std::vector<std::string> lines, std::vector<std::string> arguments)
        : lines_(std::move(lines)), arguments_(std::move(arguments)) {}

    void play() {
        for (const std::string& line : lines_) {
            ++number_;
            if (!line.empty() && line[0] != '#') play(line);
        }
    }

private:
    void play(const std::string& line) {
        std::string rest;
        if (after(line, "<", rest)) {
            write(std::exchange(held_, "") + rest + "\n");
        } else if (after(line, "<+", rest)) {
            held_ += rest + "\n";
        } else if (after(line, "<-", rest)) {
            write(std::exchange(held_, "") + rest);
        } else if (after(line, ">", rest)) {
            std::string got;
            if (!read_line(stdin, got)) fail(quoted(rest), "the end of input");
            if (got != rest) fail(quoted(rest), quoted(got));
        } else if (line == "end") {
            std::string got;
            if (read_line(stdin, got)) fail("the end of input", quoted(got));
        } else if (after(line, "!", rest)) {
            std::fputs((rest + "\n").c_str(), stderr);
        } else if (after(line, "arg", rest)) {
            const std::size_t space = rest.find(' ');
            const auto n = static_cast<std::size_t>(number(rest.substr(0, space)));
            const std::string expected = space == std::string::npos ? "" : rest.substr(space + 1);
            if (n >= arguments_.size()) fail(quoted(expected), "no argument " + rest);
            if (arguments_[n] != expected) fail(quoted(expected), quoted(arguments_[n]));
        } else if (after(line, "args", rest)) {
            const std::string got = std::to_string(arguments_.size() - 1);
            if (got != rest) fail(rest + " arguments", got);
        } else if (after(line, "env", rest)) {
            const std::size_t space = rest.find(' ');
            const std::string expected = space == std::string::npos ? "" : rest.substr(space + 1);
            const char* const value = std::getenv(rest.substr(0, space).c_str());
            // Another value is not repeated here: it may be a person's own key.
            if (value == nullptr) fail(quoted(expected), "no such variable");
            if (value != expected) fail(quoted(expected), "another value");
        } else if (after(line, "sleep", rest)) {
            sleep_for(number(rest));
        } else if (line == "close") {
            std::fclose(stdout);
        } else if (line == "wait") {
            for (int second = 0; second < 600; ++second) sleep_for(1000);
            fail("to be stopped", "ten minutes of waiting");
        } else if (after(line, "exit", rest)) {
            std::exit(number(rest));
        } else {
            fail("a line of a script", quoted(line));
        }
    }

    // Digits only, at most five of them.
    int number(const std::string& text) const {
        if (text.empty() || text.size() > 5
            || text.find_first_not_of("0123456789") != std::string::npos) {
            fail("a number", quoted(text));
        }
        return std::stoi(text);
    }

    [[noreturn]] void fail(const std::string& expected, const std::string& got) const {
        stop("line " + std::to_string(number_) + ": expected " + expected + ", got " + got);
    }

    std::vector<std::string> lines_;
    std::vector<std::string> arguments_;
    std::string held_;
    int number_ = 0;
};

}  // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stderr), _O_BINARY);
#else
    std::signal(SIGPIPE, SIG_IGN);  // the app may go away first
#endif
    const std::vector<std::string> arguments(argv, argv + argc);
    if (argc < 3 || arguments[1] != "serve") stop("expected the arguments serve and a script");
    std::FILE* const file = std::fopen(argv[2], "rb");
    if (file == nullptr) stop("cannot read the script " + quoted(arguments[2]));
    std::vector<std::string> lines;
    for (std::string line; read_line(file, line);) lines.push_back(line);
    std::fclose(file);
    Player(lines, arguments).play();
    return 0;
}
