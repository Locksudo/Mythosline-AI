// What a save's three files hold, byte for byte, and how load_save reads them back.
#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "support.hpp"

using namespace engine;
using namespace save_test;

namespace {

const fs::path kHeaderFile = "header.json";
const fs::path kSnapshotFile = "snapshot.json";
const fs::path kLogFile = "log.jsonl";

// A save holding the sample header, an empty store and an empty log.
void make_empty_save(const fs::path& dir) {
    SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
}

void test_round_trip() {
    TempDir t("round_trip");
    const fs::path dir = t / "save";
    const SaveHeader h = sample_header();
    const Snapshot s = snapshot_of(0, Pcg32::State{0x853c49e6748fea9bull, 0xda3e39cb94b95bdbull},
                                   {
                                       entity("character.marcus", "character",
                                              {
                                                  {"attitude", integer(-2)},
                                                  {"awake", boolean(true)},
                                                  {"disciplines", list({ref("discipline.dominate"),
                                                                        ref("discipline.presence")})},
                                                  {"name", text("Marcus")},
                                                  {"sire", ref("character.lucia")},
                                              }),
                                       entity("fact.gate_open", "fact", {}),
                                   });
    const std::vector<LogRecord> records = {
        op(OpType::Set, "character.marcus", "attitude", integer(1)),
        op(OpType::Adjust, "character.marcus", "attitude", integer(-1)),
        op(OpType::Add, "character.marcus", "disciplines", ref("discipline.auspex")),
        op(OpType::Remove, "character.marcus", "disciplines", ref("discipline.dominate")),
        op(OpType::Set, "character.marcus", "awake", boolean(false)),
        op(OpType::Set, "character.marcus", "name", text("Marcus the Quiet")),
        op(OpType::Set, "character.marcus", "disciplines", list({})),
        roll(3, 10, "hunger", {8, 3, 1}),
        roll(0, 10, "", {}),
        player("I try to talk my way past the guard."),
        narration("The guard hesitates, then steps aside."),
    };
    {
        SaveWriter w = SaveWriter::create(dir, h, s);
        CHECK_EQ(w.log_lines(), std::size_t{0});
        for (const auto& r : records) w.append(r);
        CHECK_EQ(w.log_lines(), records.size());
    }
    const LoadedSave loaded = load_save(dir);
    CHECK(loaded.header == h);
    CHECK(loaded.snapshot == s);
    CHECK_EQ(loaded.records.size(), records.size());
    CHECK(loaded.records == records);
}

void test_header_bytes() {
    TempDir t("header_bytes");
    make_empty_save(t / "save");
    CHECK_EQ(read_bytes(t / "save" / kHeaderFile),
             std::string(R"({"format":1,"experience":"V5 Sample","content_hash":"0123456789abcdef",)"
                         R"("start_scene":"scene.elysium_gate"})"
                         "\n"));
}

void test_log_bytes() {
    TempDir t("log_bytes");
    const fs::path dir = t / "save";
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        w.append(op(OpType::Set, "character.marcus", "attitude", integer(1)));
        w.append(op(OpType::Add, "character.marcus", "disciplines", ref("discipline.dominate")));
        w.append(op(OpType::Adjust, "character.marcus", "hunger", integer(-2)));
        w.append(op(OpType::Remove, "character.marcus", "tags", text("wary")));
        w.append(op(OpType::Set, "character.marcus", "ranks", list({integer(1), integer(2)})));
        w.append(op(OpType::Set, "character.marcus", "awake", boolean(false)));
        w.append(roll(3, 10, "hunger", {8, 3, 1}));
        w.append(roll(2, 10, "", {10, 1}));
        w.append(player("I try to talk my way past the guard."));
        w.append(narration("The guard hesitates, then steps aside."));
        w.append(narration("She says \"no\".\nThen: C:\\x\t\x01 \xC3\xA9"));
    }
    const std::string expected =
        R"({"t":"op","op":"set","entity":"character.marcus","value":"attitude","arg":1})" "\n"
        R"({"t":"op","op":"add","entity":"character.marcus","value":"disciplines","arg":{"ref":"discipline.dominate"}})" "\n"
        R"({"t":"op","op":"adjust","entity":"character.marcus","value":"hunger","arg":-2})" "\n"
        R"({"t":"op","op":"remove","entity":"character.marcus","value":"tags","arg":"wary"})" "\n"
        R"({"t":"op","op":"set","entity":"character.marcus","value":"ranks","arg":[1,2]})" "\n"
        R"({"t":"op","op":"set","entity":"character.marcus","value":"awake","arg":false})" "\n"
        R"({"t":"roll","count":3,"sides":10,"tag":"hunger","dice":[8,3,1]})" "\n"
        R"({"t":"roll","count":2,"sides":10,"tag":"","dice":[10,1]})" "\n"
        R"({"t":"player","text":"I try to talk my way past the guard."})" "\n"
        R"({"t":"narration","text":"The guard hesitates, then steps aside."})" "\n"
        R"({"t":"narration","text":"She says \"no\".\nThen: C:\\x\t\u0001 )" "\xC3\xA9" R"("})" "\n";
    CHECK_EQ(read_bytes(dir / kLogFile), expected);
}

