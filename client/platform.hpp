// What differs between the platforms (BRIEF-S3-02): the engine as a child process, and the
// client's own standard streams. platform_posix.cpp and platform_windows.cpp each define all of
// it, and client/CMakeLists.txt compiles exactly one of them into the static library
// client_platform, which mythosline-client and the relay (BRIEF-S5-06) both link. It stays outside
// the engine: it includes no engine header.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace client::platform {

// Called once, before anything is read or written. POSIX: SIGPIPE is ignored, so that a write to
// an engine that has exited fails instead of ending the client. Windows: standard input, output
// and error that are not a console are put in binary mode.
void prepare();

// The next line the player typed, as UTF-8 and without its line end; false at the end of input.
// A Windows console is read with ReadConsoleW, and a line that starts with Ctrl+Z ends the input.
// `echoed_end` is set true when the player ended the line with Enter where the client's output
// shows: standard input and output are both a terminal (POSIX) or both a console (Windows), and
// the line read ended in a line end. The terminal has then echoed it, so the screen's line is
// already ended. That includes a Windows console's Ctrl+Z line, which ends the input but was
// ended with Enter. Ctrl+D at a POSIX terminal echoes no line end, and a line a POSIX terminal
// already held when the prompt was written was typed ahead and echoed before the prompt.
bool read_input_line(std::string& line, bool& echoed_end);

// Writes UTF-8 text to standard output, or standard error, and flushes it. A Windows console is
// written with WriteConsoleW.
void write_output(std::string_view text);
void write_error(std::string_view text);

// Opens `path` for writing, created or emptied, so that the engine does not inherit it. Null if it
// cannot be opened, with the operating system's reason.
std::FILE* open_log(const std::string& path, std::string& reason);

// The engine as a child process: its standard input and output are pipes to the client, its
// standard error is the client's, and it inherits the client's environment unchanged.
class Engine {
public:
    Engine();
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // Runs `program` with `args` after its own name. POSIX: found as execvp finds it. Windows: every
    // '/' in it is turned into '\', and the command line is built by the C runtime's rule. False
    // if it cannot be started, with the operating system's reason.
    //
    // With `own_group`, it starts in a process group of its own (POSIX: posix_spawnattr_setpgroup
    // with 0; Windows: CREATE_NEW_PROCESS_GROUP), so that an interrupt typed at the terminal
    // reaches the program that started it and not the engine, which then finishes its turns once
    // its input is closed (BRIEF-S5-06: the relay). The client passes nothing.
    bool start(const std::string& program, const std::vector<std::string>& args, std::string& reason,
               bool own_group = false);

    // Writes all of `bytes` to its standard input; false if they cannot be written.
    bool write(std::string_view bytes);
    // Reads up to `size` bytes of its standard output; 0 at its end, or if it cannot be read.
    std::size_t read(char* buffer, std::size_t size);
    // Whether its standard output has bytes to read, or has ended, within `milliseconds`; false if
    // it stays silent that long (BRIEF-S6-15). It reads nothing. POSIX: poll; Windows:
    // PeekNamedPipe, looked at again every few milliseconds.
    bool output_waiting(int milliseconds);
    // Closes its standard input.
    void close_input();
    // Closes what is left of both pipes, waits for it to exit and returns its exit code; on POSIX,
    // 128 plus the signal's number if a signal ended it. -1 if it cannot be waited for.
    std::int64_t wait();

private:
    struct Handles;
    std::unique_ptr<Handles> handles_;
};

}  // namespace client::platform
