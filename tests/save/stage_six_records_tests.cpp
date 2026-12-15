// Stage six's records in the operation log (BRIEF-S6-09, design section 9): a turn's brief and the
// thinker's own text, the narrator's call on a usage line, a narration flag, a session's opening and
// closing turns, a correction, and a line marking a turn as replaced by a rewrite. Each is written as
// its exact line and read back equal; the writer and the reader refuse what they must in their exact
// words; load_save refuses a replaced line whose first replaced line is not before it; and a save
// holding every new line between ordinary ones loads, with the records in order.
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

#include "support.hpp"

using namespace engine;
using namespace save_test;

namespace {

const fs::path kLogFile = "log.jsonl";

// The log's last complete line, without its '\n'.
std::string last_line(const fs::path& dir) {
    std::string log = read_bytes(dir / kLogFile);
    if (log.empty() || log.back() != '\n') return "";
    log.pop_back();
    const std::size_t start = log.rfind('\n');
    return start == std::string::npos ? log : log.substr(start + 1);
}

struct Written {
    LogRecord record;
    std::string line;
};

// Every new line of choice 2, with the record that writes it.
const std::vector<Written>& every_new_line() {
    static const std::vector<Written> lines = {
        {brief("## What happens\nMarcus lets Wren through.\n\n## Engine\nThe check succeeded.",
               "Wren's line is a plea.\n\nI call the check, then hand over."),
         R"({"t":"brief","text":"## What happens\nMarcus lets Wren through.\n\n## Engine\nThe check succeeded.","thinker":"Wren's line is a plea.\n\nI call the check, then hand over."})"},
        {brief("", ""), R"({"t":"brief","text":"","thinker":""})"},
        {narrator_usage(3120, 410), R"({"t":"usage","call":"narrator","input":3120,"output":410})"},
        {flag(4, "possible_leak", {"Prince", "debt"}),
         R"({"t":"flag","turn":4,"kind":"possible_leak","words":["Prince","debt"]})"},
        {flag(5, "unrecorded", {"Ilse"}), R"({"t":"flag","turn":5,"kind":"unrecorded","words":["Ilse"]})"},
        {opening(1), R"({"t":"opening","turn":1})"},
        {closing(12), R"({"t":"closing","turn":12})"},
        {correction(3, "character.wren", "The difficulty was 4, not 2.", false),
         R"({"t":"correction","turn":3,"by":"character.wren","note":"The difficulty was 4, not 2.","rewrite":false})"},
        {correction(6, "character.ash", "Marcus never met Ash.", true),
         R"({"t":"correction","turn":6,"by":"character.ash","note":"Marcus never met Ash.","rewrite":true})"},
        {replaced(6, 0), R"({"t":"replaced","turn":6,"from":0})"},
    };
    return lines;
}

// Each record of choice 2 is written as its exact line, and read back equal.
void written_and_read_back() {
    TempDir t("written");
    const fs::path dir = t / "save";
    std::string expected;
    std::vector<LogRecord> records;
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        // A player line first, so that the replaced line's first replaced line (line 1) is before it.
        w.append(player("I knock.", "character.wren", 1));
        expected += R"({"t":"player","turn":1,"player":"character.wren","text":"I knock."})" "\n";
        records.push_back(player("I knock.", "character.wren", 1));
        for (const Written& line : every_new_line()) {
            w.append(line.record);
            expected += line.line + "\n";
            records.push_back(line.record);
            CHECK_EQ(last_line(dir), line.line);  // flushed before append returns
        }
        CHECK_EQ(w.log_lines(), records.size());
    }
    CHECK_EQ(read_bytes(dir / kLogFile), expected);
    const LoadedSave loaded = load_save(dir);
    CHECK(loaded.records == records);

    // Read wherever the fields stand in the line.
    write_bytes(dir / kLogFile,
                R"({"words":["Prince"],"kind":"possible_leak","turn":2,"t":"flag"})" "\n"
                R"({"rewrite":true,"note":"Wrong scene.","by":"character.ash","turn":1,"t":"correction"})" "\n"
                R"({"from":1,"turn":2,"t":"replaced"})" "\n"
                R"({"thinker":"Thought.","text":"Brief.","t":"brief"})" "\n"
                R"({"output":2,"input":1,"call":"narrator","t":"usage"})" "\n");
    CHECK(load_save(dir).records ==
          (std::vector<LogRecord>{flag(2, "possible_leak", {"Prince"}),
                                  correction(1, "character.ash", "Wrong scene.", true), replaced(2, 1),
                                  brief("Brief.", "Thought."), narrator_usage(1, 2)}));
}

// The usage line's other two calls are written as before: a narrator's call is the only one that
// writes "narrator".
void usage_calls() {
    TempDir t("usage_calls");
    const fs::path dir = t / "save";
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        w.append(usage(false, 10, 20));
        w.append(usage(true, 30, 40));
        w.append(narrator_usage(50, 60));
    }
    CHECK_EQ(read_bytes(dir / kLogFile),
             std::string(R"({"t":"usage","call":"turn","input":10,"output":20})" "\n"
                         R"({"t":"usage","call":"summary","input":30,"output":40})" "\n"
                         R"({"t":"usage","call":"narrator","input":50,"output":60})" "\n"));
    const LoadedSave loaded = load_save(dir);
    CHECK(loaded.records ==
          (std::vector<LogRecord>{usage(false, 10, 20), usage(true, 30, 40), narrator_usage(50, 60)}));
    CHECK(!loaded.records.at(0).narrator_call);
    CHECK(!loaded.records.at(1).narrator_call);
    CHECK(loaded.records.at(2).narrator_call);
    CHECK(!loaded.records.at(2).summary_call);
}