void test_snapshot_bytes() {
    TempDir t("snapshot_bytes");
    const fs::path dir = t / "save";
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        CHECK_EQ(read_bytes(dir / kSnapshotFile),
                 std::string("{\n"
                             "  \"log_position\": 0,\n"
                             R"(  "rng": {"state":"0000000000000000","inc":"0000000000000000"},)" "\n"
                             "  \"entities\": {}\n"
                             "}\n"));
        for (int n = 0; n < 12; ++n) w.append(player("wait"));
        w.write_snapshot(snapshot_of(
            12, Pcg32::State{0x0123456789abcdefull, 0xffull},
            {
                entity("fact.gate_open", "fact", {}),
                entity("character.marcus", "character",
                       {
                           {"name", text("Marcus")},
                           {"disciplines", list({ref("discipline.presence"), ref("discipline.dominate")})},
                           {"attitude", integer(1)},
                       }),
            }));
    }
    // Entities and values in sorted order; list elements in their own order.
    const std::string expected =
        "{\n"
        "  \"log_position\": 12,\n"
        R"(  "rng": {"state":"0123456789abcdef","inc":"00000000000000ff"},)" "\n"
        "  \"entities\": {\n"
        "    \"character.marcus\": {\n"
        "      \"kind\": \"character\",\n"
        "      \"values\": {\n"
        "        \"attitude\": 1,\n"
        R"(        "disciplines": [{"ref":"discipline.presence"},{"ref":"discipline.dominate"}],)" "\n"
        "        \"name\": \"Marcus\"\n"
        "      }\n"
        "    },\n"
        "    \"fact.gate_open\": {\n"
        "      \"kind\": \"fact\",\n"
        "      \"values\": {}\n"
        "    }\n"
        "  }\n"
        "}\n";
    CHECK_EQ(read_bytes(dir / kSnapshotFile), expected);
}

void test_64bit_words() {
    TempDir t("words");
    const fs::path dir = t / "save";
    const std::int64_t high = std::numeric_limits<std::int64_t>::max();
    const std::int64_t low = std::numeric_limits<std::int64_t>::min();
    const Snapshot first = snapshot_of(0, Pcg32::State{0xffffffffffffffffull, 0x8000000000000001ull},
                                       {entity("counter.big", "counter",
                                               {{"high", integer(high)}, {"low", integer(low)}})});
    const Snapshot second = snapshot_of(1, Pcg32::State{0, 0xfffffffffffffffeull},
                                        {entity("counter.big", "counter",
                                                {{"high", integer(low)}, {"low", integer(high)}})});
    const std::vector<LogRecord> records = {
        op(OpType::Adjust, "counter.big", "low", integer(low)),
    };
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), first);
        const std::string bytes = read_bytes(dir / kSnapshotFile);
        CHECK_CONTAINS(bytes, R"("rng": {"state":"ffffffffffffffff","inc":"8000000000000001"})");
        CHECK_CONTAINS(bytes, "\"high\": 9223372036854775807");
        CHECK_CONTAINS(bytes, "\"low\": -9223372036854775808");
        CHECK(load_save(dir).snapshot == first);

        w.append(records[0]);
        w.write_snapshot(second);
    }
    const LoadedSave loaded = load_save(dir);
    CHECK(loaded.snapshot == second);
    CHECK_EQ(loaded.snapshot.rng.state, std::uint64_t{0});
    CHECK_EQ(loaded.snapshot.rng.inc, std::uint64_t{0xfffffffffffffffeull});
    CHECK(loaded.records == records);
}

