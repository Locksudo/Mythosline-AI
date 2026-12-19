// The client's platform code on POSIX systems, Linux above all (platform.hpp): the engine started
// with posix_spawnp over two pipes, and the standard streams read and written as bytes.
#include "platform.hpp"

#include <cerrno>
#include <csignal>
#include <cstring>

#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "lines.hpp"

extern char** environ;

namespace client::platform {

namespace {

std::size_t read_fd(int fd, char* buffer, std::size_t size) {
    for (;;) {
        const ssize_t got = ::read(fd, buffer, size);
        if (got >= 0) return static_cast<std::size_t>(got);
        if (errno != EINTR) return 0;
    }
}

// All of it, through partial writes; false on a failed write (EPIPE once the reader has gone).
bool write_fd(int fd, std::string_view bytes) {
    while (!bytes.empty()) {
        const ssize_t n = ::write(fd, bytes.data(), bytes.size());
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        bytes.remove_prefix(static_cast<std::size_t>(n));
    }
    return true;
}

void close_fd(int& fd) {
    if (fd >= 0) {
        ::close(fd);
        fd = -1;
    }
}

// A pipe whose two ends are close-on-exec and numbered above standard error. Close-on-exec keeps
// the client's ends out of the engine. Above 2, the child's ends are never 0 or 1 already, so the
// dup2 onto 0 and 1 always makes a new descriptor, which is not close-on-exec.
bool make_pipe(int ends[2]) {
    int raw[2];
    if (::pipe(raw) != 0) return false;
    ends[0] = ::fcntl(raw[0], F_DUPFD_CLOEXEC, 3);
    ends[1] = ends[0] < 0 ? -1 : ::fcntl(raw[1], F_DUPFD_CLOEXEC, 3);
    const int error = errno;
    ::close(raw[0]);
    ::close(raw[1]);
    if (ends[1] < 0) {
        close_fd(ends[0]);
        errno = error;
        return false;
    }
    return true;
}

}  // namespace

void prepare() {
    std::signal(SIGPIPE, SIG_IGN);
    // waitpid needs SIGCHLD at its default: a client started with it ignored would have its child
    // reaped for it, and could not read the exit code.
    std::signal(SIGCHLD, SIG_DFL);
}

bool read_input_line(std::string& line, bool& echoed_end) {
    static LineReader input([](char* buffer, std::size_t size) { return read_fd(0, buffer, size); });
    static const bool at_terminal = ::isatty(0) == 1 && ::isatty(1) == 1;
    // The prompt has just been written. A line typed ahead, while narration was still coming, was
    // echoed when it was typed, before the prompt, so it has not ended the prompt's line. A terminal
    // in its usual line mode is ready to read only once a whole line is waiting, so a line already
    // waiting now was typed ahead (Kale, 2026-11-25).
    bool typed_ahead = false;
    if (at_terminal) {
        pollfd waiting{0, POLLIN, 0};
        typed_ahead = input.has_line() || ::poll(&waiting, 1, 0) > 0;
    }
    const bool got = input.next(line);
    echoed_end = got && at_terminal && !typed_ahead && input.last_had_end();
    return got;
}

void write_output(std::string_view text) {
    write_fd(1, text);
}

void write_error(std::string_view text) {
    write_fd(2, text);
}

std::FILE* open_log(const std::string& path, std::string& reason) {
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
    if (fd < 0) {
        reason = std::strerror(errno);
        return nullptr;
    }
    std::FILE* file = ::fdopen(fd, "wb");
    if (file == nullptr) {
        reason = std::strerror(errno);
        ::close(fd);
    }
    return file;
}

struct Engine::Handles {
    int input = -1;   // the client's end of the engine's standard input
    int output = -1;  // the client's end of the engine's standard output
    pid_t pid = -1;
};

Engine::Engine() : handles_(std::make_unique<Handles>()) {}

Engine::~Engine() {
    close_fd(handles_->input);
    close_fd(handles_->output);
}

bool Engine::start(const std::string& program, const std::vector<std::string>& args, std::string& reason,
                   bool own_group) {
    int to_engine[2];    // [0] becomes its standard input; [1] is the client's end
    int from_engine[2];  // [1] becomes its standard output; [0] is the client's end
    if (!make_pipe(to_engine)) {
        reason = std::strerror(errno);
        return false;
    }
    if (!make_pipe(from_engine)) {
        reason = std::strerror(errno);
        close_fd(to_engine[0]);
        close_fd(to_engine[1]);
        return false;
    }

    std::vector<char*> argv;
    argv.push_back(const_cast<char*>(program.c_str()));
    for (const std::string& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);

    // Its standard error is the client's, inherited as it is. SIGPIPE goes back to its default in
    // the engine, as an ignored signal would stay ignored across exec. With own_group, a process
    // group of its own, numbered as the engine's own process.
    sigset_t default_signals;
    sigemptyset(&default_signals);
    sigaddset(&default_signals, SIGPIPE);
    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attributes;
    int error = posix_spawn_file_actions_init(&actions);
    if (error == 0) {
        error = posix_spawnattr_init(&attributes);
        if (error == 0) {
            error = posix_spawn_file_actions_adddup2(&actions, to_engine[0], 0);
            if (error == 0) error = posix_spawn_file_actions_adddup2(&actions, from_engine[1], 1);
            if (error == 0) error = posix_spawnattr_setsigdefault(&attributes, &default_signals);
            short flags = POSIX_SPAWN_SETSIGDEF;
            if (own_group) {
                flags |= POSIX_SPAWN_SETPGROUP;
                if (error == 0) error = posix_spawnattr_setpgroup(&attributes, 0);
            }
            if (error == 0) error = posix_spawnattr_setflags(&attributes, flags);
            pid_t pid = -1;
            if (error == 0) error = posix_spawnp(&pid, program.c_str(), &actions, &attributes, argv.data(), environ);
            if (error == 0) handles_->pid = pid;
            posix_spawnattr_destroy(&attributes);
        }
        posix_spawn_file_actions_destroy(&actions);
    }

    close_fd(to_engine[0]);
    close_fd(from_engine[1]);
    if (error != 0) {
        reason = std::strerror(error);
        close_fd(to_engine[1]);
        close_fd(from_engine[0]);
        return false;
    }
    handles_->input = to_engine[1];
    handles_->output = from_engine[0];
    return true;
}

bool Engine::write(std::string_view bytes) {
    return handles_->input >= 0 && write_fd(handles_->input, bytes);
}

std::size_t Engine::read(char* buffer, std::size_t size) {
    return handles_->output >= 0 ? read_fd(handles_->output, buffer, size) : 0;
}

bool Engine::output_waiting(int milliseconds) {
    if (handles_->output < 0) return true;  // read gives its end at once
    pollfd waiting{handles_->output, POLLIN, 0};
    for (;;) {
        // POLLHUP and POLLERR count too: the read that follows finds the end.
        const int ready = ::poll(&waiting, 1, milliseconds);
        if (ready >= 0) return ready > 0;
        if (errno != EINTR) return true;  // taken as the end, as read takes a failure
        // Interrupted: waited again in full, which at worst waits a little longer.
    }
}

void Engine::close_input() {
    close_fd(handles_->input);
}

std::int64_t Engine::wait() {
    close_fd(handles_->input);
    close_fd(handles_->output);
    if (handles_->pid < 0) return -1;
    int status = 0;
    pid_t done = -1;
    do {
        done = ::waitpid(handles_->pid, &status, 0);
    } while (done < 0 && errno == EINTR);
    handles_->pid = -1;
    if (done < 0) return -1;
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return -1;
}

}  // namespace client::platform
