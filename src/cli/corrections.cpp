// `mythosline corrections <save>` (BRIEF-S6-14, choice 10; design section 13): lists every correction a
// save records and every narration flag, as a candidate correction, in log order, and changes
// nothing. It reads the save alone, with no experience, so it can be run on any save, one of format 3
// included (BRIEF-S7-11, choice 13).
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "cli.hpp"
#include "engine/save.hpp"

namespace engine::cli {

namespace {

// "<n> <thing>", with the singular when n is 1.
std::string counted(std::size_t n, const char* one, const char* many) {
    return std::to_string(n) + " " + (n == 1 ? one : many);
}

std::string joined(const std::vector<std::string>& words) {
    std::string out;
    for (std::size_t i = 0; i < words.size(); ++i) {
        if (i > 0) out += ", ";
        out += words[i];
    }
    return out;
}

}  // namespace

int run_corrections(const std::filesystem::path& save, Output& out) {
    LoadedSave saved;
    try {
        saved = load_save(save, true);
    } catch (const SaveError& e) {  // as play reports a save it cannot read
        out.line(e.what());
        return 1;
    }

    // Every line, a rewrite's replaced lines included: a correction whose rewrite could not finish
    // shows as recorded only, as its line says, and the turns a rewrite replaced keep their flags.
    std::size_t corrections = 0;
    std::size_t flags = 0;
    for (const LogRecord& r : saved.records) {
        const std::string turn = "turn " + std::to_string(r.turn) + ": ";
        if (r.type == RecordType::Correction) {
            ++corrections;
            out.line(turn + "correction by " + r.by + (r.rewrite ? ", the turn played again: " : ": ") + r.note);
        } else if (r.type == RecordType::Flag) {
            ++flags;
            const std::string kind = r.flag_kind == "possible_leak" ? "possible leak" : r.flag_kind;
            out.line(turn + "narration flag, a candidate correction: " + kind + ": " + joined(r.words));
        }
    }
    out.line(counted(corrections, "correction", "corrections") + ", " + counted(flags, "flag", "flags"));
    return 0;
}

}  // namespace engine::cli
