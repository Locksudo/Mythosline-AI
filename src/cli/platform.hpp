// Private to the command-line program: what differs between Windows and Linux. All of it is in
// stats.cpp, the one file the brief lets include <windows.h>.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace engine::cli::platform {

// The process's peak resident memory so far, in whole megabytes of 2^20 bytes, rounded up:
// PeakWorkingSetSize on Windows, getrusage's ru_maxrss elsewhere. 0 if it cannot be read.
std::uint64_t peak_memory_mb();

// Writes UTF-8 text to standard output (stream 1) or standard error (stream 2). A Windows console
// is written with WriteConsoleW; anything else gets the bytes through the C library.
void write(int stream, std::string_view text);
void flush(int stream);

// Whether standard input (stream 0), output (1) or error (2) is a Windows console. Always false
// elsewhere.
bool is_console(int stream);

// Makes a stream carry its bytes unchanged. On Windows the C library's text mode would turn "\r\n"
// into "\n" and end the input at a Ctrl+Z byte on standard input, and write "\r\n" for each "\n"
// on standard output and error, so a file or pipe would not get the bytes it gets on Linux.
// Nothing to do elsewhere.
void set_binary(int stream);

// Makes a write to a pipe whose reader has gone fail, as it does on Windows, instead of ending the
// process with SIGPIPE, so that serve plays the turns already sent to their end when its front-end
// has gone (BRIEF-S3-05). Nothing to do on Windows, which has no such signal.
void ignore_broken_pipe();

// Reads one line from the Windows console with ReadConsoleW and turns it into UTF-8, without its
// line ending. False at the end of input: a line that starts with Ctrl+Z, or a failed read. Call
// only when is_console(0).
bool read_console_line(std::string& line);

}  // namespace engine::cli::platform
