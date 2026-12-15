// The create operation in the operation log (BRIEF-S6-02, design sections 8 and 9): one line,
// "t":"op" with "op":"create", holding the new entity's ID, its kind and every value it starts
// with, written byte for byte and read back exactly.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "engine/schema.hpp"
#include "engine/store.hpp"
#include "support.hpp"

using namespace engine;
using namespace save_test;

namespace {

const fs::path kSnapshotFile = "snapshot.json";
const fs::path kLogFile = "log.jsonl";

// ---- The brief's two lines ----

const std::string kIlseLine =
    R"({"t":"op","op":"create","entity":"person.ilse","kind":"person","values":{"attitude":0,"epithet":"the ferryman's widow","notes":"","pronoun":"she","voice":"slow and dry"}})";
const std::string kFerryDebtLine =
    R"({"t":"op","op":"create","entity":"promise.ferry_debt","kind":"promise","values":{"faded":false,"owed_to":{"ref":"character.marcus"},"witnesses":[{"ref":"character.wren"}],"words":"I will bring you the ferryman's ledger by the next new moon."}})";

const std::string kWords = "I will bring you the ferryman's ledger by the next new moon.";

LogRecord create(std::string id, std::string kind, std::map<std::string, Value> values) {
    LogRecord r;
    r.type = RecordType::Op;
    r.op.type = OpType::Create;
    r.op.entity = std::move(id);
    r.op.kind = std::move(kind);
    r.op.values = std::move(values);
    return r;
}

LogRecord ilse() {
    return create("person.ilse", "person",
                  {
                      {"attitude", integer(0)},
                      {"epithet", text("the ferryman's widow")},
                      {"notes", text("")},
                      {"pronoun", text("she")},
                      {"voice", text("slow and dry")},
                  });
}

LogRecord ferry_debt() {
    return create("promise.ferry_debt", "promise",
                  {
                      {"faded", boolean(false)},
                      {"owed_to", ref("character.marcus")},
                      {"witnesses", list({ref("character.wren")})},
                      {"words", text(kWords)},
                  });
}

// The two lines are exactly as the brief gives them, and read back as the Ops they came from.
void test_brief_lines() {
    TempDir t("brief_lines");
    const fs::path dir = t / "save";
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        w.append(ilse());
        w.append(ferry_debt());
        CHECK_EQ(w.log_lines(), std::size_t{2});
    }
    CHECK_EQ(read_bytes(dir / kLogFile), kIlseLine + "\n" + kFerryDebtLine + "\n");
    const LoadedSave loaded = load_save(dir);
    CHECK_EQ(loaded.records.size(), std::size_t{2});
    CHECK(loaded.records == (std::vector<LogRecord>{ilse(), ferry_debt()}));
    if (loaded.records.size() == 2) {
        const Op& read = loaded.records[0].op;
        CHECK(read == ilse().op);
        CHECK(read.type == OpType::Create);
        CHECK_EQ(read.entity, std::string("person.ilse"));
        CHECK_EQ(read.kind, std::string("person"));
        CHECK_EQ(read.value, std::string());
        CHECK(read.arg == Value{});
        CHECK(loaded.records[1].op == ferry_debt().op);
    }
}

