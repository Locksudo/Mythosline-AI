// Save format 3 (BRIEF-S6-02, design section 9): a save made now records format 3, and a save in
// format 1 or 2 is refused with a message that names its format, before anything else is read.
#include <string>
#include <vector>

#include "support.hpp"

using namespace engine;
using namespace save_test;

namespace {

const fs::path kHeaderFile = "header.json";
const fs::path kSnapshotFile = "snapshot.json";
const fs::path kLogFile = "log.jsonl";

static_assert(kSaveFormat == 3, "stage six writes and reads save format 3");

const std::string kFormatOne =
    "header.json: save format 1 was made before stage four; this engine reads only format 3";
const std::string kFormatTwo =
    "header.json: save format 2 was made before stage six; this engine reads only format 3";

// A save of the sample header with one player's line and an empty store, as a session starts one.
void make_save(const fs::path& dir) {
    SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
    w.append(player("I knock.", "character.wren"));
}

// A save created now records format 3 in header.json, and reads back as format 3.
void test_created_as_three() {
    TempDir t("created");
    const fs::path dir = t / "save";
    CHECK_EQ(SaveHeader{}.format, 3);
    make_save(dir);
    CHECK_EQ(read_bytes(dir / kHeaderFile),
             std::string(R"({"format":3,"experience":"V5 Sample","content_hash":"0123456789abcdef",)"
                         R"("start_scene":"scene.elysium_gate"})"
                         "\n"));
    const LoadedSave loaded = load_save(dir);
    CHECK_EQ(loaded.header.format, 3);
    CHECK(loaded.header == sample_header());
    CHECK(loaded.records == std::vector<LogRecord>{player("I knock.", "character.wren")});
}

// A save made before stage four is refused as before, naming the format this engine reads now.
void test_format_one() {
    TempDir t("format_one");
    const fs::path dir = t / "save";
    make_save(dir);
    const char* headers[] = {
        R"({"format":1,"experience":"V5 Sample","content_hash":"0123456789abcdef","start_scene":"scene.elysium_gate"})",
        R"({"format":1})",
        R"({"format":1,"experience":3,"layout":"old"})",
    };
    for (const char* header : headers) {
        write_bytes(dir / kHeaderFile, std::string(header) + "\n");
        CHECK_EQ(SAVE_ERROR(load_save(dir)), kFormatOne);
    }
}

// A save made by stages four and five is refused the same way, saying it was made before stage
// six. Nothing after the format is read: not the rest of the header, the snapshot or the log.
void test_format_two() {
    TempDir t("format_two");
    const fs::path dir = t / "save";
    make_save(dir);

    // A header as stage five wrote it, byte for byte.
    write_bytes(dir / kHeaderFile,
                R"({"format":2,"experience":"V5 Sample","content_hash":"0123456789abcdef",)"
                R"("start_scene":"scene.elysium_gate"})"
                "\n");
    CHECK_EQ(SAVE_ERROR(load_save(dir)), kFormatTwo);

    // Fields missing, of the wrong type, or unknown.
    const char* headers[] = {
        R"({"format":2})",
        R"({"format":2,"experience":3,"layout":"old"})",
        R"({"format":2,"experience":"V5 Sample","content_hash":"0123456789abcdef","start_scene":"scene.elysium_gate","x":0})",
        R"({"layout":"old","format":2,"players":["character.wren"]})",
    };
    for (const char* header : headers) {
        write_bytes(dir / kHeaderFile, std::string(header) + "\n");
        CHECK_EQ(SAVE_ERROR(load_save(dir)), kFormatTwo);
    }

    // A snapshot and a log that this engine could not read are never reached.
    write_bytes(dir / kHeaderFile, R"({"format":2})" "\n");
    write_bytes(dir / kSnapshotFile, "not json\n");
    write_bytes(dir / kLogFile, R"({"t":"turn","n":1})" "\n");
    CHECK_EQ(SAVE_ERROR(load_save(dir)), kFormatTwo);
    fs::remove(dir / kSnapshotFile);
    fs::remove(dir / kLogFile);
    CHECK_EQ(SAVE_ERROR(load_save(dir)), kFormatTwo);
}

// Any other number is unsupported, and this engine writes no format but its own.
void test_other_numbers() {
    TempDir t("other_numbers");
    const fs::path dir = t / "save";
    make_save(dir);
    const struct {
        const char* header;
        const char* message;
    } cases[] = {
        {R"({"format":4,"experience":"V5 Sample","content_hash":"0123456789abcdef","start_scene":"scene.elysium_gate"})",
         "header.json: unsupported save format 4"},
        {R"({"format":4})", "header.json: unsupported save format 4"},
        {R"({"format":-1})", "header.json: unsupported save format -1"},
        {R"({"format":0})", "header.json: unsupported save format 0"},
        {R"({"format":18446744073709551615})", "header.json: unsupported save format 18446744073709551615"},
        {R"({"format":-2})", "header.json: unsupported save format -2"},
    };
    for (const auto& c : cases) {
        write_bytes(dir / kHeaderFile, std::string(c.header) + "\n");
        CHECK_EQ(SAVE_ERROR(load_save(dir)), std::string(c.message));
    }

    for (const int format : {1, 2, 4}) {
        SaveHeader h = sample_header();
        h.format = format;
        const std::string message = SAVE_ERROR(SaveWriter::create(t / "other", h, Snapshot{}));
        CHECK_EQ(message, "header.json: cannot write: unsupported save format " + std::to_string(format));
        CHECK(!fs::exists(t / "other"));
    }
}

}  // namespace

int main() {
    run("created_as_three", test_created_as_three);
    run("format_one", test_format_one);
    run("format_two", test_format_two);
    run("other_numbers", test_other_numbers);
    return test_result();
}
