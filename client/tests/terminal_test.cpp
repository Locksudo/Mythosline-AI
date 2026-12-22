// mythosline-client at a POSIX terminal (test client_terminal, not built on Windows): the client run
// with its standard input or output on a pseudo-terminal, against the stand-in engine playing
// scripts/scene.txt or scripts/type_ahead.txt. It checks the platform half of Kale's call 4 of
// 2026-11-25 on BRIEF-S3-02: after a line read from a terminal, the player's echoed Enter has
// already ended the prompt's line, but only when standard input and output are both that
// terminal; a line ended by Ctrl+D, or Ctrl+D at an empty prompt, echoes no line end; and a line
// typed ahead of its prompt was echoed before it, whether the terminal still holds it or the
// client has already read it. The terminal is as the system makes it (canonical, with echo, Enter
// read as "\n" and every "\n" shown as "\r\n"), except in one case that clears ICANON. A line is
// typed once its prompt has shown and the client waits in read() for it, except the second line of
// the two type-ahead cases, which is typed with the first on purpose. The expected outputs are
// written by hand from the rules.
//
//   client_terminal_test <mythosline-client> <stand-in engine> <scratch file>
//
// Run from client/tests, so that the scripts are under scripts/ and the expected file of a session
// whose standard output is a file is expected/scene.txt. Exits 0 if every case passes.
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

extern char** environ;

namespace {

const char* client_path = nullptr;
const char* fake_path = nullptr;
const char* scratch_path = nullptr;
int failures = 0;

// The turn scripts/scene.txt expects, as the player types it.
const std::string kTyped = "I show Marcus the Prince's seal on my letter and ask him, politely, to let me through.";
const std::string kEnter = "\r";
const std::string kCtrlD = "\x04";

// What the session shows on the terminal, the whole of it, when standard output is the terminal.
const std::string kShown = "Playing V5 Sample: The Elysium Gate (scene.elysium_gate).\r\n> " + kTyped +
                           "\r\n"
                           "[action.check: normal 7 2 9; hunger 6 4]\r\n"
                           "Marcus turns the letter over.\r\n"
                           "\r\n"
                           "> \r\n"
                           "State digest: bcf28254bd24a009\r\n";

std::string shown(const std::string& s) {
    std::string out;
    for (const char c : s) {
        if (c == '\n')
            out += "\\n";
        else if (c == '\r')
            out += "\\r";
        else if (c == '\x04')
            out += "^D";
        else
            out += c;
    }
    return out;
}

void report(const std::string& name, bool passed, const std::string& expected, const std::string& got) {
    if (passed) {
        std::printf("PASS %s\n", name.c_str());
        return;
    }
    ++failures;
    std::fprintf(stderr, "FAIL %s\n  expected: %s\n  got:      %s\n", name.c_str(), shown(expected).c_str(),
                 shown(got).c_str());
}

// A pseudo-terminal: the test reads and types at the master, and the client is given the slave.
struct Terminal {
    int master = -1;
    int slave = -1;

    ~Terminal() {
        if (slave >= 0) ::close(slave);
        if (master >= 0) ::close(master);
    }
    bool make() {
        master = ::posix_openpt(O_RDWR | O_NOCTTY);
        if (master < 0 || ::fcntl(master, F_SETFD, FD_CLOEXEC) != 0 || ::grantpt(master) != 0 ||
            ::unlockpt(master) != 0)
            return false;
        const char* name = ::ptsname(master);
        if (name == nullptr) return false;
        slave = ::open(name, O_RDWR | O_NOCTTY | O_CLOEXEC);
        return slave >= 0;
    }
    void close_slave() {
        ::close(slave);
        slave = -1;
    }
};

// mythosline-client <stand-in> <script>, with `in` as its standard input and `out` as its standard
// output; its standard error is the test's. -1 if it cannot be started.
pid_t start_client(int in, int out, const char* script_path = "scripts/scene.txt") {
    std::string client = client_path;
    std::string fake = fake_path;
    std::string script = script_path;
    char* argv[] = {client.data(), fake.data(), script.data(), nullptr};
    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions) != 0) return -1;
    int error = posix_spawn_file_actions_adddup2(&actions, in, 0);
    if (error == 0) error = posix_spawn_file_actions_adddup2(&actions, out, 1);
    pid_t pid = -1;
    if (error == 0) error = posix_spawn(&pid, client_path, &actions, nullptr, argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    return error == 0 ? pid : -1;
}