// No record writes another's fields: the new members leave every existing line as it was, and the
// new records write only their own.
void other_fields_not_written() {
    TempDir t("other_fields");
    const fs::path dir = t / "save";
    const auto with_new_members = [](LogRecord r) {
        r.thinker = "not written";
        r.flag_kind = "possible_leak";
        r.words = {"not", "written"};
        r.by = "character.ash";
        r.note = "not written";
        r.rewrite = true;
        r.from = 7;
        return r;
    };
    LogRecord b = brief("Brief.", "Thought.");
    b.turn = 3;
    b.player = "character.wren";
    b.words = {"Prince"};
    b.note = "not written";
    LogRecord f = flag(2, "unrecorded", {"Ilse"});
    f.text = "not written";
    f.by = "character.wren";
    f.from = 4;
    LogRecord o = opening(1);
    o.text = "not written";
    o.player = "character.wren";
    o.rewrite = true;
    LogRecord c = correction(2, "character.wren", "Wrong.", false);
    c.text = "not written";
    c.player = "character.ash";
    c.from = 1;
    c.words = {"Prince"};
    LogRecord r = replaced(2, 1);
    r.text = "not written";
    r.by = "character.wren";
    r.note = "not written";
    r.folded = 3;
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        w.append(with_new_members(player("I knock.", "character.wren", 1)));
        w.append(with_new_members(op(OpType::Set, "character.marcus", "attitude", integer(1))));
        w.append(with_new_members(roll(2, 10, "hunger", {3, 9})));
        w.append(with_new_members(narration("Rain.")));
        w.append(with_new_members(whisper("Marcus is afraid.", "character.ash")));
        w.append(with_new_members(summary(1, "Wren knocked.")));
        w.append(with_new_members(usage(true, 4800, 140)));
        w.append(b);
        w.append(f);
        w.append(o);
        w.append(c);
        w.append(r);
    }
    CHECK_EQ(read_bytes(dir / kLogFile),
             std::string(R"({"t":"player","turn":1,"player":"character.wren","text":"I knock."})" "\n"
                         R"({"t":"op","op":"set","entity":"character.marcus","value":"attitude","arg":1})" "\n"
                         R"({"t":"roll","count":2,"sides":10,"tag":"hunger","dice":[3,9]})" "\n"
                         R"({"t":"narration","text":"Rain."})" "\n"
                         R"({"t":"whisper","player":"character.ash","text":"Marcus is afraid."})" "\n"
                         R"({"t":"summary","folded":1,"text":"Wren knocked."})" "\n"
                         R"({"t":"usage","call":"summary","input":4800,"output":140})" "\n"
                         R"({"t":"brief","text":"Brief.","thinker":"Thought."})" "\n"
                         R"({"t":"flag","turn":2,"kind":"unrecorded","words":["Ilse"]})" "\n"
                         R"({"t":"opening","turn":1})" "\n"
                         R"({"t":"correction","turn":2,"by":"character.wren","note":"Wrong.","rewrite":false})" "\n"
                         R"({"t":"replaced","turn":2,"from":1})" "\n"));
}

