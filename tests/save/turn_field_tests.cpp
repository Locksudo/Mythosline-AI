// A player line's turn number (BRIEF-S6-04, design sections 9 and 15): from format 3 every player
// line carries "turn", a whole number of at least 1, straight after "t". The writer writes it there
// and refuses a number below 1; the reader requires it, and refuses a line without it, or with one
// that is not such a number, with its existing wording and the line's number.
#include <cstddef>
#include <string>
#include <vector>

#include "support.hpp"

using namespace engine;
using namespace save_test;

namespace {

const fs::path kLogFile = "log.jsonl";

const std::string kWrenLine =
    R"({"t":"player","turn":3,"player":"character.wren","text":"I wait in the alley and watch the door."})";

void written_after_t() {
    TempDir t("turn_written");
    const fs::path dir = t / "save";
    const std::vector<LogRecord> records = {
        player("I wait in the alley and watch the door.", "character.wren", 3),
        narration("The door stays shut."),
        player("I knock.", "character.ash", 2147483647),
    };
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        for (const LogRecord& r : records) w.append(r);
    }
    CHECK_EQ(read_bytes(dir / kLogFile),
             kWrenLine + "\n" + R"({"t":"narration","text":"The door stays shut."})" "\n" +
                 R"({"t":"player","turn":2147483647,"player":"character.ash","text":"I knock."})" "\n");
    const LoadedSave loaded = load_save(dir);
    CHECK(loaded.records == records);
    CHECK_EQ(loaded.records.at(0).turn, 3);

    // Read wherever it stands in the line.
    write_bytes(dir / kLogFile, R"({"text":"I knock.","player":"character.ash","turn":7,"t":"player"})" "\n");
    CHECK(load_save(dir).records == std::vector<LogRecord>{player("I knock.", "character.ash", 7)});
}

void a_number_below_one_is_not_written() {
    TempDir t("turn_not_written");
    const fs::path dir = t / "save";
    SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
    w.append(player("I knock.", "character.wren", 1));
    const std::string log = read_bytes(dir / kLogFile);
    for (int turn : {0, -1, -2147483647 - 1}) {
        CHECK_EQ(SAVE_ERROR(w.append(player("I knock again.", "character.wren", turn))),
                 std::string("log.jsonl: cannot write: 'turn' must be at least 1"));
        CHECK_EQ(read_bytes(dir / kLogFile), log);
    }
    // The writer goes on.
    w.append(player("I knock again.", "character.wren", 2));
    CHECK_EQ(load_save(dir).records.size(), std::size_t{2});
}

void refused_when_read() {
    TempDir t("turn_refused");
    const fs::path dir = t / "save";
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
    }
    // A good line comes first, so each message names line 2.
    const std::string good = kWrenLine + "\n";
    struct Case {
        std::string line;
        const char* message;
    };
    const std::string rest = R"("player":"character.wren","text":"I knock."})";
    const std::vector<Case> cases = {
        {R"({"t":"player",)" + rest, "field 'turn' is missing"},
        {R"({"t":"player","turn":0,)" + rest, "'turn' must be at least 1"},
        {R"({"t":"player","turn":-1,)" + rest, "'turn' must be at least 1"},
        {R"({"t":"player","turn":-9223372036854775808,)" + rest, "'turn' must be at least 1"},
        {R"({"t":"player","turn":1.5,)" + rest, "field 'turn' must be an integer"},
        {R"({"t":"player","turn":1.0,)" + rest, "field 'turn' must be an integer"},
        {R"({"t":"player","turn":"1",)" + rest, "field 'turn' must be an integer"},
        {R"({"t":"player","turn":null,)" + rest, "field 'turn' must be an integer"},
        {R"({"t":"player","turn":[1],)" + rest, "field 'turn' must be an integer"},
        {R"({"t":"player","turn":2147483648,)" + rest, "field 'turn' must be an integer"},
        // The turn is checked before the other fields, as the summary's count is.
        {R"({"t":"player","turn":0,"text":"I knock."})", "'turn' must be at least 1"},
        {R"({"t":"player","turn":1,"text":"I knock."})", "field 'player' is missing"},
        // No other record carries a turn.
        {R"({"t":"whisper","turn":1,)" + rest, "unknown field 'turn'"},
        {R"({"t":"narration","turn":1,"text":"Rain."})", "unknown field 'turn'"},
    };
    for (const Case& c : cases) {
        write_bytes(dir / kLogFile, good + c.line + "\n");
        CHECK_EQ(SAVE_ERROR(load_save(dir)), "log.jsonl line 2: " + std::string(c.message));
    }

    // The good line alone loads.
    write_bytes(dir / kLogFile, good);
    CHECK(load_save(dir).records ==
          std::vector<LogRecord>{player("I wait in the alley and watch the door.", "character.wren", 3)});
}

}  // namespace

int main() {
    run("written_after_t", written_after_t);
    run("a_number_below_one_is_not_written", a_number_below_one_is_not_written);
    run("refused_when_read", refused_when_read);
    return test_result();
}
