// Reading a save while another program plays it (BRIEF-S7-04, design section 9): a child process
// appends lines and writes snapshots, one after another, while this one loads the save over and over.
// Every load succeeds, and its snapshots never reflect more lines than were read.
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>

#include "child.hpp"

using namespace engine;
using namespace save_test;

namespace {

const char* self = nullptr;  // argv[0]

const std::string kName = "played";

// Twenty entities, one of which says how many lines the snapshot reflects.
Snapshot at(std::size_t log_position) {
    Snapshot s;
    s.log_position = log_position;
    for (int i = 0; i < 20; ++i) {
        const std::string id = "character.someone_" + std::to_string(i);
        s.entities.emplace(id, entity(id, "character", {{"name", text("Someone")}, {"lines", integer(0)}}));
    }
    s.entities.at("character.someone_0").values["lines"] = integer(static_cast<std::int64_t>(log_position));
    return s;
}

// The child: 300 turns of two lines and a snapshot, a few milliseconds apart, or as many as fit in
// three seconds.
int play() {
    SaveWriter w = SaveWriter::open(temp_path(kName) / "save");
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    for (int turn = 1; turn <= 300 && std::chrono::steady_clock::now() < end; ++turn) {
        w.append(player("I knock.", "character.wren", turn));
        w.append(narration("Nobody answers, however long you wait at the door."));
        w.write_snapshot(at(w.log_lines()));
        pause_for(4);
    }
    return 0;
}

void consistent(const LoadedSave& loaded) {
    const std::size_t position = loaded.snapshot.log_position;
    CHECK(position <= loaded.records.size());
    CHECK(loaded.snapshot == at(position));
    if (loaded.before) {
        CHECK(loaded.before->log_position <= position);
        CHECK(*loaded.before == at(loaded.before->log_position));
    }
    CHECK(loaded.start.has_value() && *loaded.start == at(0));
}

void read_while_written() {
    TempDir t(kName);
    const fs::path dir = t / "save";
    { SaveWriter w = SaveWriter::create(dir, sample_header(), at(0)); }
    Child child(self, "play");
    std::size_t loads = 0;
    std::size_t different = 0;  // loads that found more lines than the one before
    std::size_t lines = 0;
    while (child.running()) {
        const LoadedSave loaded = load_save(dir);  // an exception fails the test
        consistent(loaded);
        CHECK(loaded.records.size() >= lines);
        if (loaded.records.size() > lines) ++different;
        lines = loaded.records.size();
        ++loads;
    }
    CHECK_EQ(child.exit_code(), 0);
    const LoadedSave last = load_save(dir);
    consistent(last);
    CHECK_EQ(last.snapshot.log_position, last.records.size());
    std::cout << loads << " loads, " << different << " of them with new lines, of " << last.records.size() / 2
              << " turns\n";
    CHECK(last.records.size() >= 20);
    CHECK(different >= 10);
}

}  // namespace

int main(int argc, char** argv) {
    self = argv[0];
    if (argc > 1 && std::string(argv[1]) == "play") return play();
    run("read_while_written", read_while_written);
    return test_result();
}