void test_text_round_trip() {
    TempDir t("text");
    const fs::path dir = t / "save";
    // Quotes, backslashes, line breaks (a raw '\n' or a final '\r' would break a log line),
    // control characters, a NUL, and UTF-8 of two and four bytes.
    const std::string tricky = std::string("She said \"no\".\nThen: C:\\path\ttab \x01 \x1f ") +
                               std::string("a\0b", 3) + " \xC3\xA9 \xF0\x9F\x8E\xB2 end\r";
    const Snapshot s = snapshot_of(0, {}, {entity("character.marcus", "character",
                                                  {{tricky, text(tricky)}})});
    const std::vector<LogRecord> records = {
        player(tricky),
        narration(tricky),
        op(OpType::Set, "character.marcus", tricky, text(tricky)),
        roll(1, 10, tricky, {7}),
        player(""),
        summary(4, tricky),
    };
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), s);
        for (const auto& r : records) w.append(r);
    }
    const std::string log = read_bytes(dir / kLogFile);
    CHECK_EQ(std::count(log.begin(), log.end(), '\n'), static_cast<std::ptrdiff_t>(records.size()));
    CHECK(log.find('\r') == std::string::npos);
    const LoadedSave loaded = load_save(dir);
    CHECK(loaded.snapshot == s);
    CHECK(loaded.records == records);
}

void test_crlf_accepted() {
    TempDir t("crlf");
    const fs::path dir = t / "save";
    make_empty_save(dir);
    write_bytes(dir / kHeaderFile,
                "{\r\n  \"format\": 1,\r\n  \"experience\": \"V5 Sample\",\r\n"
                "  \"content_hash\": \"0123456789abcdef\",\r\n"
                "  \"start_scene\": \"scene.elysium_gate\"\r\n}\r\n");
    write_bytes(dir / kSnapshotFile,
                "{\"log_position\": 1,\r\n \"rng\": {\"state\": \"0000000000000001\", "
                "\"inc\": \"0000000000000003\"},\r\n \"entities\": {}}\r\n");
    write_bytes(dir / kLogFile,
                "{\"t\":\"player\",\"text\":\"I knock.\"}\r\n"
                "{\"t\":\"narration\",\"text\":\"Nobody answers.\"}\r\n");
    const LoadedSave loaded = load_save(dir);
    CHECK(loaded.header == sample_header());
    CHECK(loaded.snapshot == snapshot_of(1, Pcg32::State{1, 3}, {}));
    CHECK(loaded.records == (std::vector<LogRecord>{player("I knock."), narration("Nobody answers.")}));
}

void test_wrong_format() {
    TempDir t("wrong_format");
    const fs::path dir = t / "save";
    make_empty_save(dir);
    write_bytes(dir / kHeaderFile, R"({"format":2,"experience":"V5 Sample","layout":"new"})" "\n");
    CHECK_EQ(SAVE_ERROR(load_save(dir)), std::string("header.json: unsupported save format 2"));
    write_bytes(dir / kHeaderFile, R"({"format":-1})" "\n");
    CHECK_EQ(SAVE_ERROR(load_save(dir)), std::string("header.json: unsupported save format -1"));
    write_bytes(dir / kHeaderFile, R"({"format":"1"})" "\n");
    CHECK_EQ(SAVE_ERROR(load_save(dir)), std::string("header.json: field 'format' must be an integer"));

    // Nor is another format written.
    SaveHeader h = sample_header();
    h.format = 2;
    const std::string message = SAVE_ERROR(SaveWriter::create(t / "other", h, Snapshot{}));
    CHECK_EQ(message, std::string("header.json: cannot write: unsupported save format 2"));
    CHECK(!fs::exists(t / "other"));
}

