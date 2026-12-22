// Save format 4 (BRIEF-S7-04, design section 9): each action with its arguments and its result, a
// call's tokens by kind and the model that answered, a turn put back, and a save carried over. Each
// is written as its exact line and read back equal; the writer and the reader refuse what they must
// in their exact words; and load_save refuses a put-back line whose first line is not before it.
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "support.hpp"

using namespace engine;
using namespace save_test;

namespace {

const fs::path kLogFile = "log.jsonl";

const std::string kPlayerLine = R"({"t":"player","turn":1,"player":"character.wren","text":"I knock."})" "\n";

struct Written {
    LogRecord record;
    std::string line;
};

// The lines of the brief's first choice, then the edges of each.
std::vector<Written> new_lines() {
    return {
        {action("action.check", R"({"difficulty":2,"pool":["attribute.charisma"]})", R"({"passed":true})"),
         R"({"t":"action","name":"action.check","args":{"difficulty":2,"pool":["attribute.charisma"]},"result":{"passed":true}})"},
        {failed_action("action.check", R"({"difficulty":2})", "the script failed: no pool"),
         R"({"t":"action","name":"action.check","args":{"difficulty":2},"error":"the script failed: no pool"})"},
        {by_kind(usage(false, 8690, 430), "claude-opus-5-6", 0, 6480),
         R"({"t":"usage","call":"turn","model":"claude-opus-5-6","input":8690,"cached":0,"written":6480,"output":430})"},
        {put_back(5, 0, "timed out"), R"({"t":"put_back","turn":5,"from":0,"reason":"timed out"})"},
        {carried(3, "4e000df1ad60445e"), R"({"t":"carried","format":3,"content_hash":"4e000df1ad60445e"})"},

        // A script that returned nothing, and one that returned a list; no arguments.
        {action("action.dusk", "{}", "null"), R"({"t":"action","name":"action.dusk","args":{},"result":null})"},
        {action("action.rouse", "{}", R"([1,"two",[3.5],{"b":1,"a":2}])"),
         R"({"t":"action","name":"action.rouse","args":{},"result":[1,"two",[3.5],{"b":1,"a":2}]})"},
        {action("action.name", R"({"who":"Café"})", R"("done")"),
         R"({"t":"action","name":"action.name","args":{"who":"Café"},"result":"done"})"},
        // Keys stay in the order the text gives them, at every depth.
        {action("action.order", R"({"z":1,"a":{"y":2,"b":3}})", R"({"won":true,"dice":[9,2],"by":1})"),
         R"({"t":"action","name":"action.order","args":{"z":1,"a":{"y":2,"b":3}},"result":{"won":true,"dice":[9,2],"by":1}})"},
        // No model named, as by a scripted reply; every token of the input cached or written; the
        // narrator's and the summary's calls.
        {by_kind(usage(false, 0, 0), "", 0, 0),
         R"({"t":"usage","call":"turn","model":"","input":0,"cached":0,"written":0,"output":0})"},
        {by_kind(narrator_usage(900, 210), "claude-opus-5-6", 600, 300),
         R"({"t":"usage","call":"narrator","model":"claude-opus-5-6","input":900,"cached":600,"written":300,"output":210})"},
        {by_kind(usage(true, std::numeric_limits<std::int64_t>::max(), 1), "m", std::numeric_limits<std::int64_t>::max(), 0),
         R"({"t":"usage","call":"summary","model":"m","input":9223372036854775807,"cached":9223372036854775807,"written":0,"output":1})"},
        // None of the three kinds, as in every usage line of format 3.
        {usage(false, 5120, 312), R"({"t":"usage","call":"turn","input":5120,"output":312})"},
        {narrator_usage(900, 210), R"({"t":"usage","call":"narrator","input":900,"output":210})"},
    };
}

// A new save records format 4.
void header_says_four() {
    TempDir t("header");
    const fs::path dir = t / "save";
    { SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{}); }
    CHECK_EQ(kSaveFormat, 4);
    CHECK_EQ(read_bytes(dir / "header.json"),
             std::string(R"({"format":4,"experience":"V5 Sample","content_hash":"0123456789abcdef",)"
                         R"("start_scene":"scene.elysium_gate"})"
                         "\n"));
    CHECK_EQ(load_save(dir).header.format, 4);
}

// Each new line is written as its exact text, read back equal, and written the same again.
void written_and_read_back() {
    TempDir t("written");
    const fs::path dir = t / "save";
    std::vector<LogRecord> records = {player("I knock.", "character.wren", 1)};
    std::string log = kPlayerLine;
    for (const Written& w : new_lines()) {
        records.push_back(w.record);
        log += w.line + "\n";
    }
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        for (const LogRecord& r : records) w.append(r);
    }
    CHECK_EQ(read_bytes(dir / kLogFile), log);
    const LoadedSave loaded = load_save(dir);
    CHECK_EQ(loaded.records.size(), records.size());
    for (std::size_t i = 0; i < loaded.records.size() && i < records.size(); ++i) {
        if (loaded.records[i] == records[i]) continue;
        std::cerr << "line " << i + 1 << ":\n";
        CHECK(loaded.records[i] == records[i]);
    }

    const fs::path again = t / "again";
    {
        SaveWriter w = SaveWriter::create(again, sample_header(), Snapshot{});
        for (const LogRecord& r : loaded.records) w.append(r);
    }
    CHECK_EQ(read_bytes(again / kLogFile), log);

    // A usage line with none of the three kinds says that they are not known.
    const LogRecord& unknown = loaded.records.at(loaded.records.size() - 2);
    CHECK(!unknown.by_kind);
    CHECK_EQ(unknown.model, std::string());
    const LogRecord& known = loaded.records.at(3);
    CHECK(known.by_kind);
    CHECK_EQ(known.input_tokens, std::int64_t{8690});
    CHECK_EQ(known.written_tokens, std::int64_t{6480});
}

