// `mythosline carry` (BRIEF-S7-11, test 5), through run_command_line: the report and its last line, the
// exit codes, where the new save may go, a save that another program has open, and the old save, which is
// the same byte for byte after every run.
#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include "child.hpp"
#include "cli.hpp"
#include "engine/save.hpp"

using namespace engine;
using namespace save_test;

namespace {

const char* self = nullptr;  // argv[0]

const std::string kRoad = "experiences/road_now";
const std::string kSave = "saves/road_stage_six";

const std::string kReport =
    "left out: character.mira.oath: 'oath' is not a value of 'character'\n"
    "left out: character.mira.pack: element 2: unknown reference 'item.map'\n"
    "left out: character.mira.purse: 310 is above the maximum 200\n"
    "left out: character.mira.scars: expected a text, got integer\n"
    "left out: character.tam.bound_for: unknown reference 'the old mill'\n"
    "left out: character.tam.knacks: element 1: unknown reference 'action.juggle'\n"
    "left out: character.tam.mood: the text is 27 characters long, above the maximum 20\n"
    "left out: pledge.salt.sealed_with: 'sealed_with' is not a value of 'pledge'\n"
    "left out: pledge.salt.worth: 80 is above the maximum 50\n"
    "left out: rumour.toll.heard: the experience has no 'rumour.toll' now\n"
    "kept: character.mira.bound_for: \"scene.ford\" from play; the files now start it at \"scene.inn\"\n"
    "kept: character.mira.hit_points: 7 from play; the files now start it at 15\n"
    "kept: character.mira.knacks: [\"action.roll\",\"action.count\"] from play; the files now start it at "
    "[\"action.roll\"]\n"
    "kept: character.mira.tale: \"She crossed the ford in flood with the lantern in her teeth… from play; the files "
    "now start it at \"Nobody has told it yet.\"\n"
    "kept: character.tam.luck: 0 from play; the files now start it at 1\n"
    "kept: character.tam.might: 2 from play; the files now start it at 1\n"
    "kept: character.tam.pack: [\"item.lantern\"] from play; the files now start it at "
    "[\"item.rope\",\"item.blanket\"]\n"
    "kept: journey.main.day: 2 from play; the files now start it at 1\n"
    "kept: journey.main.scene: \"scene.mill\" from play; the files now start it at \"scene.inn\"\n";
const std::string kCounts = "11 values changed in play, 4 entities made in play; 10 left out\n";

class StringOutput : public cli::Output {
public:
    std::string text;
    void write(std::string_view s) override { text += s; }
};

struct Run {
    int code = 0;
    std::string out;
    std::string err;
};

Run carry(std::vector<std::string> args) {
    args.insert(args.begin(), "carry");
    StringOutput out;
    StringOutput err;
    const int code = cli::run_command_line(args, out, err);
    return Run{code, out.text, err.text};
}

void check_run(const Run& run, int code, const std::string& out) {
    CHECK_EQ(run.code, code);
    CHECK_EQ(run.out, out);
    CHECK_EQ(run.err, std::string());
}

// Every file of a directory by name, with what it holds.
std::map<std::string, std::string> files_of(const fs::path& dir) {
    std::map<std::string, std::string> out;
    for (const fs::directory_entry& file : fs::directory_iterator(dir)) {
        out[file.path().filename().string()] = file.is_directory() ? "a directory" : read_bytes(file.path());
    }
    return out;
}

// ---- What the child process does ----

// Holds the parent's save open until it is ended by force.
int hold() {
    const SaveLock lock = SaveLock::take(temp_path("open") / "save");
    write_bytes(temp_path("open") / "held", "");
    pause_for(60000);
    return 0;
}

// ---- The tests ----

void the_report() {
    TempDir tmp("report");
    const fs::path old = tmp / "old";
    fs::copy(kSave, old);
    const auto before = files_of(old);

    // Without --to it writes nothing.
    check_run(carry({kRoad, "--from", old.string()}), 0, kReport + "can be carried over: " + kCounts);
    CHECK_EQ(files_of(tmp.path()).size(), std::size_t{1});

    // With it, a save of the newest format, in a directory that it makes; the options in any order.
    const fs::path to = tmp / "new";
    check_run(carry({"--to", to.string(), "--from", old.string(), kRoad}), 0,
              kReport + "carried over to " + to.string() + ": " + kCounts);
    const auto written = files_of(to);
    std::string names;
    for (const auto& [name, bytes] : written) names += name + " ";
    CHECK_EQ(names, "header.json lock log.jsonl snapshot.json snapshot_start.json ");
    CHECK_EQ(load_save(to).header.format, 4);

    // An empty directory will do.
    fs::create_directories(tmp / "empty");
    check_run(carry({kRoad, "--from", old.string(), "--to", (tmp / "empty").string()}), 0,
              kReport + "carried over to " + (tmp / "empty").string() + ": " + kCounts);
    CHECK(files_of(tmp / "empty") == written);

    CHECK(files_of(old) == before);
}

// "1 value" and "1 entity".
void one_of_each() {
    TempDir tmp("one");
    CHECK_EQ(carry({kRoad, "--from", kSave, "--to", (tmp / "new").string()}).code, 0);
    const LoadedSave made = load_save(tmp / "new");
    LogRecord foul;
    foul.op = Op{OpType::Set, "journey.main", "weather", Value{std::string("foul")}};
    LogRecord camp;
    camp.op = Op{OpType::Create, "camp_log.one", "", {}, "camp_log", {{"title", Value{std::string("One night")}}}};
    SaveWriter::create_with_log(tmp / "short", made.header, {foul, camp}, *made.start, *made.start);
    check_run(carry({kRoad, "--from", (tmp / "short").string()}), 0,
              "can be carried over: 1 value changed in play, 1 entity made in play; 0 left out\n");
}

// Somewhere the new save cannot go: the report is given, and nothing is written.
void nowhere_to_write() {
    TempDir tmp("nowhere");
    const fs::path old = tmp / "old";
    fs::copy(kSave, old);
    const auto before = files_of(old);

    const fs::path full = tmp / "full";
    fs::create_directories(full);
    write_bytes(full / "notes.txt", "Mine.");
    const Run refused = carry({kRoad, "--from", old.string(), "--to", full.string()});
    CHECK_EQ(refused.code, 1);
    CHECK_EQ(refused.out.compare(0, kReport.size(), kReport), 0);
    CHECK_EQ(refused.out.substr(kReport.size()), "nothing was written: cannot create a save in " +
                                                     full.generic_string() + ": the directory is not empty\n");
    CHECK(files_of(full) == (std::map<std::string, std::string>{{"notes.txt", "Mine."}}));

    // Nor in the old save, by whatever name, nor inside it.
    for (const fs::path& to : {old, tmp.path() / "full" / ".." / "old", old / "new"}) {
        const Run inside = carry({kRoad, "--from", old.string(), "--to", to.string()});
        CHECK_EQ(inside.code, 1);
        CHECK_EQ(inside.out, kReport + "nothing was written: cannot create a save in " + to.string() +
                                 ": it is inside the old save\n");
    }
    CHECK(files_of(old) == before);
}

void open_in_another_program() {
    TempDir tmp("open");
    const fs::path save = tmp / "save";
    CHECK_EQ(carry({kRoad, "--from", kSave, "--to", save.string()}).code, 0);
    const auto before = files_of(save);
    const std::vector<std::string> args = {kRoad, "--from", save.string(), "--to", (tmp / "new").string()};
    {
        Child child(self, "hold");
        CHECK(wait_for_file(tmp / "held"));
        check_run(carry(args), 1, "the save in " + save.generic_string() + " is open in another program\n");
        CHECK(!fs::exists(tmp / "new"));
        CHECK(child.running());
    }
    // Free again, and carried over a second time: nothing is left out of it any more.
    check_run(carry(args), 0,
              "carried over to " + (tmp / "new").string() +
                  ": 9 values changed in play, 4 entities made in play; 0 left out\n");
    CHECK(files_of(save) == before);
    CHECK(SaveLock::take(save).held());
    CHECK(SaveLock::take(tmp / "new").held());
}

void cannot_be_read() {
    TempDir tmp("unreadable");
    // An experience with a problem is reported as play reports it, and the save is not read.
    fs::copy(kRoad, tmp / "road", fs::copy_options::recursive);
    fs::remove(tmp / "road" / "items/rope.toml");
    const Run broken = carry({(tmp / "road").string(), "--from", "no/such/save"});
    CHECK_EQ(broken.code, 1);
    CHECK_EQ(broken.out,
             "characters/mira.toml:5:9: unknown reference 'item.rope'\n"
             "characters/tam.toml:5:9: unknown reference 'item.rope'\n");

    // So is a directory that is no save, and a save whose log is damaged.
    const Run no_save = carry({kRoad, "--from", (tmp / "road").string()});
    CHECK_EQ(no_save.code, 1);
    CHECK_EQ(no_save.out.compare(0, 13, "header.json: "), 0);
    const fs::path damaged = tmp / "damaged";
    fs::copy(kSave, damaged);
    append_bytes(damaged / "log.jsonl",
                 R"({"t":"op","op":"set","entity":"scene.no","value":"title","arg":""})" "\n");
    const std::size_t lines = load_save(damaged, true).records.size();
    check_run(carry({kRoad, "--from", damaged.string(), "--to", (tmp / "new").string()}), 1,
              "the save does not replay: log line " + std::to_string(lines) +
                  ": scene.no.title: unknown entity 'scene.no'\n");
    CHECK(!fs::exists(tmp / "new"));
}

void mistakes_in_the_command_line() {
    const auto usage = [](std::vector<std::string> args, const std::string& reason) {
        const Run run = carry(std::move(args));
        CHECK_EQ(run.code, 2);
        CHECK_EQ(run.out, std::string());
        CHECK_EQ(run.err, "mythosline: " + reason +
                              "; usage: mythosline carry <experience> --from <save> [--to <new save>]\n");
    };
    usage({}, "missing <experience>");
    usage({kRoad}, "carry needs '--from <save>'");
    usage({kRoad, "--from"}, "'--from' needs a value");
    usage({kRoad, "--from", ""}, "'--from' needs a save");
    usage({kRoad, "--from", kSave, "--to", ""}, "'--to' needs a directory");
    usage({kRoad, "--from", kSave, "--from", kSave}, "'--from' is given twice");
    usage({kRoad, "--from", kSave, "--save", "x"}, "unknown option '--save'");
}

}  // namespace

int main(int argc, char** argv) {
    self = argv[0];
    if (argc > 1) return std::string(argv[1]) == "hold" ? hold() : 1;
    the_report();
    one_of_each();
    nowhere_to_write();
    open_in_another_program();
    cannot_be_read();
    mistakes_in_the_command_line();
    return test_result();
}
