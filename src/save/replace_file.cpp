// Replacing one file with another in one step, and opening a file that another program may be moving.
// Their Windows code, and the lock's in lock.cpp, are the engine's only code that includes <windows.h>.
#include "engine/save.hpp"

#include <cstdint>
#include <cstdio>
#include <string>

#include "files.hpp"

#ifdef _WIN32
// MinGW's libstdc++ already defines NOMINMAX; define each only if it is not yet defined.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <fcntl.h>
#include <io.h>
#else
#include <cerrno>
#endif

namespace engine {

#ifdef _WIN32

std::string save_detail::windows_error_text(unsigned long code) {
    wchar_t* buf = nullptr;
    const DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                       FORMAT_MESSAGE_IGNORE_INSERTS,
                                   nullptr, code, 0, reinterpret_cast<LPWSTR>(&buf), 0, nullptr);
    std::string text;
    if (n != 0 && buf != nullptr) {
        const int len = WideCharToMultiByte(CP_UTF8, 0, buf, static_cast<int>(n), nullptr, 0,
                                            nullptr, nullptr);
        if (len > 0) {
            text.resize(static_cast<std::size_t>(len));
            WideCharToMultiByte(CP_UTF8, 0, buf, static_cast<int>(n), text.data(), len, nullptr,
                                nullptr);
        }
    }
    if (buf != nullptr) LocalFree(buf);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ' ||
                             text.back() == '.')) {
        text.pop_back();
    }
    const std::string number = "Windows error " + std::to_string(code);
    return text.empty() ? number : text + " (" + number + ")";
}

namespace {

// Windows refuses to replace, or to move, a file for as long as another program has it open. A
// reader of the save has each file open only for a moment, so the replacement is tried again every
// kRetryPause milliseconds, kRetries times: one second in all.
constexpr DWORD kRetryPause = 25;
constexpr int kRetries = 40;

bool may_pass(DWORD error) {
    return error == ERROR_ACCESS_DENIED || error == ERROR_SHARING_VIOLATION;
}

}  // namespace

#endif

std::FILE* save_detail::open_to_read(const std::filesystem::path& p) {
#ifdef _WIN32
    // Windows' fopen neither opens a file that is being renamed nor lets one that it has open be
    // renamed. Sharing FILE_SHARE_DELETE allows both, so a reader and a writer seldom meet.
    const HANDLE handle = CreateFileW(p.c_str(), GENERIC_READ,
                                      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                      OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return open_file(p, "rb");  // fails too, and sets errno
    const int fd = _open_osfhandle(reinterpret_cast<std::intptr_t>(handle), _O_RDONLY | _O_BINARY);
    if (fd == -1) {
        CloseHandle(handle);
        return nullptr;
    }
    std::FILE* f = _fdopen(fd, "rb");
    if (!f) _close(fd);
    return f;
#else
    return open_file(p, "rb");
#endif
}

void replace_file(const std::filesystem::path& from, const std::filesystem::path& to) {
#ifdef _WIN32
    // std::filesystem::rename from MinGW's library has not always replaced an existing target.
    const std::wstring wide_from = from.wstring();
    const std::wstring wide_to = to.wstring();
    DWORD error = 0;
    for (int tried = 0;; ++tried) {
        if (MoveFileExW(wide_from.c_str(), wide_to.c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0) {
            return;
        }
        error = GetLastError();
        if (tried == kRetries || !may_pass(error)) break;
        Sleep(kRetryPause);
    }
    const std::string reason = save_detail::windows_error_text(error);
#else
    // POSIX rename replaces the target in one step.
    if (std::rename(from.c_str(), to.c_str()) == 0) return;
    const std::string reason = save_detail::errno_text(errno);
#endif
    throw SaveError("cannot replace " + save_detail::path_text(to) + " with " +
                    save_detail::path_text(from) + ": " + reason);
}

}  // namespace engine