// JSON with spaces and line ends in it is written on one line; what does not belong to a record is
// left out of its line.
void written_on_one_line() {
    TempDir t("one_line");
    const fs::path dir = t / "save";
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        w.append(action("action.check", "{ \"pool\": [ 1,\n 2 ],\r\n \"b\": \"a\\nb\" }\n", " null "));
        LogRecord failed = failed_action("action.check", "{}", "no pool");
        failed.result_json = "not JSON, and not looked at";
        w.append(failed);
        LogRecord plain = usage(false, 10, 2);
        plain.model = "not known to be right";
        plain.cached_tokens = 99;
        w.append(plain);
    }
    CHECK_EQ(read_bytes(dir / kLogFile),
             std::string(R"({"t":"action","name":"action.check","args":{"pool":[1,2],"b":"a\nb"},"result":null})" "\n"
                         R"({"t":"action","name":"action.check","args":{},"error":"no pool"})" "\n"
                         R"({"t":"usage","call":"turn","input":10,"output":2})" "\n"));
}

// What the writer refuses, and that it writes nothing then.
void refused_when_written() {
    TempDir t("refused_written");
    const fs::path dir = t / "save";
    SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
    w.append(player("I knock.", "character.wren", 1));
    constexpr std::int64_t kMost = std::numeric_limits<std::int64_t>::max();
    const std::vector<Written> cases = {
        {action("", "{}", "null"), "'name' must not be empty"},
        {action("action.check", "[]", "null"), "'args' must be an object"},
        {action("action.check", "null", "null"), "'args' must be an object"},
        {by_kind(usage(false, 10, 2), "m", -1, 0), "'cached' must not be negative"},
        {by_kind(usage(false, 10, 2), "m", 0, -1), "'written' must not be negative"},
        {by_kind(usage(false, 10, 2), "m", 6, 5), "'cached' and 'written' together must not be more than 'input'"},
        {by_kind(usage(false, 10, 2), "m", 11, 0), "'cached' and 'written' together must not be more than 'input'"},
        {by_kind(usage(false, kMost, 2), "m", kMost, kMost),
         "'cached' and 'written' together must not be more than 'input'"},
        {put_back(0, 0, "timed out"), "'turn' must be at least 1"},
        {put_back(1, 0, ""), "'reason' must not be empty"},
        {carried(0, "4e000df1ad60445e"), "'format' must be at least 1"},
    };
    for (const Written& c : cases) {
        CHECK_EQ(SAVE_ERROR(w.append(c.record)), "log.jsonl: cannot write: " + c.line);
        CHECK(SAVE_PROBLEM(w.append(c.record)) == SaveProblem::Other);
    }
    CHECK_STARTS(SAVE_ERROR(w.append(action("action.check", "", "null"))), "log.jsonl: cannot write: 'args' is not JSON: ");
    CHECK_STARTS(SAVE_ERROR(w.append(action("action.check", "{}", ""))), "log.jsonl: cannot write: 'result' is not JSON: ");
    CHECK_STARTS(SAVE_ERROR(w.append(action("action.check", "{}", "{} {}"))),
                 "log.jsonl: cannot write: 'result' is not JSON: ");
    CHECK_EQ(read_bytes(dir / kLogFile), kPlayerLine);
    CHECK_EQ(w.log_lines(), std::size_t{1});
}

