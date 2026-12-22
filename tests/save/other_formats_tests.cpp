// Saves in another format (BRIEF-S7-04, design section 9): each is refused with words that name its
// format and with a reason a program can act on; and a format-3 save, which this engine does not
// play, is read when it is asked for, so that it can be carried over.
#include <cstddef>
#include <string>
#include <vector>

#include "support.hpp"

using namespace engine;
using namespace save_test;

namespace {

const fs::path kHeaderFile = "header.json";
const fs::path kLogFile = "log.jsonl";

const std::string kFormatThree =
    "header.json: save format 3 was made before stage seven; 'mythosline carry' makes a new save from it";

Snapshot marcus_at(std::size_t log_position, std::int64_t attitude) {
    return snapshot_of(log_position, {5, 7},
                       {entity("character.marcus", "character", {{"attitude", integer(attitude)}})});
}

// Every row of the brief's table, whether or not older saves are asked for.
void each_number() {
    TempDir t("numbers");
    const fs::path dir = t / "save";
    { SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{}); }
    const struct {
        const char* format;
        const char* message;
        SaveProblem why;
    } cases[] = {
        {"1", "save format 1 was made before stage four; this engine reads only format 4", SaveProblem::Older},
        {"2", "save format 2 was made before stage six; this engine reads only format 4", SaveProblem::Older},
        {"5", "save format 5 was made by a newer version; this one reads format 4", SaveProblem::Newer},
        {"12", "save format 12 was made by a newer version; this one reads format 4", SaveProblem::Newer},
        {"18446744073709551615",
         "save format 18446744073709551615 was made by a newer version; this one reads format 4", SaveProblem::Newer},
        {"0", "unsupported save format 0", SaveProblem::Unreadable},
        {"-1", "unsupported save format -1", SaveProblem::Unreadable},
        {"-3", "unsupported save format -3", SaveProblem::Unreadable},
        {"\"4\"", "field 'format' must be an integer", SaveProblem::Unreadable},
        {"4.0", "field 'format' must be an integer", SaveProblem::Unreadable},
    };
    for (const auto& c : cases) {
        // Nothing after the format is read.
        write_bytes(dir / kHeaderFile, "{\"format\":" + std::string(c.format) + ",\"layout\":\"other\"}\n");
        for (const bool older_too : {false, true}) {
            CHECK_EQ(SAVE_ERROR(load_save(dir, older_too)), "header.json: " + std::string(c.message));
            CHECK(SAVE_PROBLEM(load_save(dir, older_too)) == c.why);
        }
        // Nor is such a save opened for writing.
        CHECK_EQ(SAVE_ERROR(SaveWriter::open(dir)), "header.json: " + std::string(c.message));
        CHECK(SAVE_PROBLEM(SaveWriter::open(dir)) == c.why);
    }
}

// A format-3 save, its header and its log as stage six wrote them, byte for byte.
void format_three() {
    TempDir t("three");
    const fs::path dir = t / "save";
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), marcus_at(0, 0));
        w.append(player("I knock.", "character.wren", 1));
        w.append(op(OpType::Set, "character.marcus", "attitude", integer(1)));
        w.write_snapshot(marcus_at(2, 1));
    }
    make_format_three(dir);
    CHECK_EQ(read_bytes(dir / kHeaderFile),
             std::string(R"({"format":3,"experience":"V5 Sample","content_hash":"0123456789abcdef",)"
                         R"("start_scene":"scene.elysium_gate"})"
                         "\n"));
    write_bytes(dir / kLogFile,
                R"({"t":"player","turn":1,"player":"character.wren","text":"I knock."})" "\n"
                R"({"t":"op","op":"set","entity":"character.marcus","value":"attitude","arg":1})" "\n"
                R"({"t":"narration","text":"The gate opens."})" "\n"
                R"({"t":"usage","call":"turn","input":5120,"output":312})" "\n");

    // Not played, by a reader or by a writer, and left as it is: no lock file is made in it.
    CHECK_EQ(SAVE_ERROR(load_save(dir)), kFormatThree);
    CHECK(SAVE_PROBLEM(load_save(dir)) == SaveProblem::Older);
    CHECK_EQ(SAVE_ERROR(SaveWriter::open(dir)), kFormatThree);
    CHECK(SAVE_PROBLEM(SaveWriter::open(dir)) == SaveProblem::Older);
    const std::vector<std::string> files = {"header.json", "log.jsonl", "snapshot.json", "snapshot_before.json"};
    CHECK(files_in(dir) == files);

    // Read when it is asked for.
    const LoadedSave loaded = load_save(dir, true);
    CHECK_EQ(loaded.header.format, 3);
    CHECK_EQ(loaded.header.content_hash, sample_header().content_hash);
    CHECK(!loaded.start.has_value());
    CHECK(loaded.snapshot == marcus_at(2, 1));
    CHECK(loaded.before.has_value() && *loaded.before == marcus_at(0, 0));
    CHECK(loaded.records == (std::vector<LogRecord>{
                                player("I knock.", "character.wren", 1),
                                op(OpType::Set, "character.marcus", "attitude", integer(1)),
                                narration("The gate opens."),
                                usage(false, 5120, 312),
                            }));
    CHECK(files_in(dir) == files);
}

// Asked for older saves too, load_save reads one in its own format as before; and no older format is
// written.
void this_format_and_no_other_written() {
    TempDir t("this_format");
    const fs::path dir = t / "save";
    { SaveWriter w = SaveWriter::create(dir, sample_header(), marcus_at(0, 0)); }
    const LoadedSave loaded = load_save(dir, true);
    CHECK_EQ(loaded.header.format, 4);
    CHECK(loaded.start.has_value() && *loaded.start == marcus_at(0, 0));

    for (const int format : {1, 2, 3, 5}) {
        SaveHeader h = sample_header();
        h.format = format;
        CHECK_EQ(SAVE_ERROR(SaveWriter::create(t / "other", h, Snapshot{})),
                 "header.json: cannot write: unsupported save format " + std::to_string(format));
        CHECK(!fs::exists(t / "other"));
    }
}

}  // namespace

int main() {
    run("each_number", each_number);
    run("format_three", format_three);
    run("this_format_and_no_other_written", this_format_and_no_other_written);
    return test_result();
}
