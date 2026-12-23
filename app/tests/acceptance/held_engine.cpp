// app_held_engine: a stand-in for mythosline that is in the middle of a turn for as long as a test
// wants, as the engine is for up to a minute while the Storyteller thinks. It uses neither Qt nor
// anything of the engine's.
//
//   --version      prints the version of an engine that fits the app
//   describe ...   describes a game for one player
//   serve ...      is ready at once. When it is sent a line, whatever it says, it begins a turn for
//                  the line "I wait." and tells the first half of its narration, which names its
//                  own process: "Process 1234 holds this turn." It tells the rest, " Now it ends.",
//                  and ends the turn and itself, once its input has ended: as the engine does
//                  when the app leaves in the middle of a turn. A second line changes nothing.
//                  If the line that began the turn has the words "for ever" in it, the turn never
//                  ends, for a test that stops it. (It ends after ten minutes, in truth, so that
//                  none is left behind by a test that was itself stopped.)
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {

unsigned long process_number() {
#ifdef _WIN32
    return GetCurrentProcessId();
#else
    return static_cast<unsigned long>(getpid());
#endif
}

void write(const std::string& line) {
    std::fputs((line + "\n").c_str(), stdout);
    std::fflush(stdout);
}

// Reads one line; false when the input has ended without one.
bool read_line(std::string& line) {
    line.clear();
    int c = std::getchar();
    if (c == EOF) return false;
    for (; c != EOF && c != '\n'; c = std::getchar()) line += static_cast<char>(c);
    return true;
}

void serve() {
    const std::string budget = R"("budget":{"used":0,"ceiling":50000,"spent":false,"total":0})";
    const std::string status = R"("status":[{"label":"Lamp","text":"lit"}])";
    write(R"({"type":"ready","protocol":3,"experience":"The Held Turn",)"
          R"("players":["character.one"],"continued":false,"opening":false,"waiting":null,)"
          R"("turn":0,"digest":"0",)"
          + budget + "," + status + "}");
    std::string line;
    if (!read_line(line)) return;
    const bool for_ever = line.find("for ever") != std::string::npos;

    const std::string first = "Process " + std::to_string(process_number()) + " holds this turn.";
    const std::string rest = " Now it ends.";
    write(R"({"type":"turn_start","turn":1,"player":"character.one","text":"I wait."})");
    write(R"({"type":"text","reply":1,"text":")" + first + "\"}");
    while (read_line(line)) {
    }
    if (for_ever) std::this_thread::sleep_for(std::chrono::minutes(10));
    write(R"({"type":"text","reply":1,"text":")" + rest + "\"}");
    write(R"({"type":"turn_end","turn":1,"put_back":false,"digest":"1","narration":")" + first
          + rest + "\"," + budget + "," + status + "}");
}

}  // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);  // as mythosline does
#endif
    const std::string what = argc > 1 ? argv[1] : "";
    if (what == "--version") {
        write("mythosline dev (protocol 3, save format 4)");
    } else if (what == "describe") {
        write(R"({"experience":"The Held Turn","players":["character.one"]})");
    } else if (what == "serve") {
        serve();
    } else {
        std::fprintf(stderr, "app_held_engine: it does not know '%s'\n", what.c_str());
        return 2;
    }
    return 0;
}
