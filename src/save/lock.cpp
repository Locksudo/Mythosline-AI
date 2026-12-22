// The lock on a save (design section 9, D-123): the file `lock` inside it, held with flock on Linux
// and opened with no sharing on Windows, where this file and replace_file.cpp are the engine's only
// ones that include <windows.h>.
#include "engine/save.hpp"

#include <string>
#include <utility>

#include "files.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace engine {

namespace fs = std::filesystem;
using save_detail::path_text;

namespace {

constexpr std::intptr_t kNone = -1;

[[noreturn]] void already_open(const fs::path& dir) {
    throw SaveError("the save in " + path_text(dir) + " is open in another program", SaveProblem::Open);
}

[[noreturn]] void cannot_lock(const fs::path& file, const std::string& reason) {
    throw SaveError("lock: cannot open " + path_text(file) + ": " + reason);
}

void let_go(std::intptr_t file) {
    if (file == kNone) return;
#ifdef _WIN32
    CloseHandle(reinterpret_cast<HANDLE>(file));
#else
    ::close(static_cast<int>(file));
#endif
}

}  // namespace

// With `make` false, a lock file that is not there gives a lock that holds nothing.
SaveLock SaveLock::lock_file(const fs::path& dir, bool make) {
    const fs::path file = dir / "lock";
    SaveLock lock;
#ifdef _WIN32
    // No sharing: any second opening is refused while this one lasts. No security attributes, so no
    // child process inherits the handle.
    const HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                      make ? OPEN_ALWAYS : OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        if (error == ERROR_SHARING_VIOLATION) already_open(dir);
        if (!make && (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)) return lock;
        cannot_lock(file, save_detail::windows_error_text(error));
    }
    lock.file_ = reinterpret_cast<std::intptr_t>(handle);
#else
    // O_CLOEXEC: no program started from this one inherits the lock.
    const int fd = ::open(file.c_str(), O_RDWR | O_CLOEXEC | (make ? O_CREAT : 0), 0666);
    if (fd < 0) {
        if (!make && (errno == ENOENT || errno == ENOTDIR)) return lock;
        cannot_lock(file, save_detail::errno_text(errno));
    }
    lock.file_ = fd;
    if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
        if (errno == EWOULDBLOCK) already_open(dir);
        cannot_lock(file, save_detail::errno_text(errno));
    }
#endif
    return lock;
}

SaveLock SaveLock::take(const fs::path& dir) {
    return lock_file(dir, true);
}

SaveLock SaveLock::take_if_there(const fs::path& dir) {
    return lock_file(dir, false);
}

bool SaveLock::held() const {
    return file_ != kNone;
}

SaveLock::SaveLock(SaveLock&& other) noexcept : file_(std::exchange(other.file_, kNone)) {}

SaveLock& SaveLock::operator=(SaveLock&& other) noexcept {
    if (this != &other) {
        let_go(file_);
        file_ = std::exchange(other.file_, kNone);
    }
    return *this;
}

SaveLock::~SaveLock() {
    let_go(file_);
}

}  // namespace engine