// What the writer refuses (choice 3), with FormatError's usual prefix; the log is left as it was, and
// the writer goes on.
void refused_when_written() {
    TempDir t("refused_written");
    const fs::path dir = t / "save";
    SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
    w.append(player("I knock.", "character.wren", 1));
    const std::string log = read_bytes(dir / kLogFile);

    struct Case {
        LogRecord record;
        const char* message;
    };
    std::vector<Case> cases;
    for (int turn : {0, -1, std::numeric_limits<int>::min()}) {
        cases.push_back({flag(turn, "possible_leak", {"Prince"}), "'turn' must be at least 1"});
        cases.push_back({opening(turn), "'turn' must be at least 1"});
        cases.push_back({closing(turn), "'turn' must be at least 1"});
        cases.push_back({correction(turn, "character.wren", "Wrong.", false), "'turn' must be at least 1"});
        cases.push_back({replaced(turn, 0), "'turn' must be at least 1"});
    }
    cases.push_back({flag(1, "leak", {"Prince"}), "unknown flag kind 'leak'"});
    cases.push_back({flag(1, "", {"Prince"}), "unknown flag kind ''"});
    cases.push_back({flag(1, "Possible_leak", {"Prince"}), "unknown flag kind 'Possible_leak'"});
    cases.push_back({flag(1, "unrecorded", {}), "'words' must hold at least one word"});
    cases.push_back({flag(1, "possible_leak", {""}), "'words' must not hold an empty word"});
    cases.push_back({flag(1, "possible_leak", {"Prince", ""}), "'words' must not hold an empty word"});
    cases.push_back({correction(1, "", "Wrong.", false), "'by' must not be empty"});
    cases.push_back({correction(1, "character.wren", "", true), "'note' must not be empty"});
    LogRecord both = usage(true, 10, 20);
    both.narrator_call = true;
    cases.push_back({both, "a usage line is for one call: 'summary_call' and 'narrator_call' are both set"});
    // The order of the checks is the order of the fields.
    cases.push_back({flag(0, "leak", {}), "'turn' must be at least 1"});
    cases.push_back({flag(1, "leak", {}), "unknown flag kind 'leak'"});
    cases.push_back({correction(0, "", "", false), "'turn' must be at least 1"});
    cases.push_back({correction(1, "", "", false), "'by' must not be empty"});
    LogRecord both_negative = both;
    both_negative.input_tokens = -1;
    cases.push_back({both_negative, "a usage line is for one call: 'summary_call' and 'narrator_call' are both set"});
    LogRecord narrator_negative = narrator_usage(-1, 20);
    cases.push_back({narrator_negative, "'input' must not be negative"});

    for (const Case& c : cases) {
        CHECK_EQ(SAVE_ERROR(w.append(c.record)), "log.jsonl: cannot write: " + std::string(c.message));
        CHECK_EQ(read_bytes(dir / kLogFile), log);
        CHECK_EQ(w.log_lines(), std::size_t{1});
    }

    // The writer goes on.
    w.append(flag(1, "possible_leak", {"Prince"}));
    CHECK_EQ(load_save(dir).records.size(), std::size_t{2});
}