void test_malformed_json() {
    TempDir t("malformed");
    const fs::path dir = t / "save";
    make_empty_save(dir);
    const std::string header = read_bytes(dir / kHeaderFile);
    const std::string snapshot = read_bytes(dir / kSnapshotFile);

    write_bytes(dir / kHeaderFile, "{\"format\":1,\n");
    CHECK_STARTS(SAVE_ERROR(load_save(dir)), "header.json: malformed JSON: ");
    write_bytes(dir / kHeaderFile, "[1]\n");
    CHECK_EQ(SAVE_ERROR(load_save(dir)), std::string("header.json: expected a JSON object"));
    write_bytes(dir / kHeaderFile, header);

    write_bytes(dir / kSnapshotFile, "not json\n");
    CHECK_STARTS(SAVE_ERROR(load_save(dir)), "snapshot.json: malformed JSON: ");
    write_bytes(dir / kSnapshotFile, "");
    CHECK_STARTS(SAVE_ERROR(load_save(dir)), "snapshot.json: malformed JSON: ");
    write_bytes(dir / kSnapshotFile, snapshot);

    write_bytes(dir / kLogFile,
                R"({"t":"player","text":"I knock."})" "\n"
                R"({"t":"player","text":"unterminated})" "\n");
    CHECK_STARTS(SAVE_ERROR(load_save(dir)), "log.jsonl line 2: malformed JSON: ");
    write_bytes(dir / kLogFile, "\n");
    CHECK_STARTS(SAVE_ERROR(load_save(dir)), "log.jsonl line 1: malformed JSON: ");
    write_bytes(dir / kLogFile, R"({"t":"player","text":"a"} {"t":"player","text":"b"})" "\n");
    CHECK_STARTS(SAVE_ERROR(load_save(dir)), "log.jsonl line 1: malformed JSON: ");
    write_bytes(dir / kLogFile, "");

    // A number too large for a double is refused like any other unreadable JSON.
    write_bytes(dir / kHeaderFile,
                R"({"format":1e400,"experience":"e","content_hash":"h","start_scene":"s"})" "\n");
    std::string message = SAVE_ERROR(load_save(dir));
    CHECK_STARTS(message, "header.json: malformed JSON: ");
    CHECK_CONTAINS(message, "1e400");
    write_bytes(dir / kHeaderFile, header);

    write_bytes(dir / kSnapshotFile,
                R"({"log_position":0,"rng":{"state":"0000000000000000","inc":"0000000000000000"},)"
                R"("entities":{"a.b":{"kind":"a","values":{"c":-1e999}}}})" "\n");
    message = SAVE_ERROR(load_save(dir));
    CHECK_STARTS(message, "snapshot.json: malformed JSON: ");
    CHECK_CONTAINS(message, "-1e999");
    write_bytes(dir / kSnapshotFile, snapshot);

    write_bytes(dir / kLogFile,
                R"({"t":"op","op":"set","entity":"a.b","value":"c","arg":1e400})" "\n");
    message = SAVE_ERROR(load_save(dir));
    CHECK_STARTS(message, "log.jsonl line 1: malformed JSON: ");
    CHECK_CONTAINS(message, "1e400");
    const std::string digits(400, '9');
    write_bytes(dir / kLogFile,
                R"({"t":"player","text":"I knock."})" "\n"
                R"({"t":"roll","count":)" + digits + R"(,"sides":10,"tag":"","dice":[]})" "\n");
    message = SAVE_ERROR(load_save(dir));
    CHECK_STARTS(message, "log.jsonl line 2: malformed JSON: ");
    CHECK_CONTAINS(message, digits);
}

void test_unknown_record_type() {
    TempDir t("unknown_record");
    const fs::path dir = t / "save";
    make_empty_save(dir);
    write_bytes(dir / kLogFile,
                R"({"t":"player","text":"I knock."})" "\n"
                R"({"t":"foo","text":"?"})" "\n");
    CHECK_EQ(SAVE_ERROR(load_save(dir)), std::string("log.jsonl line 2: unknown record type 'foo'"));
}

