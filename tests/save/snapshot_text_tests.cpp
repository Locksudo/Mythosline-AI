// The kept text of a snapshot (BRIEF-S7-04, design section 9, D-123): a writer makes again only the
// text of the entities that changed since its last snapshot, and the file is the same, byte for byte,
// as a writer that has written nothing before would write.
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "engine/dice.hpp"
#include "support.hpp"

using namespace engine;
using namespace save_test;

namespace {

const fs::path kSnapshotFile = "snapshot.json";

// Whole numbers from a fixed seed.
class Numbers {
public:
    int below(int n) { return dice_.roll(1, n).at(0) - 1; }

private:
    Dice dice_ = Dice::seeded(20261222);
};

Value some_value(Numbers& n) {
    switch (n.below(6)) {
    case 0: return integer(n.below(5) - 2);
    case 1: return boolean(n.below(2) == 0);
    case 2: return text(n.below(3) == 0 ? "" : "Café \"" + std::to_string(n.below(4)) + "\"\n");
    case 3: return ref("person.p" + std::to_string(n.below(4)));
    case 4: return list({});
    default: return list({integer(n.below(3)), ref("person.p0"), text("x")});
    }
}

// Changes the store as play does and in ways play does not: values set, taken away or left as they
// were; entities made, replaced by one of another kind, or gone.
void change(Snapshot& s, Numbers& n) {
    const std::string id = "person.p" + std::to_string(n.below(40));
    const auto found = s.entities.find(id);
    if (found == s.entities.end()) {
        s.entities.emplace(id, entity(id, "person", {{"name", some_value(n)}}));
        return;
    }
    Entity& e = found->second;
    switch (n.below(8)) {
    case 0: s.entities.erase(found); break;
    case 1: e.values.clear(); break;
    case 2: e.kind = e.kind == "person" ? "ghost" : "person"; break;
    default: e.values["v" + std::to_string(n.below(5))] = some_value(n); break;
    }
}

// The bytes that a writer which has written no snapshot gives for `s`.
std::string fresh_bytes(const TempDir& t, const Snapshot& s) {
    const fs::path dir = t / "fresh";
    fs::remove_all(dir);
    { SaveWriter w = SaveWriter::create(dir, sample_header(), s); }
    return read_bytes(dir / kSnapshotFile);
}

void same_as_fresh() {
    TempDir t("random");
    const fs::path dir = t / "save";
    Numbers n;
    Snapshot s;
    SaveWriter w = SaveWriter::create(dir, sample_header(), s);
    for (int turn = 0; turn < 200; ++turn) {
        for (int i = n.below(6); i > 0; --i) change(s, n);
        s.rng.state += 0x1234567;
        const bool replaced = n.below(4) == 0;
        if (replaced) {
            w.replace_snapshot(s);
        } else {
            w.write_snapshot(s);
        }
        const std::string bytes = read_bytes(dir / kSnapshotFile);
        CHECK_EQ(bytes, fresh_bytes(t, s));
        CHECK(load_save(dir).snapshot == s);
        if (turn == 100) {  // a moved writer, and then one opened on the save
            SaveWriter moved = std::move(w);
            w = std::move(moved);
        }
        if (turn == 150) {
            { SaveWriter gone = std::move(w); }
            w = SaveWriter::open(dir);
        }
    }
    CHECK(s.entities.size() > 10);

    // Down to nothing, and back.
    const Snapshot full = s;
    s.entities.clear();
    w.write_snapshot(s);
    CHECK_EQ(read_bytes(dir / kSnapshotFile), fresh_bytes(t, s));
    w.write_snapshot(full);
    CHECK_EQ(read_bytes(dir / kSnapshotFile), fresh_bytes(t, full));
}

// A snapshot refused part-way through its entities leaves nothing behind that a later one shows.
void after_a_refusal() {
    TempDir t("refusal");
    const fs::path dir = t / "save";
    Snapshot s = snapshot_of(0, {5, 7},
                             {entity("person.a", "person", {{"n", integer(1)}}),
                              entity("person.b", "person", {{"n", integer(1)}}),
                              entity("person.c", "person", {{"n", integer(1)}})});
    SaveWriter w = SaveWriter::create(dir, sample_header(), s);
    Snapshot bad = s;
    bad.entities.erase("person.a");
    bad.entities.at("person.b").values["n"] = integer(2);
    bad.entities.emplace("person.bb", entity("person.bb", "person", {{"n", list({list({})})}}));
    const std::string before = read_bytes(dir / kSnapshotFile);
    CHECK_EQ(SAVE_ERROR(w.write_snapshot(bad)),
             std::string("snapshot.json: cannot write: entity 'person.bb': value 'n': a list cannot contain a list"));
    CHECK_EQ(read_bytes(dir / kSnapshotFile), before);

    w.write_snapshot(s);
    CHECK_EQ(read_bytes(dir / kSnapshotFile), before);
    bad.entities.at("person.bb").values["n"] = integer(3);
    w.write_snapshot(bad);
    CHECK_EQ(read_bytes(dir / kSnapshotFile), fresh_bytes(t, bad));
}

}  // namespace

int main() {
    run("same_as_fresh", same_as_fresh);
    run("after_a_refusal", after_a_refusal);
    return test_result();
}
