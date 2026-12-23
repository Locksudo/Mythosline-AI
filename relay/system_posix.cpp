// The relay's platform code on POSIX systems, Linux above all (system.hpp).
#include "system.hpp"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <thread>

#include <fcntl.h>
#include <sys/random.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <unistd.h>

namespace relay::system {

namespace {

constexpr std::uint64_t kBytesPerMb = 1024 * 1024;

// The pipe an interrupt writes one byte into, from the signal handler, which may do little else.
int interrupt_pipe[2] = {-1, -1};

extern "C" void on_signal(int) {
    const int saved = errno;
    const char byte = 1;
    [[maybe_unused]] const ssize_t n = ::write(interrupt_pipe[1], &byte, 1);
    errno = saved;
}

}  // namespace

bool random_bytes(unsigned char* bytes, std::size_t size, std::string& reason) {
    std::size_t got = 0;
    while (got < size) {
        const ssize_t n = ::getrandom(bytes + got, size - got, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            reason = std::strerror(errno);
            return false;
        }
        got += static_cast<std::size_t>(n);
    }
    return true;
}

bool read_file(const std::string& path, std::string& bytes, std::string& reason) {
    std::FILE* file = std::fopen(path.c_str(), "rb");
    if (file == nullptr) {
        reason = std::strerror(errno);
        return false;
    }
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

bool read_own_page(std::string& bytes, std::string& reason) {
    // Linux names the running program in /proc/self/exe.
    std::string program(4096, '\0');
    const ssize_t n = ::readlink("/proc/self/exe", program.data(), program.size());
    if (n <= 0 || static_cast<std::size_t>(n) >= program.size()) {
        reason = "the relay program's own directory cannot be found";
        return false;
    }
    program.resize(static_cast<std::size_t>(n));
    const std::string directory = program.substr(0, program.rfind('/'));
    const std::string beside = directory + "/page.html";
    const std::string installed = directory.substr(0, directory.rfind('/')) + "/share/mythosline/page.html";
    std::string beside_reason;
    if (read_file(beside, bytes, beside_reason) || read_file(installed, bytes, reason)) return true;
    reason = "neither '" + beside + "' (" + beside_reason + ") nor '" + installed + "' (" + reason + ")";
    return false;
}

void watch_interrupts(std::function<void()> on_interrupt) {
    if (::pipe2(interrupt_pipe, O_CLOEXEC) != 0) return;
    struct sigaction action {};
    action.sa_handler = on_signal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART;
    ::sigaction(SIGINT, &action, nullptr);
    ::sigaction(SIGTERM, &action, nullptr);
    // Waits for the handler's bytes for as long as the relay runs; the relay exits without joining it.
    std::thread([on_interrupt = std::move(on_interrupt)] {
        char byte = 0;
        for (;;) {
            const ssize_t n = ::read(interrupt_pipe[0], &byte, 1);
            if (n == 1) {
                on_interrupt();
            } else if (n < 0 && errno == EINTR) {
                continue;
            } else {
                return;
            }
        }
    }).detach();
}

std::uint64_t peak_memory_mb() {
    rusage usage{};
    if (::getrusage(RUSAGE_SELF, &usage) != 0 || usage.ru_maxrss < 0) return 0;
    const std::uint64_t kilobytes = static_cast<std::uint64_t>(usage.ru_maxrss);  // kilobytes on Linux
    return (kilobytes * 1024 + kBytesPerMb - 1) / kBytesPerMb;
}

void listening_socket_options(std::uintptr_t socket) {
    // SO_REUSEADDR lets the address be bound again while connections of a relay that has stopped
    // are still closing. Unlike SO_REUSEPORT, which cpp-httplib sets by default, it never lets a
    // second program listen on the same address while the first still does.
    const int one = 1;
    ::setsockopt(static_cast<int>(socket), SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
}

void clear_socket_error() {
    errno = 0;
}

std::string socket_error() {
    return errno == 0 ? std::string() : std::string(std::strerror(errno));
}

}  // namespace relay::system