void test_wrongly_typed_fields() {
    TempDir t("wrong_fields");
    const fs::path dir = t / "save";
    make_empty_save(dir);
    const std::string header = read_bytes(dir / kHeaderFile);
    const std::string snapshot = read_bytes(dir / kSnapshotFile);

    struct Case {
        const char* file;
        const char* text;
        const char* message;
    };
    const Case cases[] = {
        // header.json
        {"header.json", R"({"format":1,"experience":3,"content_hash":"h","start_scene":"s"})",
         "header.json: field 'experience' must be a string"},
        {"header.json", R"({"format":1,"experience":"e","content_hash":"h"})",
         "header.json: field 'start_scene' is missing"},
        {"header.json", R"({"format":1,"experience":"e","content_hash":"h","start_scene":"s","x":0})",
         "header.json: unknown field 'x'"},
        // snapshot.json
        {"snapshot.json", R"({"log_position":-1,"rng":{"state":"0000000000000000","inc":"0000000000000000"},"entities":{}})",
         "snapshot.json: field 'log_position' must be a non-negative integer"},
        {"snapshot.json", R"({"log_position":0,"rng":{"state":"FFFFFFFFFFFFFFFF","inc":"0000000000000000"},"entities":{}})",
         "snapshot.json: field 'rng': field 'state' must be 16 lower-case hexadecimal digits"},
        {"snapshot.json", R"({"log_position":0,"rng":{"state":"0000000000000000","inc":"ff"},"entities":{}})",
         "snapshot.json: field 'rng': field 'inc' must be 16 lower-case hexadecimal digits"},
        {"snapshot.json", R"({"log_position":0,"rng":{"state":"0000000000000000","inc":255},"entities":{}})",
         "snapshot.json: field 'rng': field 'inc' must be a string"},
        {"snapshot.json", R"({"log_position":0,"rng":{"state":"0000000000000000","inc":"0000000000000000"},"entities":[]})",
         "snapshot.json: field 'entities' must be an object"},
        {"snapshot.json", R"({"log_position":0,"rng":{"state":"0000000000000000","inc":"0000000000000000"},"entities":{"a.b":{"values":{}}}})",
         "snapshot.json: entity 'a.b': field 'kind' is missing"},
        {"snapshot.json", R"({"log_position":0,"rng":{"state":"0000000000000000","inc":"0000000000000000"},"entities":{"a.b":{"kind":"a","values":{"c":null}}}})",
         "snapshot.json: entity 'a.b': value 'c': null is not a value"},
        {"snapshot.json", R"({"log_position":0,"rng":{"state":"0000000000000000","inc":"0000000000000000"},"entities":{"a.b":{"kind":"a","values":{"c":[1,[2]]}}}})",
         "snapshot.json: entity 'a.b': value 'c': a list cannot contain a list"},
        // log.jsonl
        {"log.jsonl", R"({"t":"roll","count":"3","sides":10,"tag":"","dice":[1,2,3]})",
         "log.jsonl line 1: field 'count' must be an integer"},
        {"log.jsonl", R"({"t":"roll","count":3,"sides":10000000000,"tag":"","dice":[1,2,3]})",
         "log.jsonl line 1: field 'sides' must be an integer"},
        {"log.jsonl", R"({"t":"roll","count":3,"sides":10,"tag":"","dice":[1,2.5,3]})",
         "log.jsonl line 1: field 'dice' must be an array of integers"},
        {"log.jsonl", R"({"t":"roll","count":3,"sides":10,"dice":[1,2,3]})",
         "log.jsonl line 1: field 'tag' is missing"},
        {"log.jsonl", R"({"t":"player","text":7})", "log.jsonl line 1: field 'text' must be a string"},
        {"log.jsonl", R"({"t":"player","text":"hi","mood":"glum"})", "log.jsonl line 1: unknown field 'mood'"},
        {"log.jsonl", R"({"t":5})", "log.jsonl line 1: field 't' must be a string"},
        {"log.jsonl", R"({"text":"hi"})", "log.jsonl line 1: field 't' is missing"},
        {"log.jsonl", R"(["t","op"])", "log.jsonl line 1: expected a JSON object"},
        {"log.jsonl", R"({"t":"op","op":"multiply","entity":"a.b","value":"c","arg":1})",
         "log.jsonl line 1: unknown operation 'multiply'"},
        {"log.jsonl", R"({"t":"op","op":"set","entity":"a.b","value":"c"})",
         "log.jsonl line 1: field 'arg' is missing"},
        {"log.jsonl", R"({"t":"op","op":"set","entity":"a.b","value":"c","arg":[[1]]})",
         "log.jsonl line 1: field 'arg': a list cannot contain a list"},
        {"log.jsonl", R"({"t":"op","op":"set","entity":"a.b","value":"c","arg":null})",
         "log.jsonl line 1: field 'arg': null is not a value"},
        {"log.jsonl", R"({"t":"op","op":"set","entity":"a.b","value":"c","arg":1.5})",
         "log.jsonl line 1: field 'arg': 1.5 is not a value"},
        {"log.jsonl", R"({"t":"op","op":"set","entity":"a.b","value":"c","arg":{"ref":"x","id":"y"}})",
         "log.jsonl line 1: field 'arg': an object value must be {\"ref\": \"<entity ID>\"}"},
        {"log.jsonl", R"({"t":"op","op":"set","entity":"a.b","value":"c","arg":{"ref":1}})",
         "log.jsonl line 1: field 'arg': an object value must be {\"ref\": \"<entity ID>\"}"},
        {"log.jsonl", R"({"t":"op","op":"set","entity":"a.b","value":"c","arg":9223372036854775808})",
         "log.jsonl line 1: field 'arg': the integer 9223372036854775808 does not fit in 64 bits"},
    };
    for (const Case& c : cases) {
        write_bytes(dir / kHeaderFile, header);
        write_bytes(dir / kSnapshotFile, snapshot);
        write_bytes(dir / kLogFile, "");
        write_bytes(dir / c.file, std::string(c.text) + "\n");
        CHECK_STARTS(SAVE_ERROR(load_save(dir)), c.message);
    }
}