// What the reader refuses (choice 4), in the existing words and with the line's number. A good line
// comes first, so each message names line 2.
void refused_when_read() {
    TempDir t("refused_read");
    const fs::path dir = t / "save";
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
    }
    const std::string good = R"({"t":"player","turn":1,"player":"character.wren","text":"I knock."})" "\n";
    struct Case {
        const char* line;
        const char* message;
    };
    const Case cases[] = {
        // A missing field, each in its turn.
        {R"({"t":"brief","thinker":""})", "field 'text' is missing"},
        {R"({"t":"brief","text":""})", "field 'thinker' is missing"},
        {R"({"t":"flag","kind":"unrecorded","words":["Ilse"]})", "field 'turn' is missing"},
        {R"({"t":"flag","turn":1,"words":["Ilse"]})", "field 'kind' is missing"},
        {R"({"t":"flag","turn":1,"kind":"unrecorded"})", "field 'words' is missing"},
        {R"({"t":"opening"})", "field 'turn' is missing"},
        {R"({"t":"closing"})", "field 'turn' is missing"},
        {R"({"t":"correction","by":"character.wren","note":"Wrong.","rewrite":false})", "field 'turn' is missing"},
        {R"({"t":"correction","turn":1,"note":"Wrong.","rewrite":false})", "field 'by' is missing"},
        {R"({"t":"correction","turn":1,"by":"character.wren","rewrite":false})", "field 'note' is missing"},
        {R"({"t":"correction","turn":1,"by":"character.wren","note":"Wrong."})", "field 'rewrite' is missing"},
        {R"({"t":"replaced","from":0})", "field 'turn' is missing"},
        {R"({"t":"replaced","turn":1})", "field 'from' is missing"},
        // A field of the wrong JSON type.
        {R"({"t":"brief","text":1,"thinker":""})", "field 'text' must be a string"},
        {R"({"t":"brief","text":"","thinker":null})", "field 'thinker' must be a string"},
        {R"({"t":"flag","turn":"1","kind":"unrecorded","words":["Ilse"]})", "field 'turn' must be an integer"},
        {R"({"t":"flag","turn":1,"kind":["unrecorded"],"words":["Ilse"]})", "field 'kind' must be a string"},
        {R"({"t":"flag","turn":1,"kind":"unrecorded","words":"Ilse"})", "field 'words' must be an array of strings"},
        {R"({"t":"flag","turn":1,"kind":"unrecorded","words":["Ilse",3]})", "field 'words' must be an array of strings"},
        {R"({"t":"flag","turn":1,"kind":"unrecorded","words":[["Ilse"]]})", "field 'words' must be an array of strings"},
        {R"({"t":"flag","turn":1,"kind":"unrecorded","words":{"0":"Ilse"}})", "field 'words' must be an array of strings"},
        {R"({"t":"opening","turn":1.5})", "field 'turn' must be an integer"},
        {R"({"t":"closing","turn":2147483648})", "field 'turn' must be an integer"},
        {R"({"t":"correction","turn":1,"by":7,"note":"Wrong.","rewrite":false})", "field 'by' must be a string"},
        {R"({"t":"correction","turn":1,"by":"character.wren","note":false,"rewrite":false})", "field 'note' must be a string"},
        {R"({"t":"correction","turn":1,"by":"character.wren","note":"Wrong.","rewrite":"false"})", "field 'rewrite' must be a boolean"},
        {R"({"t":"correction","turn":1,"by":"character.wren","note":"Wrong.","rewrite":0})", "field 'rewrite' must be a boolean"},
        {R"({"t":"correction","turn":1,"by":"character.wren","note":"Wrong.","rewrite":null})", "field 'rewrite' must be a boolean"},
        {R"({"t":"usage","call":"narrator","input":"1","output":2})", "field 'input' must be an integer"},
        // A from that is not a whole number of 0 or more.
        {R"({"t":"replaced","turn":1,"from":-1})", "field 'from' must be a non-negative integer"},
        {R"({"t":"replaced","turn":1,"from":-9223372036854775808})", "field 'from' must be a non-negative integer"},
        {R"({"t":"replaced","turn":1,"from":0.5})", "field 'from' must be a non-negative integer"},
        {R"({"t":"replaced","turn":1,"from":0.0})", "field 'from' must be a non-negative integer"},
        {R"({"t":"replaced","turn":1,"from":"0"})", "field 'from' must be a non-negative integer"},
        {R"({"t":"replaced","turn":1,"from":null})", "field 'from' must be a non-negative integer"},
        // An unknown field, one that belongs to another record included.
        {R"({"t":"brief","text":"","thinker":"","turn":1})", "unknown field 'turn'"},
        {R"({"t":"flag","turn":1,"kind":"unrecorded","words":["Ilse"],"text":"Ilse"})", "unknown field 'text'"},
        {R"({"t":"opening","turn":1,"player":"character.wren"})", "unknown field 'player'"},
        {R"({"t":"closing","turn":1,"text":""})", "unknown field 'text'"},
        {R"({"t":"correction","turn":1,"by":"character.wren","note":"Wrong.","rewrite":false,"from":0})", "unknown field 'from'"},
        {R"({"t":"replaced","turn":1,"from":0,"to":3})", "unknown field 'to'"},
        {R"({"t":"usage","call":"narrator","input":1,"output":2,"turn":1})", "unknown field 'turn'"},
        // An unknown kind of flag.
        {R"({"t":"flag","turn":1,"kind":"leak","words":["Ilse"]})", "unknown flag kind 'leak'"},
        {R"({"t":"flag","turn":1,"kind":"","words":["Ilse"]})", "unknown flag kind ''"},
        // An unknown call: the existing words, which now know three.
        {R"({"t":"usage","call":"Narrator","input":1,"output":2})", "unknown call 'Narrator'"},
        {R"({"t":"usage","call":"thinker","input":1,"output":2})", "unknown call 'thinker'"},
        // A turn below 1.
        {R"({"t":"flag","turn":0,"kind":"unrecorded","words":["Ilse"]})", "'turn' must be at least 1"},
        {R"({"t":"opening","turn":0})", "'turn' must be at least 1"},
        {R"({"t":"closing","turn":-3})", "'turn' must be at least 1"},
        {R"({"t":"correction","turn":-9223372036854775808,"by":"character.wren","note":"Wrong.","rewrite":false})", "'turn' must be at least 1"},
        {R"({"t":"replaced","turn":0,"from":0})", "'turn' must be at least 1"},
        // Fields are checked in the order of the table.
        {R"({"t":"flag","turn":0,"kind":"leak"})", "'turn' must be at least 1"},
        {R"({"t":"flag","turn":1,"kind":"leak"})", "unknown flag kind 'leak'"},
        {R"({"t":"correction","turn":1,"rewrite":1})", "field 'by' is missing"},
        {R"({"t":"replaced","turn":0,"from":-1})", "'turn' must be at least 1"},
    };
    for (const Case& c : cases) {
        write_bytes(dir / kLogFile, good + c.line + "\n");
        CHECK_EQ(SAVE_ERROR(load_save(dir)), "log.jsonl line 2: " + std::string(c.message));
    }

    // The good line alone loads.
    write_bytes(dir / kLogFile, good);
    CHECK_EQ(load_save(dir).records.size(), std::size_t{1});
}