// Every kind of value an entity can start with, an empty list and an empty text included, and a
// kind with no values at all, round-trip. Values are written by name in byte order.
void test_every_kind_of_value() {
    TempDir t("every_kind");
    const fs::path dir = t / "save";
    const std::int64_t high = std::numeric_limits<std::int64_t>::max();
    const std::int64_t low = std::numeric_limits<std::int64_t>::min();
    const std::string tricky = std::string("She said \"no\".\nThen: C:\\path\ttab \x01 ") +
                               std::string("a\0b", 3) + " \xC3\xA9 \xF0\x9F\x8E\xB2 end\r";
    const LogRecord everything = create(
        "thing.every_kind", "thing",
        {
            {"zero", integer(0)},
            {"negative", integer(-3)},
            {"high", integer(high)},
            {"low", integer(low)},
            {"yes", boolean(true)},
            {"no", boolean(false)},
            {"name", text("Ilse")},
            {"empty_text", text("")},
            {"tricky", text(tricky)},
            {"sire", ref("character.marcus")},
            {"refs", list({ref("character.wren"), ref("character.ash"), ref("character.wren")})},
            {"ints", list({integer(1), integer(-2), integer(high)})},
            {"texts", list({text("a"), text(""), text(tricky)})},
            {"flags", list({boolean(true), boolean(false)})},
            {"empty_list", list({})},
            {"Upper", integer(1)},
            {"empty_list_2", list({})},
        });
    const LogRecord nothing = create("fact.gate_open", "fact", {});
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        w.append(everything);
        w.append(nothing);
    }
    const std::string log = read_bytes(dir / kLogFile);
    const std::string first = log.substr(0, log.find('\n'));
    CHECK_EQ(first,
             std::string(R"({"t":"op","op":"create","entity":"thing.every_kind","kind":"thing","values":{)"
                         R"("Upper":1,"empty_list":[],"empty_list_2":[],"empty_text":"",)"
                         R"("flags":[true,false],"high":9223372036854775807,"ints":[1,-2,9223372036854775807],)"
                         R"("low":-9223372036854775808,"name":"Ilse","negative":-3,"no":false,)"
                         R"("refs":[{"ref":"character.wren"},{"ref":"character.ash"},{"ref":"character.wren"}],)"
                         R"("sire":{"ref":"character.marcus"},)"
                         R"("texts":["a","",)"
                         R"("She said \"no\".\nThen: C:\\path\ttab \u0001 a\u0000b )" "\xC3\xA9 \xF0\x9F\x8E\xB2" R"( end\r"],)"
                         R"("tricky":"She said \"no\".\nThen: C:\\path\ttab \u0001 a\u0000b )" "\xC3\xA9 \xF0\x9F\x8E\xB2" R"( end\r",)"
                         R"("yes":true,"zero":0}})"));
    CHECK_ENDS(log, "\n" R"({"t":"op","op":"create","entity":"fact.gate_open","kind":"fact","values":{}})" "\n");
    CHECK_EQ(std::count(log.begin(), log.end(), '\n'), std::ptrdiff_t{2});
    const LoadedSave loaded = load_save(dir);
    CHECK(loaded.records == (std::vector<LogRecord>{everything, nothing}));
}

