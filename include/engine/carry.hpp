// include/engine/carry.hpp
#pragma once
#include <string>
#include <vector>
#include "engine/game.hpp"
#include "engine/save.hpp"

namespace engine {

// Carrying a save over (design section 9, D-092; BRIEF-S7-11): a new save made from an old one, so that
// a chronicle goes on after its experience's files, or the save format, have changed. What play made is
// kept, what play never touched comes from the files as they now stand, and every difference is a line
// of the report.

// One line of the report.
struct CarryLine {
    enum class Kind {
        Missing,  // the chronicle cannot do without it, so nothing can be carried over
        LeftOut,  // a value from play that the files no longer allow; theirs, or the schema's, takes its place
        Kept,     // a value from play, where the files' own starting value differs
    };
    Kind kind = Kind::Kept;
    std::string what;   // "character.player.hunger", or an entity's ID; "[session]" for that table
    std::string text;   // what the report says of it
    friend bool operator==(const CarryLine&, const CarryLine&) = default;
};

struct Carried {
    std::vector<CarryLine> lines;     // the missing, then the left out, then the kept, each by entity and value
    int values_changed = 0;           // values changed in play that were kept, in entities the files have
    int entities_made = 0;            // entities made in play that were kept
    bool possible = false;            // nothing is missing; the four below can be written
    SaveHeader header;
    std::vector<LogRecord> records;   // the old log, every line of it, and then a carried line
    Snapshot snapshot;                // the store and the dice at the end of `records`
    Snapshot start;                   // what the files say now: it reflects no line of the log
};

// Works out the new save. Reads and writes no file. Throws SaveError when the old log does not replay.
//
// `old` may be of format 3, which has no starting values: each value from play that differs from what the
// files now say is then a Kept line, without what the files said before.
Carried carry(const Game& game, const LoadedSave& old);

}  // namespace engine