// load_save refuses a replaced line whose first replaced line (line from + 1, counted from 1) is not
// before it.
void replaced_not_before_refused() {
    TempDir t("replaced_not_before");
    const fs::path dir = t / "save";
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
    }
    const std::string lines =
        R"({"t":"player","turn":1,"player":"character.wren","text":"I knock."})" "\n"
        R"({"t":"narration","text":"Nobody answers."})" "\n";
    struct Case {
        std::string replaced_line;
        std::string message;
    };
    const std::vector<Case> cases = {
        {R"({"t":"replaced","turn":1,"from":2})", "the replaced lines start at line 3, which is not before this one"},
        {R"({"t":"replaced","turn":1,"from":3})", "the replaced lines start at line 4, which is not before this one"},
        {R"({"t":"replaced","turn":1,"from":2147483648})",
         "the replaced lines start at line 2147483649, which is not before this one"},
        {R"({"t":"replaced","turn":1,"from":18446744073709551615})",
         "the replaced lines start at line 18446744073709551616, which is not before this one"},
    };
    for (const Case& c : cases) {
        write_bytes(dir / kLogFile, lines + c.replaced_line + "\n");
        CHECK_EQ(SAVE_ERROR(load_save(dir)), "log.jsonl line 3: " + c.message);
    }
    // As the first line, even from 0 is not before it.
    write_bytes(dir / kLogFile, std::string(R"({"t":"replaced","turn":1,"from":0})") + "\n" + lines);
    CHECK_EQ(SAVE_ERROR(load_save(dir)),
             std::string("log.jsonl line 1: the replaced lines start at line 1, which is not before this one"));

    // From 0 and from 1 are both before line 3.
    for (std::size_t from : {std::size_t{0}, std::size_t{1}}) {
        write_bytes(dir / kLogFile,
                    lines + R"({"t":"replaced","turn":1,"from":)" + std::to_string(from) + "}\n");
        const LoadedSave loaded = load_save(dir);
        CHECK_EQ(loaded.records.size(), std::size_t{3});
        CHECK(loaded.records.back() == replaced(1, from));
    }
}

