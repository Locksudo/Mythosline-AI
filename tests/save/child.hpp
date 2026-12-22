// A second process for the save tests (BRIEF-S7-04): this test's own executable, started again with
// the name of the part it plays. The child finds its parent's temporary directory by name
// (save_test::temp_path), and says that it has got somewhere by making a file there.
#pragma once
#include <chrono>
#include <string>
#include <thread>

#include "support.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <csignal>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace save_test {

inline void pause_for(int milliseconds) {
    std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
}

// Waits up to 20 seconds for `p` to exist.
inline bool wait_for_file(const fs::path& p) {
    for (int i = 0; i < 4000; ++i) {
        std::error_code ignored;
        if (fs::exists(p, ignored)) return true;
        pause_for(5);
    }
    return false;
}

class Child {
public:
    // Runs this program, whose argv[0] is `self`, with the one argument `part`.
    Child(const char* self, const std::string& part) {
#ifdef _WIN32
        (void)self;
        wchar_t program[32768];
        const DWORD size = GetModuleFileNameW(nullptr, program, 32768);
        std::wstring line = L"\"" + std::wstring(program, size) + L"\" " + std::wstring(part.begin(), part.end());
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        // Handles that can be inherited are: the lock's must not be one of them.
        if (CreateProcessW(program, line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &startup, &process)) {
            CloseHandle(process.hThread);
            process_ = process.hProcess;
        }
#else
        std::string program = self;
        std::string argument = part;
        char* argv[] = {program.data(), argument.data(), nullptr};
        if (::posix_spawn(&process_, self, nullptr, nullptr, argv, environ) != 0) process_ = -1;
#endif
        if (!started()) engine_test::fail("the child process starts", __FILE__, __LINE__);
    }
    ~Child() { kill(); }
    Child(const Child&) = delete;
    Child& operator=(const Child&) = delete;

    bool started() const { return process_ != kNone; }

    // Whether it has not ended yet; its exit code is kept once it has.
    bool running() {
        if (!started()) return false;
#ifdef _WIN32
        if (WaitForSingleObject(process_, 0) == WAIT_TIMEOUT) return true;
        end();
#else
        int status = 0;
        if (::waitpid(process_, &status, WNOHANG) == 0) return true;
        ended(status);
#endif
        return false;
    }

    // Ends it by force, if it has not ended, and waits until it has.
    void kill() {
        if (!started()) return;
#ifdef _WIN32
        TerminateProcess(process_, 99);
        WaitForSingleObject(process_, INFINITE);
        end();
#else
        ::kill(process_, SIGKILL);
        int status = 0;
        ::waitpid(process_, &status, 0);
        ended(status);
#endif
    }

    // Its exit code; -1 while it runs, or if it was ended by force.
    int exit_code() const { return exit_code_; }

private:
#ifdef _WIN32
    static constexpr HANDLE kNone = nullptr;
    HANDLE process_ = kNone;
    void end() {
        DWORD code = 0;
        if (GetExitCodeProcess(process_, &code) && code != 99) exit_code_ = static_cast<int>(code);
        CloseHandle(process_);
        process_ = kNone;
    }
#else
    static constexpr pid_t kNone = -1;
    pid_t process_ = kNone;
    void ended(int status) {
        if (WIFEXITED(status)) exit_code_ = WEXITSTATUS(status);
        process_ = kNone;
    }
#endif
    int exit_code_ = -1;
};

}  // namespace save_test
