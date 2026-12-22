// One program per save (BRIEF-S7-04, design section 9, D-123): a save that is open for writing is not
// opened a second time, by this program or by another; the lock ends with its writer or with the
// program that holds it, however that ends; and reading a save takes no lock.
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "child.hpp"

using namespace engine;
using namespace save_test;

namespace {

const char* self = nullptr;  // argv[0]

const fs::path kLockFile = "lock";

std::string is_open(const fs::path& dir) {
    return "the save in " + dir.generic_string() + " is open in another program";
}

void check_open_elsewhere(const fs::path& dir) {
    CHECK_EQ(SAVE_ERROR(SaveWriter::open(dir)), is_open(dir));
    CHECK(SAVE_PROBLEM(SaveWriter::open(dir)) == SaveProblem::Open);
    CHECK_EQ(SAVE_ERROR(SaveLock::take(dir)), is_open(dir));
    CHECK_EQ(SAVE_ERROR(SaveLock::take_if_there(dir)), is_open(dir));
    CHECK(SAVE_PROBLEM(SaveLock::take_if_there(dir)) == SaveProblem::Open);
}

// ---- What the child process does ----

// Holds the parent's save open until it is ended by force.
int hold() {
    const fs::path dir = temp_path("another") / "save";
    SaveWriter w = SaveWriter::open(dir);
    w.append(narration("Written by the other program."));
    write_bytes(temp_path("another") / "held", "");
    pause_for(60000);
    return 0;
}

// Runs beside the parent, holding nothing of its own.
int idle() {
    write_bytes(temp_path("inherited") / "running", "");
    pause_for(60000);
    return 0;
}

// ---- The tests ----

void in_one_program() {
    TempDir t("one_program");
    const fs::path dir = t / "save";
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        CHECK_EQ(read_bytes(dir / kLockFile), std::string());
        CHECK(fs::exists(dir / kLockFile));
        check_open_elsewhere(dir);
        // The first writer goes on, and the save can be read.
        w.append(player("I knock.", "character.wren", 1));
        CHECK_EQ(load_save(dir).records.size(), std::size_t{1});
    }
    // The file stays, and the lock does not.
    CHECK(fs::exists(dir / kLockFile));
    {
        SaveWriter w = SaveWriter::open(dir);
        check_open_elsewhere(dir);
        // A writer that is moved takes the lock with it.
        SaveWriter moved = std::move(w);
        check_open_elsewhere(dir);
        // One that is given another save lets its own go.
        SaveWriter other = SaveWriter::create(t / "other", sample_header(), Snapshot{});
        moved = std::move(other);
        check_open_elsewhere(t / "other");
        SaveWriter again = SaveWriter::open(dir);
        CHECK_EQ(again.log_lines(), std::size_t{1});
    }
    SaveWriter w = SaveWriter::open(dir);
}

void in_another_program() {
    TempDir t("another");
    const fs::path dir = t / "save";
    { SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{}); }
    Child child(self, "hold");
    CHECK(wait_for_file(t / "held"));
    check_open_elsewhere(dir);
    CHECK(load_save(dir).records == std::vector<LogRecord>{narration("Written by the other program.")});
    CHECK(child.running());

    // Ended by force, it leaves the save free at once.
    child.kill();
    SaveWriter w = SaveWriter::open(dir);
    CHECK_EQ(w.log_lines(), std::size_t{1});
}

// A program started while this one holds a save does not keep it locked.
void not_inherited() {
    TempDir t("inherited");
    const fs::path dir = t / "save";
    std::optional<SaveWriter> w = SaveWriter::create(dir, sample_header(), Snapshot{});
    Child child(self, "idle");
    CHECK(wait_for_file(t / "running"));
    w.reset();
    CHECK(child.running());
    w = SaveWriter::open(dir);
}

void a_lock_on_its_own() {
    TempDir t("own");
    const fs::path dir = t / "save";
    CHECK(!SaveLock().held());
    { SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{}); }

    // Taken first, then given to the writer, which holds it until it ends.
    SaveLock lock = SaveLock::take(dir);
    CHECK(lock.held());
    check_open_elsewhere(dir);
    CHECK_EQ(load_save(dir).records.size(), std::size_t{0});
    {
        SaveWriter w = SaveWriter::open(dir, std::move(lock));
        CHECK(!lock.held());
        check_open_elsewhere(dir);
        w.append(narration("Rain."));
    }
    lock = SaveLock::take_if_there(dir);
    CHECK(lock.held());
    check_open_elsewhere(dir);
    SaveLock moved(std::move(lock));
    CHECK(moved.held() && !lock.held());
    moved = SaveLock();
    CHECK(!moved.held());

    // A writer is not opened without the lock.
    CHECK_EQ(SAVE_ERROR(SaveWriter::open(dir, SaveLock())),
             "the save in " + dir.generic_string() + " cannot be opened for writing without its lock");
    SaveWriter w = SaveWriter::open(dir);
}

// A save with no lock file, as one made before stage seven, and a directory that is no save get none
// from take_if_there, nor from a writer that refuses them.
void no_lock_file() {
    TempDir t("no_file");
    const fs::path dir = t / "save";
    { SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{}); }
    make_format_three(dir);
    const std::vector<std::string> files = files_in(dir);
    CHECK(!SaveLock::take_if_there(dir).held());
    CHECK(SAVE_PROBLEM(SaveWriter::open(dir)) == SaveProblem::Older);
    CHECK(files_in(dir) == files);

    CHECK(!SaveLock::take_if_there(t / "nothing").held());
    CHECK(!fs::exists(t / "nothing"));
    write_bytes(t / "notes.txt", "not a save\n");
    CHECK(!SaveLock::take_if_there(t / "notes.txt").held());
    const std::vector<std::string> here = files_in(t.path());
    CHECK_STARTS(SAVE_ERROR(SaveWriter::open(t.path())), "log.jsonl: cannot read ");
    CHECK(files_in(t.path()) == here);

    // One in this format whose lock file is gone gets it back when it is opened.
    const fs::path copy = t / "copy";
    { SaveWriter w = SaveWriter::create(copy, sample_header(), Snapshot{}); }
    fs::remove(copy / kLockFile);
    CHECK(!SaveLock::take_if_there(copy).held());
    SaveWriter w = SaveWriter::open(copy);
    CHECK(fs::exists(copy / kLockFile));
    check_open_elsewhere(copy);
}

}  // namespace

int main(int argc, char** argv) {
    self = argv[0];
    const std::string part = argc > 1 ? argv[1] : "";
    if (part == "hold") return hold();
    if (part == "idle") return idle();
    run("in_one_program", in_one_program);
    run("in_another_program", in_another_program);
    run("not_inherited", not_inherited);
    run("a_lock_on_its_own", a_lock_on_its_own);
    run("no_lock_file", no_lock_file);
    return test_result();
}
