// The one file of the engine that includes <windows.h>.
#include "engine/save.hpp"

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
#else
#include <cerrno>
#include <cstdio>
#endif

namespace engine {

namespace {

#ifdef _WIN32

// The system's text for a Windows error code, as UTF-8, followed by the code.
std::string windows_error_text(DWORD code) {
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

#endif

}  // namespace

void replace_file(const std::filesystem::path& from, const std::filesystem::path& to) {
#ifdef _WIN32
    // std::filesystem::rename from MinGW's library has not always replaced an existing target.
    const std::wstring wide_from = from.wstring();
    const std::wstring wide_to = to.wstring();
    if (MoveFileExW(wide_from.c_str(), wide_to.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0) {
        return;
    }
    const std::string reason = windows_error_text(GetLastError());
#else
    // POSIX rename replaces the target in one step.
    if (std::rename(from.c_str(), to.c_str()) == 0) return;
    const std::string reason = save_detail::errno_text(errno);
#endif
    throw SaveError("cannot replace " + save_detail::path_text(to) + " with " +
                    save_detail::path_text(from) + ": " + reason);
}

}  // namespace engine
