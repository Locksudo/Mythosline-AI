// The small console program that app_child_no_console starts. It says on standard output, and by
// its exit code, whether it has a console window:
//
//   10  it has none
//   11  it has one that is not visible
//   12  it has one that a person would see
//
// Only Windows gives a program a console window, so elsewhere the answer is always 10.
#include <cstdio>

#ifdef _WIN32
#include <windows.h>
#endif

int main() {
#ifdef _WIN32
    if (const HWND window = GetConsoleWindow()) {
        if (IsWindowVisible(window)) {
            std::puts("a console window that is visible");
            return 12;
        }
        std::puts("a console window that is not visible");
        return 11;
    }
#endif
    std::puts("no console window");
    return 10;
}
