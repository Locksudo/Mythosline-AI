// Private to engine_save: the text of header.json, snapshot.json and each line of log.jsonl.
#pragma once
#include <stdexcept>
#include <string>
#include <string_view>

#include "engine/save.hpp"

namespace engine::save_detail {

// What is wrong with a piece of save text, without the file name; the caller adds it.
struct FormatError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Each returns the whole text, ending in '\n'. Throws FormatError for what cannot be written:
// a header format other than kSaveFormat, text that is not UTF-8, a list inside a list, a snapshot
// entity whose ID is not its key, a summary record whose `folded` is below 1, a player, flag, opening,
// closing, correction or replaced record whose `turn` is below 1, a usage record with a negative
// token count or with both `summary_call` and `narrator_call` set, a flag of an unknown kind or with
// no word or an empty word, or a correction with an empty `by` or `note`.
std::string encode_header(const SaveHeader& h);
std::string encode_snapshot(const Snapshot& s);
std::string encode_record(const LogRecord& r);  // one line

// Each throws FormatError. `line` is one log line without its '\n' (and without a '\r' before it).
SaveHeader decode_header(std::string_view text);
Snapshot decode_snapshot(std::string_view text);
LogRecord decode_record(std::string_view line);

}  // namespace engine::save_detail