// What the reader refuses, with the line's number. A good line comes first, so each names line 2.
void refused_when_read() {
    TempDir t("refused_read");
    const fs::path dir = t / "save";
    { SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{}); }
    struct Case {
        const char* line;
        const char* message;
    };
    const Case cases[] = {
        // An action.
        {R"({"t":"action","args":{},"result":null})", "field 'name' is missing"},
        {R"({"t":"action","name":3,"args":{},"result":null})", "field 'name' must be a string"},
        {R"({"t":"action","name":"","args":{},"result":null})", "'name' must not be empty"},
        {R"({"t":"action","name":"action.check","result":null})", "field 'args' is missing"},
        {R"({"t":"action","name":"action.check","args":[],"result":null})", "field 'args' must be an object"},
        {R"({"t":"action","name":"action.check","args":"{}","result":null})", "field 'args' must be an object"},
        {R"({"t":"action","name":"action.check","args":{}})", "field 'result' is missing"},
        {R"({"t":"action","name":"action.check","args":{},"result":null,"error":"no pool"})",
         "an action has 'result' or 'error', not both"},
        {R"({"t":"action","name":"action.check","args":{},"error":""})", "'error' must not be empty"},
        {R"({"t":"action","name":"action.check","args":{},"error":null})", "field 'error' must be a string"},
        {R"({"t":"action","name":"action.check","args":{},"result":null,"turn":1})", "unknown field 'turn'"},
        // A usage line with some of the three kinds.
        {R"({"t":"usage","call":"turn","model":"m","input":10,"output":2})", "field 'cached' is missing"},
        {R"({"t":"usage","call":"turn","model":"m","input":10,"cached":1,"output":2})", "field 'written' is missing"},
        {R"({"t":"usage","call":"turn","input":10,"cached":1,"written":1,"output":2})", "field 'model' is missing"},
        {R"({"t":"usage","call":"turn","input":10,"written":1,"output":2})", "field 'model' is missing"},
        {R"({"t":"usage","call":"turn","model":null,"input":10,"cached":1,"written":1,"output":2})",
         "field 'model' must be a string"},
        {R"({"t":"usage","call":"turn","model":"m","input":10,"cached":-1,"written":1,"output":2})",
         "'cached' must not be negative"},
        {R"({"t":"usage","call":"turn","model":"m","input":10,"cached":1,"written":1.5,"output":2})",
         "field 'written' must be an integer"},
        {R"({"t":"usage","call":"turn","model":"m","input":10,"cached":6,"written":5,"output":2})",
         "'cached' and 'written' together must not be more than 'input'"},
        {R"({"t":"usage","call":"turn","model":"m","input":9223372036854775807,"cached":9223372036854775807,"written":9223372036854775807,"output":2})",
         "'cached' and 'written' together must not be more than 'input'"},
        // A turn put back.
        {R"({"t":"put_back","from":0,"reason":"timed out"})", "field 'turn' is missing"},
        {R"({"t":"put_back","turn":0,"from":0,"reason":"timed out"})", "'turn' must be at least 1"},
        {R"({"t":"put_back","turn":1,"reason":"timed out"})", "field 'from' is missing"},
        {R"({"t":"put_back","turn":1,"from":-1,"reason":"timed out"})", "field 'from' must be a non-negative integer"},
        {R"({"t":"put_back","turn":1,"from":0})", "field 'reason' is missing"},
        {R"({"t":"put_back","turn":1,"from":0,"reason":""})", "'reason' must not be empty"},
        {R"({"t":"put_back","turn":1,"from":0,"reason":"timed out","text":""})", "unknown field 'text'"},
        // A save carried over.
        {R"({"t":"carried","content_hash":"4e000df1ad60445e"})", "field 'format' is missing"},
        {R"({"t":"carried","format":0,"content_hash":"4e000df1ad60445e"})", "'format' must be at least 1"},
        {R"({"t":"carried","format":"3","content_hash":"4e000df1ad60445e"})", "field 'format' must be an integer"},
        {R"({"t":"carried","format":3})", "field 'content_hash' is missing"},
        {R"({"t":"carried","format":3,"content_hash":17})", "field 'content_hash' must be a string"},
        {R"({"t":"carried","format":3,"content_hash":"4e000df1ad60445e","from":0})", "unknown field 'from'"},
    };
    for (const Case& c : cases) {
        write_bytes(dir / kLogFile, kPlayerLine + c.line + "\n");
        CHECK_EQ(SAVE_ERROR(load_save(dir)), "log.jsonl line 2: " + std::string(c.message));
        CHECK(SAVE_PROBLEM(load_save(dir)) == SaveProblem::Unreadable);
    }
    write_bytes(dir / kLogFile, kPlayerLine);
    CHECK_EQ(load_save(dir).records.size(), std::size_t{1});
}

// The first line put back (line from + 1, counted from 1) must come before the put-back line.
void put_back_not_before_refused() {
    TempDir t("put_back");
    const fs::path dir = t / "save";
    { SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{}); }
    const auto log_with = [&](const char* from) {
        write_bytes(dir / kLogFile, kPlayerLine + kPlayerLine + R"({"t":"put_back","turn":1,"from":)" + from +
                                        R"(,"reason":"timed out"})" "\n");
    };
    log_with("2");
    CHECK_EQ(SAVE_ERROR(load_save(dir)),
             std::string("log.jsonl line 3: the lines put back start at line 3, which is not before this one"));
    CHECK(SAVE_PROBLEM(load_save(dir)) == SaveProblem::Unreadable);
    log_with("7");
    CHECK_EQ(SAVE_ERROR(load_save(dir)),
             std::string("log.jsonl line 3: the lines put back start at line 8, which is not before this one"));
    log_with("1");
    CHECK_EQ(load_save(dir).records.at(2).from, std::size_t{1});
}

}  // namespace

int main() {
    run("header_says_four", header_says_four);
    run("written_and_read_back", written_and_read_back);
    run("written_on_one_line", written_on_one_line);
    run("refused_when_written", refused_when_written);
    run("refused_when_read", refused_when_read);
    run("put_back_not_before_refused", put_back_not_before_refused);
    return test_result();
}
