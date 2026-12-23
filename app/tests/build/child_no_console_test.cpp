// app_child_no_console: a program of the graphical kind, as mythosline-app is on Windows, starts a
// console program (console_child.cpp) with QProcess, as the app starts the engine, and no console
// window appears for it. On Linux, where there is none to appear, the child has only to answer.
//
// This program has to have no console itself, or the child would share it and prove nothing: so it
// is built with WIN32_EXECUTABLE, and first checks that it has none. It reports by its exit code,
// which is 0 if all is well; what it prints is there for a person.
#include <QCoreApplication>
#include <QProcess>
#include <cstdio>

#ifdef _WIN32
#include <windows.h>
#endif

int main(int argc, char** argv) {
    QCoreApplication application(argc, argv);
#ifdef _WIN32
    if (GetConsoleWindow()) {
        std::puts("this test has a console window of its own, so it can prove nothing");
        return 2;
    }
#endif

    QProcess child;
    child.start(qEnvironmentVariable("APP_CONSOLE_CHILD"), QStringList());
    if (!child.waitForFinished() || child.exitStatus() != QProcess::NormalExit) {
        std::printf("the child gave no answer: %s\n", qPrintable(child.errorString()));
        return 3;
    }
    const int answer = child.exitCode();
    const QByteArray said = child.readAllStandardOutput().trimmed();
    std::printf("the child exited with %d: %s\n", answer, said.constData());
    return answer == 10 || answer == 11 ? 0 : 1;
}