enum class Read { more, closed, timed_out };

// What the terminal shows next, added to `screen`. Closed once the client has exited and nothing is
// left to read: EIO on Linux, or 0.
Read read_some(int master, std::string& screen) {
    pollfd p{master, POLLIN, 0};
    const int ready = ::poll(&p, 1, 20000);
    if (ready == 0) return Read::timed_out;
    if (ready < 0) return errno == EINTR ? Read::more : Read::closed;
    char buffer[4096];
    const ssize_t got = ::read(master, buffer, sizeof buffer);
    if (got > 0) {
        screen.append(buffer, static_cast<std::size_t>(got));
        return Read::more;
    }
    return got < 0 && errno == EINTR ? Read::more : Read::closed;
}

bool read_to_end(int master, std::string& screen) {
    for (;;) {
        const Read r = read_some(master, screen);
        if (r == Read::closed) return true;
        if (r == Read::timed_out) return false;
    }
}

// Waits until the client is asleep, which once its prompt has shown means it waits in read() for
// the player's line. It looks for a line typed ahead between writing the prompt and that read, so
// a line typed in between would count as typed ahead. Linux's /proc tells; where there is none, a
// fifth of a second stands in.
void wait_until_reading(pid_t pid) {
    const std::string path = "/proc/" + std::to_string(pid) + "/stat";
    const timespec moment{0, 1000000};
    for (int i = 0; i < 5000; ++i) {
        std::ifstream in(path);
        const std::string stat((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (stat.empty()) break;
        const std::size_t name_end = stat.rfind(')');  // the state follows the name in brackets
        if (name_end != std::string::npos && name_end + 2 < stat.size() && stat[name_end + 2] == 'S') return;
        ::nanosleep(&moment, nullptr);
    }
    const timespec fifth{0, 200000000};
    ::nanosleep(&fifth, nullptr);
}

bool type(int master, const std::string& keys) {
    return ::write(master, keys.data(), keys.size()) == static_cast<ssize_t>(keys.size());
}

// Its exit code, or -1; a client that has not exited is killed first.
int finish(pid_t pid, bool kill_it) {
    if (kill_it) ::kill(pid, SIGKILL);
    int status = 0;
    pid_t done = -1;
    do {
        done = ::waitpid(pid, &status, 0);
    } while (done < 0 && errno == EINTR);
    return done == pid && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}


// One thing the player types: once the screen ends with `after`, or with a new prompt if `after` is
// empty, and the client waits for the player.
struct Step {
    std::string after;
    std::string keys;
};

// Reads until the screen ends with `suffix` and, if `grown` is set, has grown past `before`.
bool wait_for_screen(int master, std::string& screen, std::size_t before, bool grown, const std::string& suffix) {
    for (;;) {
        const bool ends = screen.size() >= suffix.size() &&
                          screen.compare(screen.size() - suffix.size(), suffix.size(), suffix) == 0;
        if (ends && (!grown || screen.size() > before)) return true;
        if (read_some(master, screen) != Read::more) return false;
    }
}

// Standard input and output both on the terminal, in its usual line mode or, with `line_mode`
// false, with ICANON cleared: each step is typed in turn, then the terminal is read until the
// client exits.
void on_terminal(const std::string& name, const std::vector<Step>& steps, const std::string& expected,
                 const char* script = "scripts/scene.txt", bool line_mode = true) {
    Terminal t;
    if (!t.make()) {
        report(name + " (no pseudo-terminal)", false, expected, "");
        return;
    }
    if (!line_mode) {
        termios mode{};
        if (::tcgetattr(t.slave, &mode) != 0) {
            report(name + " (cannot read the terminal's mode)", false, expected, "");
            return;
        }
        mode.c_lflag &= ~static_cast<tcflag_t>(ICANON);
        if (::tcsetattr(t.slave, TCSANOW, &mode) != 0) {
            report(name + " (cannot set the terminal's mode)", false, expected, "");
            return;
        }
    }
    const pid_t pid = start_client(t.slave, t.slave, script);
    t.close_slave();
    if (pid < 0) {
        report(name + " (the client did not start)", false, expected, "");
        return;
    }
    std::string screen;
    bool ok = true;
    for (const Step& step : steps) {
        ok = step.after.empty() ? wait_for_screen(t.master, screen, screen.size(), true, "> ")
                                : wait_for_screen(t.master, screen, 0, false, step.after);
        if (ok) wait_until_reading(pid);
        ok = ok && type(t.master, step.keys);
        if (!ok) break;
    }
    ok = ok && read_to_end(t.master, screen);
    const int code = finish(pid, !ok);
    report(name, ok && code == 0 && screen == expected, expected, screen + " (exit " + std::to_string(code) + ")");
}

std::string file_text(const char* path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// Waits until the file at `path` has grown past `before` and ends with a prompt, and gives its
// size; false after 20 s.
bool wait_for_file_prompt(const char* path, std::size_t before, std::size_t& size) {
    const timespec moment{0, 1000000};
    for (int i = 0; i < 20000; ++i) {
        const std::string text = file_text(path);
        if (text.size() > before && text.size() >= 2 && text.compare(text.size() - 2, 2, "> ") == 0) {
            size = text.size();
            return true;
        }
        ::nanosleep(&moment, nullptr);
    }
    return false;
}

std::string with_crlf(const std::string& text) {
    std::string out;
    for (const char c : text) {
        if (c == '\n') out += '\r';
        out += c;
    }
    return out;
}

// Standard input on the terminal and standard output to a file: the echo is on the terminal, not
// in the file, so the client ends the prompt's line itself and the file is the one a session from
// a file prints. The line, then Ctrl+D, are typed only once the file shows their prompt and the
// client waits, so neither is typed ahead and only the check of standard output keeps the line
// from counting as echoed. The terminal shows the typed line's echo alone.
void output_to_file(const std::string& name) {
    Terminal t;
    if (!t.make()) {
        report(name + " (no pseudo-terminal)", false, "", "");
        return;
    }
    const int out = ::open(scratch_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
    if (out < 0) {
        report(name + " (cannot write the scratch file)", false, "", scratch_path);
        return;
    }
    const pid_t pid = start_client(t.slave, out);
    t.close_slave();
    ::close(out);
    if (pid < 0) {
        report(name + " (the client did not start)", false, "", "");
        return;
    }
    std::size_t size = 0;
    bool ok = wait_for_file_prompt(scratch_path, 0, size);
    if (ok) wait_until_reading(pid);
    ok = ok && type(t.master, kTyped + kEnter) && wait_for_file_prompt(scratch_path, size, size);
    if (ok) wait_until_reading(pid);
    std::string screen;
    ok = ok && type(t.master, kCtrlD) && read_to_end(t.master, screen);
    const int code = finish(pid, !ok);
    const std::string expected_file = file_text("expected/scene.txt");
    const std::string printed = file_text(scratch_path);
    report(name + ": the file", ok && code == 0 && !expected_file.empty() && printed == expected_file, expected_file,
           printed + " (exit " + std::to_string(code) + ")");
    report(name + ": the terminal", ok && screen == kTyped + "\r\n", kTyped + "\r\n", screen);
}

// Standard input on a pipe and standard output on the terminal: nothing is echoed, so the client
// ends the prompt's line itself, and the screen is expected/scene.txt with each "\n" shown as
// "\r\n". The line goes into the pipe only once its prompt shows and the client waits, so it is
// not typed ahead and only the check of standard input keeps it from counting as echoed.
void input_from_pipe(const std::string& name) {
    const std::string expected = with_crlf(file_text("expected/scene.txt"));
    Terminal t;
    int ends[2] = {-1, -1};
    if (!t.make() || ::pipe(ends) != 0 || ::fcntl(ends[0], F_SETFD, FD_CLOEXEC) != 0 ||
        ::fcntl(ends[1], F_SETFD, FD_CLOEXEC) != 0) {
        report(name + " (no pseudo-terminal or pipe)", false, expected, "");
        if (ends[0] >= 0) ::close(ends[0]);
        if (ends[1] >= 0) ::close(ends[1]);
        return;
    }
    const pid_t pid = start_client(ends[0], t.slave);
    ::close(ends[0]);
    t.close_slave();
    if (pid < 0) {
        ::close(ends[1]);
        report(name + " (the client did not start)", false, expected, "");
        return;
    }
    std::string screen;
    const std::string line = kTyped + "\n";
    bool ok = wait_for_screen(t.master, screen, 0, false, "> ");
    if (ok) wait_until_reading(pid);
    ok = ok && ::write(ends[1], line.data(), line.size()) == static_cast<ssize_t>(line.size()) &&
         wait_for_screen(t.master, screen, screen.size(), true, "> ");
    if (ok) wait_until_reading(pid);
    ::close(ends[1]);  // the end of input
    ok = ok && read_to_end(t.master, screen);
    const int code = finish(pid, !ok);
    report(name, ok && code == 0 && !expected.empty() && screen == expected, expected,
           screen + " (exit " + std::to_string(code) + ")");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: client_terminal_test <mythosline-client> <stand-in engine> <scratch file>\n");
        return 2;
    }
    client_path = argv[1];
    fake_path = argv[2];
    scratch_path = argv[3];
    ::unsetenv("ANTHROPIC_API_KEY");
    std::signal(SIGPIPE, SIG_IGN);  // a write into the pipe of a client that has gone fails instead

    // The echoed Enter ended the prompt's line; Ctrl+D at the empty prompt echoed nothing, so the
    // client ends that line.
    on_terminal("terminal: a line typed and Enter, then Ctrl+D at the empty prompt",
                {{"", kTyped + kEnter}, {"", kCtrlD}}, kShown);
    // A line ended by Ctrl+D echoes no line end, so the client ends the prompt's line: the screen is
    // the same as above.
    on_terminal("terminal: a line ended by Ctrl+D, then Ctrl+D", {{"", kTyped + kCtrlD + kCtrlD}}, kShown);
    output_to_file("terminal input, output to a file");
    input_from_pipe("input from a pipe, output to the terminal");

    // Two lines typed at once at the first prompt: the terminal echoes both there. The first ended
    // the prompt's line; the second was waiting when its prompt was written, so the client ends that
    // prompt's line itself, and the action line does not follow "> " on it.
    const std::string type_ahead_shown = "Playing Client Test (scene.start).\r\n"
                                         "> I look.\r\nI wait.\r\n"
                                         "[action.check: normal 7]\r\n"
                                         "Seen.\r\n"
                                         "\r\n"
                                         "> \r\n"
                                         "[action.check: normal 2]\r\n"
                                         "Waited.\r\n"
                                         "\r\n"
                                         "> ";
    on_terminal("terminal: a line typed ahead of its prompt", {{"", "I look.\rI wait.\r"}, {"", kCtrlD}},
                type_ahead_shown + "\r\nState digest: 0000000000000003\r\n", "scripts/type_ahead.txt");
    // The same out of line mode: the first read can take both lines, and then at the second prompt
    // the terminal has nothing left to read and only the line the client already holds shows it was
    // typed ahead. Ctrl+D ends nothing out of line mode, so /quit, typed at the third prompt and
    // echoed with its Enter, ends the session.
    on_terminal("terminal out of line mode: a line typed ahead, already read",
                {{"", "I look.\rI wait.\r"}, {"Waited.\r\n\r\n> ", "/quit\r"}},
                type_ahead_shown + "/quit\r\nState digest: 0000000000000003\r\n", "scripts/type_ahead.txt", false);

    if (failures != 0) std::fprintf(stderr, "%d case(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
