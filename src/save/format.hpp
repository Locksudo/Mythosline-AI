// Private to engine_save: the text of header.json, the snapshots and each line of log.jsonl.
#pragma once
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>

#include "engine/save.hpp"

namespace engine::save_detail {

// What is wrong with a piece of save text, without the file name; the caller adds it.
struct FormatError : std::runtime_error {
    explicit FormatError(const std::string& what, SaveProblem why = SaveProblem::Unreadable)
        : std::runtime_error(what), why(why) {}
    SaveProblem why;  // for what was read; what cannot be written is SaveProblem::Other
};

// Each returns the whole text, ending in '\n'. Throws FormatError for what cannot be written:
// a header format other than kSaveFormat, text that is not UTF-8, a list inside a list, a snapshot
// entity whose ID is not its key, a summary record whose `folded` is below 1, a player, flag, opening,
// closing, correction, replaced or put-back record whose `turn` is below 1, a usage record with a
// negative token count, with both `summary_call` and `narrator_call` set or with more cached and
// written tokens than its input, a flag of an unknown kind or with no word or an empty word, a
// correction with an empty `by` or `note`, an action with no name, with arguments that are not a JSON
// object or with a result that is not JSON, a put-back record with no reason, or a carried record
// whose format is below 1.
std::string encode_header(const SaveHeader& h);
std::string encode_record(const LogRecord& r);  // one line

// A snapshot's text. Turning values into text is nearly all that a snapshot costs, so the encoder
// keeps each entity's text beside a copy of the entity, and makes it again only for an entity that
// differs from its copy (design section 9, D-123). The text is the same as a new encoder's.
class SnapshotEncoder {
public:
    std::string encode(const Snapshot& s);

private:
    struct Kept {
        Entity entity;
        std::string text;  // empty until the entity has been written
    };
    std::map<std::string, Kept> kept_;  // by ID, as Snapshot::entities is
};

// Each throws FormatError. `line` is one log line without its '\n' (and without a '\r' before it).
// decode_header reads kSaveFormat, and format 3 too with `older_too`; any other is refused with the
// words and the SaveProblem for its number.
SaveHeader decode_header(std::string_view text, bool older_too);
Snapshot decode_snapshot(std::string_view text);
LogRecord decode_record(std::string_view line);

}  // namespace engine::save_detail