void test_missing_files() {
    TempDir t("missing");
    const fs::path dir = t / "save";
    CHECK_STARTS(SAVE_ERROR(load_save(dir)), "header.json: cannot read ");
    const fs::path names[] = {kHeaderFile, kSnapshotFile, kLogFile};
    for (const fs::path& name : names) {
        fs::remove_all(dir);
        make_empty_save(dir);
        fs::remove(dir / name);
        CHECK_STARTS(SAVE_ERROR(load_save(dir)), name.generic_string() + ": cannot read ");
    }
}

void test_log_position_past_end() {
    TempDir t("past_end");
    const fs::path dir = t / "save";
    make_empty_save(dir);
    write_bytes(dir / kSnapshotFile,
                R"({"log_position":3,"rng":{"state":"0000000000000000","inc":"0000000000000000"},"entities":{}})"
                "\n");
    write_bytes(dir / kLogFile, R"({"t":"player","text":"I knock."})" "\n" R"({"t":"player")");
    CHECK_EQ(SAVE_ERROR(load_save(dir)),
             std::string("snapshot.json: log_position 3 is past the end of log.jsonl, which has 1 "
                         "complete lines"));
}

// The summary of the story so far, and the tokens of one call, byte for byte.
void test_summary_usage_bytes() {
    TempDir t("summary_usage_bytes");
    const fs::path dir = t / "save";
    const std::vector<LogRecord> records = {
        summary(3, "Wren reached the gate and showed Marcus the Prince's seal."),
        usage(false, 5120, 312),
        usage(true, 4800, 140),
        summary(1, ""),
    };
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        for (const auto& r : records) w.append(r);
    }
    const std::string expected =
        R"({"t":"summary","folded":3,"text":"Wren reached the gate and showed Marcus the Prince's seal."})" "\n"
        R"({"t":"usage","call":"turn","input":5120,"output":312})" "\n"
        R"({"t":"usage","call":"summary","input":4800,"output":140})" "\n"
        R"({"t":"summary","folded":1,"text":""})" "\n";
    CHECK_EQ(read_bytes(dir / kLogFile), expected);
    CHECK(load_save(dir).records == records);
}