// A malformed create line is refused in the reader's words, with its file and line.
void test_malformed_lines() {
    TempDir t("malformed");
    const fs::path dir = t / "save";
    { SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{}); }
    // A good create comes first, so each message names line 2.
    const std::string good = kIlseLine + "\n";
    const std::string not_a_value =
        R"( is not a value (an integer, a boolean, a string, {"ref": "<entity ID>"} or a list))";

    struct Case {
        std::string line;
        std::string message;
    };
    const Case cases[] = {
        // What a create must hold.
        {R"({"t":"op","op":"create","entity":"person.ilse","values":{}})", "field 'kind' is missing"},
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":"person"})", "field 'values' is missing"},
        {R"({"t":"op","op":"create","kind":"person","values":{}})", "field 'entity' is missing"},
        // What it may not hold.
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":"person","values":{},"value":"attitude"})",
         "unknown field 'value'"},
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":"person","values":{},"value":""})",
         "unknown field 'value'"},
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":"person","values":{},"arg":1})",
         "unknown field 'arg'"},
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":"person","values":{},"name":"ilse"})",
         "unknown field 'name'"},
        // Each field's type.
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":7,"values":{}})", "field 'kind' must be a string"},
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":null,"values":{}})", "field 'kind' must be a string"},
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":{"ref":"person"},"values":{}})",
         "field 'kind' must be a string"},
        {R"({"t":"op","op":"create","entity":["person.ilse"],"kind":"person","values":{}})",
         "field 'entity' must be a string"},
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":"person","values":[]})",
         "field 'values' must be an object"},
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":"person","values":[["attitude",0]]})",
         "field 'values' must be an object"},
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":"person","values":"attitude=0"})",
         "field 'values' must be an object"},
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":"person","values":null})",
         "field 'values' must be an object"},
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":"person","values":0})",
         "field 'values' must be an object"},
        // A value that cannot be read, worded as the snapshot's reader words it.
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":"person","values":{"attitude":0,"notes":null}})",
         "value 'notes': null" + not_a_value},
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":"person","values":{"attitude":1.5}})",
         "value 'attitude': 1.5" + not_a_value},
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":"person","values":{"ranks":[1,[2]]}})",
         "value 'ranks': a list cannot contain a list"},
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":"person","values":{"sire":{"ref":"x","id":"y"}}})",
         R"(value 'sire': an object value must be {"ref": "<entity ID>"})"},
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":"person","values":{"sire":{"ref":1}}})",
         R"(value 'sire': an object value must be {"ref": "<entity ID>"})"},
        {R"({"t":"op","op":"create","entity":"person.ilse","kind":"person","values":{"attitude":9223372036854775808}})",
         "value 'attitude': the integer 9223372036854775808 does not fit in 64 bits"},
        // The name of the operation is exact.
        {R"({"t":"op","op":"Create","entity":"person.ilse","kind":"person","values":{}})",
         "unknown operation 'Create'"},
        // The other four operations do not take a create's fields, and still need their own.
        {R"({"t":"op","op":"set","entity":"person.ilse","value":"attitude","arg":1,"kind":"person"})",
         "unknown field 'kind'"},
        {R"({"t":"op","op":"add","entity":"person.ilse","value":"ranks","arg":1,"values":{}})",
         "unknown field 'values'"},
        {R"({"t":"op","op":"adjust","entity":"person.ilse","kind":"person","values":{"attitude":1}})",
         "field 'value' is missing"},
        {R"({"t":"op","op":"remove","entity":"person.ilse","value":"ranks","values":{"ranks":1}})",
         "field 'arg' is missing"},
    };
    for (const Case& c : cases) {
        write_bytes(dir / kLogFile, good + c.line + "\n");
        CHECK_EQ(SAVE_ERROR(load_save(dir)), "log.jsonl line 2: " + c.message);
    }

    // The good line alone loads; so does a create whose values are not in byte order, read into order.
    write_bytes(dir / kLogFile, good);
    CHECK(load_save(dir).records == std::vector<LogRecord>{ilse()});
    write_bytes(dir / kLogFile,
                R"({"values":{"voice":"slow and dry","pronoun":"she","notes":"","epithet":"the ferryman's widow","attitude":0},)"
                R"("kind":"person","entity":"person.ilse","op":"create","t":"op"})" "\r\n");
    CHECK(load_save(dir).records == std::vector<LogRecord>{ilse()});
}

// A SaveWriter appends a create among the other records, also after the save is opened again, and
// load_save reads every one back. A made entity is in the snapshot like any authored one.
void test_writer_and_load() {
    TempDir t("writer");
    const fs::path dir = t / "save";
    const Entity marcus = entity("character.marcus", "character", {{"name", text("Marcus")}});
    const Entity wren = entity("character.wren", "character", {{"name", text("Wren")}});
    const Entity ilse_entity = entity("person.ilse", "person", ilse().op.values);
    const LogRecord warmer = op(OpType::Adjust, "person.ilse", "attitude", integer(1));
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), snapshot_of(0, {}, {marcus, wren}));
        w.append(player("Who is the woman by the ferry?", "character.wren"));
        w.append(ilse());
        w.append(warmer);
        w.append(narration("She gives her name as Ilse."));
        Entity warmed = ilse_entity;
        warmed.values["attitude"] = integer(1);
        w.write_snapshot(snapshot_of(4, Pcg32::State{1, 3}, {marcus, wren, warmed}));
    }
    {
        SaveWriter w = SaveWriter::open(dir);
        CHECK_EQ(w.log_lines(), std::size_t{4});
        w.append(ferry_debt());
        CHECK_EQ(w.log_lines(), std::size_t{5});
    }
    const std::vector<LogRecord> records = {
        player("Who is the woman by the ferry?", "character.wren"), ilse(), warmer,
        narration("She gives her name as Ilse."), ferry_debt(),
    };
    const LoadedSave loaded = load_save(dir);
    CHECK(loaded.records == records);
    CHECK_EQ(loaded.snapshot.log_position, std::size_t{4});
    CHECK(loaded.snapshot.entities.count("person.ilse") == 1);

    // The snapshot does not mark which entities were made in play: the log's create lines say so.
    const std::string snapshot = read_bytes(dir / kSnapshotFile);
    CHECK_CONTAINS(snapshot,
                   "    \"person.ilse\": {\n"
                   "      \"kind\": \"person\",\n"
                   "      \"values\": {\n"
                   "        \"attitude\": 1,\n"
                   R"(        "epithet": "the ferryman's widow",)" "\n");
    CHECK(snapshot.find("create") == std::string::npos);
    CHECK(snapshot.find("made") == std::string::npos);

    // An error in a create line names the file and the line.
    append_bytes(dir / kLogFile,
                 R"({"t":"op","op":"create","entity":"person.otto","kind":"person","values":[]})" "\n");
    CHECK_EQ(SAVE_ERROR(load_save(dir)), std::string("log.jsonl line 6: field 'values' must be an object"));
}

