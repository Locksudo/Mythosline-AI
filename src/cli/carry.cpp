// `mythosline carry <experience> --from <save> [--to <new save>]` (BRIEF-S7-11; design sections 9 and 13):
// makes a new save from an old one, for the experience's files as they now stand and in the newest save
// format. engine_carry works out what goes into it; this file reads the old save, prints the report and
// writes the new save.
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>

#include "cli.hpp"
#include "engine/carry.hpp"
#include "engine/problem.hpp"
#include "engine/save.hpp"

namespace engine::cli {

namespace fs = std::filesystem;

namespace {

// "<n> <thing>", with the singular when n is 1.
std::string counted(int n, const char* one, const char* many) {
    return std::to_string(n) + " " + (n == 1 ? one : many);
}

const char* word_of(CarryLine::Kind kind) {
    switch (kind) {
        case CarryLine::Kind::Missing:
            return "missing: ";
        case CarryLine::Kind::LeftOut:
            return "left out: ";
        case CarryLine::Kind::Kept:
            return "kept: ";
    }
    return "";  // not reached
}

int count_of(const Carried& carried, CarryLine::Kind kind) {
    int n = 0;
    for (const CarryLine& line : carried.lines) n += line.kind == kind ? 1 : 0;
    return n;
}

// "41 values changed in play, 14 entities made in play; 1 left out"
std::string counts(const Carried& carried) {
    return counted(carried.values_changed, "value", "values") + " changed in play, " +
           counted(carried.entities_made, "entity", "entities") + " made in play; " +
           std::to_string(count_of(carried, CarryLine::Kind::LeftOut)) + " left out";
}

// Whether `path` is the directory `dir`, or would be somewhere inside it.
bool is_inside(const fs::path& path, const fs::path& dir) {
    std::error_code ec;
    fs::path p = fs::weakly_canonical(fs::absolute(path, ec), ec);
    while (!p.empty()) {
        if (fs::equivalent(p, dir, ec)) return true;  // false for a path that is not there
        const fs::path parent = p.parent_path();
        if (parent == p) break;
        p = parent;
    }
    return false;
}

// Writes the new save in opts.to, and returns "", or why it could not. Then nothing of it is left: a
// disk that fills part-way leaves files that are no save, which are taken away again, but only from a
// directory that was not there or was empty before.
std::string write_save(const Carried& carried, const CarryOptions& opts) {
    if (is_inside(*opts.to, opts.from)) {
        return "cannot create a save in " + opts.to_text + ": it is inside the old save";
    }
    std::error_code ec;
    const bool there = fs::exists(*opts.to, ec);
    const bool ours = !there || (fs::is_directory(*opts.to, ec) && fs::is_empty(*opts.to, ec));
    try {
        SaveWriter::create_with_log(*opts.to, carried.header, carried.records, carried.snapshot, carried.start);
        return "";
    } catch (const SaveError& e) {
        if (ours && e.why != SaveProblem::Open) {
            for (const fs::directory_entry& file : fs::directory_iterator(*opts.to, ec)) fs::remove(file.path(), ec);
            if (!there) fs::remove(*opts.to, ec);
        }
        return e.what();
    }
}

}  // namespace

int run_carry(const CarryOptions& opts, Output& out) {
    const CheckedExperience checked = check_experience(opts.experience);
    if (!checked.runnable) {
        for (const Problem& p : checked.problems) out.line(format_problem(p));
        return 1;
    }

    Carried carried;
    try {
        // Held until the save has been read, so that no program plays it meanwhile. A save of format 3
        // has no lock file, and gets none.
        const SaveLock lock = SaveLock::take_if_there(opts.from);
        carried = carry(checked.game, load_save(opts.from, true));
    } catch (const SaveError& e) {  // as play reports a save it cannot open
        out.line(e.what());
        return 1;
    }

    for (const CarryLine& line : carried.lines) out.line(word_of(line.kind) + line.what + ": " + line.text);
    if (!carried.possible) {
        out.line("cannot be carried over: " + std::to_string(count_of(carried, CarryLine::Kind::Missing)) + " missing");
        return 1;
    }
    if (!opts.to) {
        out.line("can be carried over: " + counts(carried));
        return 0;
    }
    const std::string reason = write_save(carried, opts);
    if (!reason.empty()) {
        out.line("nothing was written: " + reason);
        return 1;
    }
    out.line("carried over to " + opts.to_text + ": " + counts(carried));
    return 0;
}

}  // namespace engine::cli
