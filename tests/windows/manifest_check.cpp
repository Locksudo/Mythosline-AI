// manifest_check <program>... (test windows_manifest, BRIEF-S5-04): for each program, loads it as
// a data file, without running it, counts its application manifests (resources of type 24,
// RT_MANIFEST) across every name and language, and reads the one there is. Prints
//
//   <file name>: one manifest, active code page UTF-8
//
// for a program whose one manifest has ID 1, the one Windows reads when it starts a program, and
// declares <activeCodePage>UTF-8</activeCodePage>; otherwise prints what is wrong and goes on. Exits
// with code 1 at the end if anything was wrong, 0 if nothing was.
//
// The programs' paths are read from the wide command line, so that this check does not itself rely
// on the manifest it checks.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr std::string_view kUtf8 = "<activeCodePage>UTF-8</activeCodePage>";

// One manifest found: its name (an integer ID, or a string) and its language.
struct Manifest {
    bool is_id = true;
    WORD id = 0;
    std::wstring name;
    WORD language = 0;
};

std::string utf8(std::wstring_view text) {
    if (text.empty()) return std::string();
    const int size = static_cast<int>(text.size());
    const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), size, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string out(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), size, out.data(), n, nullptr, nullptr);
    return out;
}

// The system's text for an error code, without the line end FormatMessage puts after it.
std::string error_text(DWORD code) {
    wchar_t buffer[512];
    const DWORD n = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0,
                                   buffer, static_cast<DWORD>(sizeof(buffer) / sizeof(buffer[0])), nullptr);
    std::wstring text(buffer, n);
    while (!text.empty() && (text.back() == L'\n' || text.back() == L'\r' || text.back() == L' ')) text.pop_back();
    return utf8(text) + " (error " + std::to_string(code) + ")";
}

std::string shown(const Manifest& m) {
    const std::string name = m.is_id ? std::to_string(m.id) : "\"" + utf8(m.name) + "\"";
    return "ID " + name + ", language " + std::to_string(m.language);
}

LPCWSTR resource_name(const Manifest& m) {
    return m.is_id ? MAKEINTRESOURCEW(m.id) : m.name.c_str();
}

BOOL CALLBACK on_language(HMODULE, LPCWSTR, LPCWSTR name, WORD language, LONG_PTR found) {
    Manifest m;
    if (IS_INTRESOURCE(name)) {
        m.id = static_cast<WORD>(reinterpret_cast<ULONG_PTR>(name));
    } else {
        m.is_id = false;
        m.name = name;
    }
    m.language = language;
    reinterpret_cast<std::vector<Manifest>*>(found)->push_back(m);
    return TRUE;
}

BOOL CALLBACK on_name(HMODULE module, LPCWSTR type, LPWSTR name, LONG_PTR found) {
    EnumResourceLanguagesW(module, type, name, on_language, found);
    return TRUE;
}

// Checks one program; prints one line and returns true if all is well.
bool check(const std::wstring& path) {
    const std::size_t slash = path.find_last_of(L"\\/");
    const std::string file = utf8(slash == std::wstring::npos ? path : path.substr(slash + 1));
    const auto wrong = [&](const std::string& what) {
        std::printf("%s: %s\n", file.c_str(), what.c_str());
        return false;
    };

    const HMODULE module =
        LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (module == nullptr) return wrong("cannot load it as a data file: " + error_text(GetLastError()));

    LPCWSTR manifest_type = MAKEINTRESOURCEW(24);  // RT_MANIFEST
    std::vector<Manifest> found;
    if (!EnumResourceNamesW(module, manifest_type, on_name, reinterpret_cast<LONG_PTR>(&found))) {
        const DWORD error = GetLastError();
        if (error != ERROR_RESOURCE_TYPE_NOT_FOUND && error != ERROR_RESOURCE_DATA_NOT_FOUND) {
            FreeLibrary(module);
            return wrong("cannot list its manifests: " + error_text(error));
        }
    }

    bool ok = false;
    if (found.empty()) {
        wrong("no manifest");
    } else if (found.size() > 1) {
        std::string list;
        for (const Manifest& m : found) list += (list.empty() ? "" : "; ") + shown(m);
        wrong(std::to_string(found.size()) + " manifests, expected one: " + list);
    } else {
        const Manifest& m = found.front();
        const HRSRC resource = FindResourceExW(module, manifest_type, resource_name(m), m.language);
        const HGLOBAL loaded = resource != nullptr ? LoadResource(module, resource) : nullptr;
        const void* bytes = loaded != nullptr ? LockResource(loaded) : nullptr;
        if (bytes == nullptr) {
            wrong("cannot read its manifest (" + shown(m) + "): " + error_text(GetLastError()));
        } else {
            const std::string_view text(static_cast<const char*>(bytes), SizeofResource(module, resource));
            if (!m.is_id || m.id != 1) {
                wrong("one manifest, but with " + shown(m) + ": Windows reads only ID 1 when it starts a program");
            } else if (text.find(kUtf8) == std::string_view::npos) {
                wrong("one manifest (" + shown(m) + "), but it lacks " + std::string(kUtf8));
            } else {
                std::printf("%s: one manifest, active code page UTF-8\n", file.c_str());
                ok = true;
            }
        }
    }
    FreeLibrary(module);
    return ok;
}

}  // namespace

int main() {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv == nullptr) {
        std::printf("manifest_check: cannot read the command line: %s\n", error_text(GetLastError()).c_str());
        return 1;
    }
    if (argc < 2) {
        std::printf("usage: manifest_check <program>...\n");
        LocalFree(argv);
        return 1;
    }
    bool all_ok = true;
    for (int i = 1; i < argc; ++i) {
        if (!check(argv[i])) all_ok = false;
    }
    LocalFree(argv);
    std::fflush(stdout);
    return all_ok ? 0 : 1;
}