// A save holding every new line between ordinary ones loads, with the records in order: a session's
// opening, a player's turn with its brief and narrator's call, a flag, a correction recorded only, a
// rewrite (the replaced line and the correction that made it), its replay, and a closing.
void a_whole_save_loads() {
    TempDir t("whole");
    const fs::path dir = t / "save";
    const std::vector<LogRecord> records = {
        opening(1),                                                            // line 1
        usage(false, 2000, 120),                                               // 2
        brief("The night is wet.", "Open on the gate."),                       // 3
        narrator_usage(900, 200),                                              // 4
        narration("Rain falls on the gate."),                                  // 5
        player("I knock.", "character.wren", 2),                               // 6
        usage(false, 2100, 140),                                               // 7
        op(OpType::Set, "character.marcus", "attitude", integer(1)),           // 8
        roll(2, 10, "hunger", {3, 9}),                                         // 9
        brief("Marcus warms.", "He likes her."),                               // 10
        narrator_usage(950, 210),                                              // 11
        narration("Marcus smiles at the Prince's debt."),                      // 12
        flag(2, "possible_leak", {"Prince", "debt"}),                          // 13
        correction(1, "character.wren", "It was not raining.", false),         // 14
        replaced(2, 6),                                                        // 15: lines 7 to 15
        correction(2, "character.wren", "Marcus is wary, not warm.", true),    // 16
        usage(false, 2150, 150),                                               // 17: the replay
        brief("Marcus stays wary.", "Wary, then."),                            // 18
        narrator_usage(960, 190),                                              // 19
        narration("Marcus does not move."),                                    // 20
        whisper("Marcus is afraid.", "character.wren"),                        // 21
        closing(3),                                                            // 22
        usage(true, 3000, 300),                                                // 23
        summary(3, "Wren came to the gate."),                                  // 24
    };
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        for (const LogRecord& r : records) w.append(r);
        CHECK_EQ(w.log_lines(), records.size());
    }
    const LoadedSave loaded = load_save(dir);
    CHECK(loaded.records == records);
    CHECK(loaded.snapshot == Snapshot{});
    CHECK(!loaded.before.has_value());
    // Across a resume too.
    {
        SaveWriter w = SaveWriter::open(dir);
        CHECK_EQ(w.log_lines(), records.size());
        w.append(opening(4));
    }
    std::vector<LogRecord> more = records;
    more.push_back(opening(4));
    CHECK(load_save(dir).records == more);
}

}  // namespace

int main() {
    run("written_and_read_back", written_and_read_back);
    run("usage_calls", usage_calls);
    run("other_fields_not_written", other_fields_not_written);
    run("refused_when_written", refused_when_written);
    run("refused_when_read", refused_when_read);
    run("replaced_not_before_refused", replaced_not_before_refused);
    run("a_whole_save_loads", a_whole_save_loads);
    return test_result();
}