// A create that cannot be written is refused before anything is written, and the writer goes on.
void test_refused_writes() {
    TempDir t("refused");
    const fs::path dir = t / "save";
    SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
    w.append(ilse());
    const std::string log = read_bytes(dir / kLogFile);

    CHECK_EQ(SAVE_ERROR(w.append(create("person.otto", "person",
                                        {{"attitude", integer(0)}, {"ranks", list({integer(1), list({})})}}))),
             std::string("log.jsonl: cannot write: value 'ranks': a list cannot contain a list"));
    std::string message = SAVE_ERROR(w.append(create("person.otto", "person", {{"epithet", text("caf\xE9")}})));
    CHECK_STARTS(message, "log.jsonl: cannot write: ");
    CHECK_CONTAINS(message, "UTF-8");
    message = SAVE_ERROR(w.append(create("person.otto", "person", {{"epith\xFF", text("cafe")}})));
    CHECK_STARTS(message, "log.jsonl: cannot write: ");
    CHECK_CONTAINS(message, "UTF-8");
    message = SAVE_ERROR(w.append(create("person.otto", "pers\xC3", {})));
    CHECK_STARTS(message, "log.jsonl: cannot write: ");
    CHECK_EQ(w.log_lines(), std::size_t{1});
    CHECK_EQ(read_bytes(dir / kLogFile), log);

    w.append(ferry_debt());
    CHECK(load_save(dir).records == (std::vector<LogRecord>{ilse(), ferry_debt()}));
}

// A create has no `value` and no `arg`, and the other four operations no `kind` and no `values`:
// whatever those members hold is not written, and reads back empty.
void test_unused_members_not_written() {
    TempDir t("unused");
    const fs::path dir = t / "save";
    LogRecord made = ilse();
    made.op.value = "attitude";
    made.op.arg = integer(5);
    LogRecord set = op(OpType::Set, "person.ilse", "attitude", integer(1));
    set.op.kind = "person";
    set.op.values = {{"attitude", integer(2)}};
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        w.append(made);
        w.append(set);
    }
    CHECK_EQ(read_bytes(dir / kLogFile),
             kIlseLine + "\n" +
                 R"({"t":"op","op":"set","entity":"person.ilse","value":"attitude","arg":1})" "\n");
    CHECK(load_save(dir).records ==
          (std::vector<LogRecord>{ilse(), op(OpType::Set, "person.ilse", "attitude", integer(1))}));
}

// ---- With the store ----

ValueDecl declared(std::string name, ValueKind kind, std::optional<Value> default_value = std::nullopt) {
    ValueDecl d;
    d.name = std::move(name);
    d.kind = kind;
    d.default_value = std::move(default_value);
    return d;
}

KindSchema kind_of(std::string kind, std::vector<ValueDecl> decls) {
    KindSchema k;
    k.kind = std::move(kind);
    for (ValueDecl& d : decls) {
        k.order.push_back(d.name);
        std::string name = d.name;
        k.values.emplace(std::move(name), std::move(d));
    }
    return k;
}

// The schema the brief's two lines come from: a person with a pronoun and a voice, and a promise
// owed to one character and witnessed by others.
Schema ferry_schema() {
    ValueDecl attitude = declared("attitude", ValueKind::Integer, integer(0));
    attitude.min = -3;
    attitude.max = 3;
    ValueDecl witnesses = declared("witnesses", ValueKind::List, list({}));
    witnesses.items = ValueKind::Reference;
    ValueDecl words = declared("words", ValueKind::Text);
    words.max_length = 200;

    Schema s;
    s.kinds.emplace("character", kind_of("character", {declared("name", ValueKind::Text, text(""))}));
    KindSchema person = kind_of("person", {attitude, declared("epithet", ValueKind::Text),
                                           declared("notes", ValueKind::Text, text("")),
                                           declared("pronoun", ValueKind::Text, text("")),
                                           declared("voice", ValueKind::Text, text(""))});
    person.creatable = true;
    person.pronoun = "pronoun";
    person.voice = "voice";
    s.kinds.emplace("person", std::move(person));
    KindSchema promise = kind_of("promise", {declared("faded", ValueKind::Boolean, boolean(false)),
                                             declared("owed_to", ValueKind::Reference), witnesses, words});
    promise.fade = "faded";
    s.kinds.emplace("promise", std::move(promise));
    return s;
}