void test_large_token_counts() {
    TempDir t("large_tokens");
    const fs::path dir = t / "save";
    const std::int64_t past_int = std::int64_t{1} << 31;
    const std::int64_t most = std::numeric_limits<std::int64_t>::max();
    const std::vector<LogRecord> records = {
        usage(false, past_int, past_int + 1),
        usage(true, most, 0),
        usage(false, 0, most),
    };
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        for (const auto& r : records) w.append(r);
    }
    const std::string expected =
        R"({"t":"usage","call":"turn","input":2147483648,"output":2147483649})" "\n"
        R"({"t":"usage","call":"summary","input":9223372036854775807,"output":0})" "\n"
        R"({"t":"usage","call":"turn","input":0,"output":9223372036854775807})" "\n";
    CHECK_EQ(read_bytes(dir / kLogFile), expected);
    const LoadedSave loaded = load_save(dir);
    CHECK(loaded.records == records);
    CHECK_EQ(loaded.records.at(0).input_tokens, past_int);
    CHECK_EQ(loaded.records.at(2).output_tokens, most);
}

// A field that belongs to another record type is not written, and reads back as zero or empty.
void test_other_types_fields_not_written() {
    TempDir t("other_fields");
    const fs::path dir = t / "save";
    LogRecord s = summary(2, "Wren waits.");
    s.op = Op{OpType::Adjust, "character.marcus", "attitude", integer(1)};
    s.count = 3;
    s.sides = 10;
    s.tag = "hunger";
    s.dice = {8, 3, 1};
    s.summary_call = true;
    s.input_tokens = 5120;
    s.output_tokens = 312;
    LogRecord u = usage(true, 4800, 140);
    u.text = "The summary.";
    u.folded = 3;
    u.count = 1;
    LogRecord p = player("I wait.");
    p.folded = 4;
    p.summary_call = true;
    p.input_tokens = 100;
    p.output_tokens = 200;
    LogRecord o = op(OpType::Set, "character.marcus", "attitude", integer(1));
    o.text = "not written";
    o.folded = 1;
    o.input_tokens = 7;
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        w.append(s);
        w.append(u);
        w.append(p);
        w.append(o);
    }
    const std::string expected =
        R"({"t":"summary","folded":2,"text":"Wren waits."})" "\n"
        R"({"t":"usage","call":"summary","input":4800,"output":140})" "\n"
        R"({"t":"player","text":"I wait."})" "\n"
        R"({"t":"op","op":"set","entity":"character.marcus","value":"attitude","arg":1})" "\n";
    CHECK_EQ(read_bytes(dir / kLogFile), expected);
    CHECK(load_save(dir).records ==
          (std::vector<LogRecord>{summary(2, "Wren waits."), usage(true, 4800, 140), player("I wait."),
                                  op(OpType::Set, "character.marcus", "attitude", integer(1))}));
}

