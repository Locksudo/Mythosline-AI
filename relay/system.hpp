// What differs between the platforms for the relay (BRIEF-S5-06): its keys' random source, its
// own directory, interrupts, its peak memory and its listening socket. system_posix.cpp and
// system_windows.cpp each define all of it, and relay/CMakeLists.txt compiles exactly one of them.
// Starting the engine is not here: the relay does it through client_platform, as the client does.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace relay::system {

// Fills `size` bytes from the operating system's secure source of random numbers: getrandom on
// Linux, BCryptGenRandom with the system's preferred generator on Windows. False if it fails, with
// the operating system's reason.
bool random_bytes(unsigned char* bytes, std::size_t size, std::string& reason);

// Reads the whole of a file named as on the command line, as the C library opens it. False if it
// cannot be read, with the operating system's reason.
bool read_file(const std::string& path, std::string& bytes, std::string& reason);

// Reads the relay's own page, page.html, wherever the relay is started from: beside the relay program
// itself, where the build puts it, or, if it cannot be read there, in share/mythosline/ beside the
// program's own directory, where an install and a release's archive put it (BRIEF-S7-16). False if
// neither can be read, with both paths, as UTF-8, each with its reason.
bool read_own_page(std::string& bytes, std::string& reason);

// Calls `on_interrupt` on a thread of its own each time the relay is interrupted: SIGINT or SIGTERM
// on POSIX; Ctrl+C, Ctrl+Break or the console closing on Windows. Called once, before any other
// thread starts. When the console closes, Windows ends the program soon after; the handler waits
// for the relay to finish until then.
void watch_interrupts(std::function<void()> on_interrupt);

// The relay's own peak resident memory so far, in whole megabytes rounded up; 0 if it is unknown.
std::uint64_t peak_memory_mb();

// Sets the options of the listening socket, before it is bound: its address can be bound again as
// soon as the relay has stopped, but never by two programs at once (POSIX: SO_REUSEADDR alone;
// Windows: SO_EXCLUSIVEADDRUSE). `socket` is cpp-httplib's socket_t, an int on POSIX and a SOCKET
// on Windows.
void listening_socket_options(std::uintptr_t socket);

// Forgets the last socket error, and gives the reason for the last one, for a failed bind; an
// empty string if the system gave none.
void clear_socket_error();
std::string socket_error();

}  // namespace relay::system