Store ferry_store() {
    Store store(ferry_schema());
    CHECK_EQ(store.insert(entity("character.marcus", "character", {{"name", text("Marcus")}})), std::string());
    CHECK_EQ(store.insert(entity("character.wren", "character", {{"name", text("Wren")}})), std::string());
    return store;
}

// A create made by the store's make_create, its defaults filled in, is written as the brief's
// line, and the line read back replays to the same state. The format reads values as they stand:
// the store, not the save, refuses one that breaks the schema.
void test_made_by_the_store() {
    TempDir t("store");
    const fs::path dir = t / "save";
    Store played = ferry_store();
    Op made_ilse;
    CHECK_EQ(played.make_create("person", "ilse",
                                {{"epithet", text("the ferryman's widow")},
                                 {"pronoun", text("she")},
                                 {"voice", text("slow and dry")}},
                                made_ilse),
             std::string());
    Op made_debt;
    CHECK_EQ(played.make_create("promise", "ferry_debt",
                                {{"owed_to", ref("character.marcus")},
                                 {"witnesses", list({ref("character.wren")})},
                                 {"words", text(kWords)}},
                                made_debt),
             std::string());
    CHECK(made_ilse == ilse().op);
    CHECK(made_debt == ferry_debt().op);
    CHECK_EQ(played.apply(made_ilse), std::string());
    CHECK_EQ(played.apply(made_debt), std::string());
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        LogRecord r;
        r.type = RecordType::Op;
        r.op = made_ilse;
        w.append(r);
        r.op = made_debt;
        w.append(r);
    }
    CHECK_EQ(read_bytes(dir / kLogFile), kIlseLine + "\n" + kFerryDebtLine + "\n");

    Store replayed = ferry_store();
    for (const LogRecord& r : load_save(dir).records) CHECK_EQ(replayed.apply(r.op), std::string());
    CHECK_EQ(replayed.digest(), played.digest());
    CHECK(replayed.find("person.ilse") != nullptr && *replayed.find("person.ilse") == *played.find("person.ilse"));
    CHECK(replayed.find("promise.ferry_debt") != nullptr &&
          *replayed.find("promise.ferry_debt") == *played.find("promise.ferry_debt"));

    // A line the format reads but the schema refuses: the store gives the reason on replay.
    write_bytes(dir / kLogFile,
                R"({"t":"op","op":"create","entity":"person.otto","kind":"person","values":{"attitude":9,"epithet":"the bargeman","notes":"","pronoun":"he","voice":"loud"}})" "\n"
                R"({"t":"op","op":"create","entity":"person.ilse","kind":"person","values":{"attitude":0,"epithet":"again","notes":"","pronoun":"she","voice":""}})" "\n");
    const LoadedSave refused = load_save(dir);
    CHECK_EQ(refused.records.size(), std::size_t{2});
    if (refused.records.size() == 2) {
        CHECK_EQ(replayed.apply(refused.records[0].op), std::string("person.otto: attitude: 9 is above the maximum 3"));
        CHECK_EQ(replayed.apply(refused.records[1].op), std::string("person.ilse: 'person.ilse' is already taken"));
    }
    CHECK_EQ(replayed.digest(), played.digest());
}

}  // namespace

int main() {
    run("brief_lines", test_brief_lines);
    run("every_kind_of_value", test_every_kind_of_value);
    run("malformed_lines", test_malformed_lines);
    run("writer_and_load", test_writer_and_load);
    run("refused_writes", test_refused_writes);
    run("unused_members_not_written", test_unused_members_not_written);
    run("made_by_the_store", test_made_by_the_store);
    return test_result();
}
