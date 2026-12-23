// app_fake_program: a program for the tests of this directory to run in place of mythosline. It
// uses no Qt. Its first argument says what it does:
//
//   --version              prints APP_FAKE_VERSION
//   describe <directory>   prints APP_FAKE_DESCRIBE, writes APP_FAKE_PROBLEMS on standard error,
//                          and exits with the code APP_FAKE_EXIT, or 0
//   serve ...              says nothing until its input ends, then exits with 0, as an engine would
//                          whose model never answers
//   say <n> <out> <err>    prints <out>, writes <err> on standard error, and exits with <n>
//   read                   waits until its input ends, then prints "the input has ended"
//   crash                  crashes
//   wait <file>            writes the number of its process in <file>, then says nothing for a
//                          minute, which is longer than any test waits
//
// APP_FAKE_CRASH and APP_FAKE_WAIT each name a first argument, --version or describe, for which it
// crashes or waits instead.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <csignal>
#include <unistd.h>
#endif

namespace {

std::string variable(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

[[noreturn]] void crash() {
#ifdef _WIN32
    // Ends as a program does that read memory it may not, without the system's window about it.
    TerminateProcess(GetCurrentProcess(), 0xC0000005);
#else
    std::raise(SIGKILL);
#endif
    std::abort();  // not reached
}

[[noreturn]] void wait() {
    std::this_thread::sleep_for(std::chrono::minutes(1));
    std::exit(1);
}

void read_to_end() {
    while (std::getchar() != EOF) {
    }
}

}  // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);  // as mythosline does
    _setmode(_fileno(stderr), _O_BINARY);
#endif
    const auto argument = [argc, argv](int at) { return std::string(at < argc ? argv[at] : ""); };
    const std::string what = argument(1);

    if (what == "--version" || what == "describe") {
        if (variable("APP_FAKE_CRASH") == what) crash();
        if (variable("APP_FAKE_WAIT") == what) wait();
        if (what == "--version") {
            std::printf("%s\n", variable("APP_FAKE_VERSION").c_str());
            return 0;
        }
        std::fputs(variable("APP_FAKE_DESCRIBE").c_str(), stdout);
        std::fputs(variable("APP_FAKE_PROBLEMS").c_str(), stderr);
        return std::atoi(variable("APP_FAKE_EXIT").c_str());
    }
    if (what == "serve") {
        read_to_end();
        return 0;
    }
    if (what == "say") {
        std::fputs(argument(3).c_str(), stdout);
        std::fputs(argument(4).c_str(), stderr);
        return std::atoi(argument(2).c_str());
    }
    if (what == "read") {
        read_to_end();
        std::fputs("the input has ended", stdout);
        return 0;
    }
    if (what == "crash") crash();
    if (what == "wait") {
        std::FILE* file = std::fopen(argument(2).c_str(), "wb");
        if (!file) return 3;
#ifdef _WIN32
        std::fprintf(file, "%lu\n", GetCurrentProcessId());
#else
        std::fprintf(file, "%ld\n", static_cast<long>(getpid()));
#endif
        std::fclose(file);
        wait();
    }
    std::fprintf(stderr, "app_fake_program: it does not know '%s'\n", what.c_str());
    return 2;
}