// Reading a summary or usage line is as strict as reading any other record.
void test_summary_usage_refusals() {
    TempDir t("summary_usage_refusals");
    const fs::path dir = t / "save";
    make_empty_save(dir);
    // A good line comes first, so each message names line 2.
    const std::string good = R"({"t":"usage","call":"summary","input":4800,"output":140})" "\n";

    struct Case {
        const char* line;
        const char* message;
    };
    const Case cases[] = {
        // The refusals particular to these records.
        {R"({"t":"summary","folded":0,"text":"Wren waits."})", "'folded' must be at least 1"},
        {R"({"t":"summary","folded":-2,"text":"Wren waits."})", "'folded' must be at least 1"},
        {R"({"t":"summary","folded":-10000000000,"text":"Wren waits."})", "'folded' must be at least 1"},
        {R"({"t":"summary","folded":-9223372036854775808,"text":"Wren waits."})",
         "'folded' must be at least 1"},
        {R"({"t":"usage","call":"turn","input":-1,"output":312})", "'input' must not be negative"},
        {R"({"t":"usage","call":"turn","input":5120,"output":-312})", "'output' must not be negative"},
        {R"({"t":"usage","call":"turn","input":-9223372036854775808,"output":0})",
         "'input' must not be negative"},
        {R"({"t":"usage","call":"reply","input":5120,"output":312})", "unknown call 'reply'"},
        {R"({"t":"usage","call":"Turn","input":5120,"output":312})", "unknown call 'Turn'"},
        {R"({"t":"usage","call":"","input":5120,"output":312})", "unknown call ''"},
        // An unknown field in each, including one that belongs to another record type.
        {R"({"t":"summary","folded":3,"text":"Wren waits.","turns":4})", "unknown field 'turns'"},
        {R"({"t":"summary","folded":3,"text":"Wren waits.","call":"summary"})", "unknown field 'call'"},
        {R"({"t":"usage","call":"turn","input":5120,"output":312,"cached":4096})", "unknown field 'cached'"},
        {R"({"t":"usage","call":"turn","input":5120,"output":312,"text":""})", "unknown field 'text'"},
        // Every field is required.
        {R"({"t":"summary","text":"Wren waits."})", "field 'folded' is missing"},
        {R"({"t":"summary","folded":3})", "field 'text' is missing"},
        {R"({"t":"usage","input":5120,"output":312})", "field 'call' is missing"},
        {R"({"t":"usage","call":"turn","output":312})", "field 'input' is missing"},
        {R"({"t":"usage","call":"turn","input":5120})", "field 'output' is missing"},
        // And has the right type.
        {R"({"t":"summary","folded":"3","text":"Wren waits."})", "field 'folded' must be an integer"},
        {R"({"t":"summary","folded":1.5,"text":"Wren waits."})", "field 'folded' must be an integer"},
        {R"({"t":"summary","folded":10000000000,"text":"Wren waits."})", "field 'folded' must be an integer"},
        {R"({"t":"summary","folded":3,"text":null})", "field 'text' must be a string"},
        {R"({"t":"usage","call":true,"input":5120,"output":312})", "field 'call' must be a string"},
        {R"({"t":"usage","call":"turn","input":"5120","output":312})", "field 'input' must be an integer"},
        {R"({"t":"usage","call":"turn","input":5120.0,"output":312})", "field 'input' must be an integer"},
        {R"({"t":"usage","call":"turn","input":5120,"output":[312]})", "field 'output' must be an integer"},
        {R"({"t":"usage","call":"turn","input":9223372036854775808,"output":312})",
         "field 'input' must be an integer"},
        {R"({"t":"usage","call":"turn","input":5120,"output":18446744073709551615})",
         "field 'output' must be an integer"},
    };
    for (const Case& c : cases) {
        write_bytes(dir / kLogFile, good + c.line + "\n");
        CHECK_EQ(SAVE_ERROR(load_save(dir)), "log.jsonl line 2: " + std::string(c.message));
    }

    // The good line alone loads.
    write_bytes(dir / kLogFile, good);
    CHECK(load_save(dir).records == std::vector<LogRecord>{usage(true, 4800, 140)});
}

}  // namespace

int main() {
    run("round_trip", test_round_trip);
    run("header_bytes", test_header_bytes);
    run("log_bytes", test_log_bytes);
    run("snapshot_bytes", test_snapshot_bytes);
    run("64bit_words", test_64bit_words);
    run("text_round_trip", test_text_round_trip);
    run("crlf_accepted", test_crlf_accepted);
    run("wrong_format", test_wrong_format);
    run("malformed_json", test_malformed_json);
    run("unknown_record_type", test_unknown_record_type);
    run("wrongly_typed_fields", test_wrongly_typed_fields);
    run("missing_files", test_missing_files);
    run("log_position_past_end", test_log_position_past_end);
    run("summary_usage_bytes", test_summary_usage_bytes);
    run("large_token_counts", test_large_token_counts);
    run("other_types_fields_not_written", test_other_types_fields_not_written);
    run("summary_usage_refusals", test_summary_usage_refusals);
    return test_result();
}
