// app_table: apply() and allowed() alone (core/table.hpp), on messages written here as the engine
// writes them. No program is started.
#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>
#include <initializer_list>

#include "core/table.hpp"

using namespace app;
using namespace Qt::StringLiterals;

namespace {

QJsonObject json(const QByteArray& text) {
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(text, &error);
    if (!document.isObject()) {
        qFatal("not a JSON object: %s: %s", qPrintable(error.errorString()), text.constData());
    }
    return document.object();
}

// Applies `messages` in turn, and gives what the last of them changed.
Change apply_all(Table& table, std::initializer_list<QByteArray> messages) {
    Change last;
    for (const QByteArray& message : messages) last = apply(table, json(message));
    return last;
}

const QByteArray kReady =
    R"({"type":"ready","viewer":"character.ash","protocol":3,"experience":"The Mill",)"
    R"("scene":"scene.mill","continued":false,"players":["character.ash"],)"
    R"("budget":{"used":120,"ceiling":50000,"spent":false,"total":120},"digest":"00aa",)"
    R"("turn":0,"opening":false,"waiting":null,"status":[{"label":"Oil","text":"3"}]})";

const QByteArray kStart =
    R"({"type":"turn_start","viewer":"character.ash","turn":1,"player":"character.ash",)"
    R"("text":"I wait by the door."})";

QByteArray opening_ready() {
    return QByteArray(kReady).replace(R"("opening":false)", R"("opening":true)");
}

QByteArray waiting_ready(const QByteArray& waiting) {
    return QByteArray(kReady)
        .replace(R"("waiting":null)", R"("waiting":)" + waiting)
        .replace(R"("turn":0)", R"("turn":6)")
        .replace(R"("continued":false)", R"("continued":true)");
}

QByteArray piece(int reply, const QByteArray& text) {
    return R"({"type":"text","viewer":"character.ash","reply":)" + QByteArray::number(reply)
           + R"(,"text":")" + text + R"("})";
}

QByteArray turn_end(const QByteArray& narration, bool put_back = false, bool spent = false) {
    return R"({"type":"turn_end","viewer":"character.ash","turn":1,"narration":")" + narration
           + R"(","budget":{"used":900,"ceiling":50000,"spent":)" + (spent ? "true" : "false")
           + R"(,"total":1900},"digest":"00bb","put_back":)" + (put_back ? "true" : "false")
           + R"(,"usage":[],"flags":0,"status":[{"label":"Oil","text":"2"}]})";
}

// What `allowed` permits, in one word: s(ay), r(etry), c(lose), l(eave).
QString permits(const Table& table) {
    const Allowed may = allowed(table);
    QString word;
    if (may.say) word += u's';
    if (may.retry) word += u'r';
    if (may.close) word += u'c';
    if (may.leave) word += u'l';
    return word;
}

// The items of the last entry, each as its kind's letter and its words.
QStringList items(const Table& table) {
    QStringList list;
    for (const Item& item : table.story.last().items) {
        switch (item.kind) {
            case Item::Kind::Narration:
                list << u"N"_s + QString::number(item.reply) + u":"_s + item.text;
                break;
            case Item::Kind::Action:
                list << u"A:"_s + item.name;
                break;
            case Item::Kind::Whisper:
                list << u"W:"_s + item.text;
                break;
            case Item::Kind::Notice:
                list << u"!"_s + item.name + u":"_s + item.text;
                break;
        }
    }
    return list;
}

}  // namespace

class TableTest : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void the_start();
    void a_turn_that_waits_at_the_start_data();
    void a_turn_that_waits_at_the_start();
    void values();
    void narration();
    void actions_whispers_and_notices();
    void a_turn_put_back_data();
    void a_turn_put_back();
    void a_closing();
    void the_ceiling();
    void large_numbers();
    void what_it_does_not_know_data();
    void what_it_does_not_know();
    void what_is_missing_data();
    void what_is_missing();
    void while_finishing();
    void what_changed();
};

void TableTest::the_start() {
    Table table;
    QCOMPARE(table.state, State::NotRunning);
    QCOMPARE(permits(table), u""_s);

    table.state = State::Starting;
    QCOMPARE(permits(table), u"l"_s);

    apply_all(table, {kReady});
    QCOMPARE(table.state, State::WaitingForLine);
    QCOMPARE(permits(table), u"scl"_s);
    QCOMPARE(table.experience, u"The Mill"_s);
    QCOMPARE(table.players, QStringList{u"character.ash"_s});
    QCOMPARE(table.continued, false);
    QCOMPARE(table.digest, u"00aa"_s);
    QCOMPARE(table.budget.used, 120);
    QCOMPARE(table.budget.ceiling, std::optional<qint64>(50000));
    QCOMPARE(table.budget.spent, false);
    QCOMPARE(table.budget.total, std::optional<qint64>(120));
    QCOMPARE(table.status.size(), 1);
    QCOMPARE(table.status[0].label, u"Oil"_s);
    QCOMPARE(table.status[0].text, u"3"_s);
    QVERIFY(table.story.isEmpty());

    Table opening;
    opening.state = State::Starting;
    apply_all(opening, {opening_ready()});
    QCOMPARE(opening.state, State::Playing);
    QCOMPARE(permits(opening), u"l"_s);
    QVERIFY(opening.story.isEmpty());
    apply_all(opening, {R"({"type":"opening","viewer":"character.ash","turn":1})"});
    QCOMPARE(opening.state, State::Playing);
    QCOMPARE(opening.story.size(), 1);
    QCOMPARE(opening.story[0].kind, Entry::Kind::Opening);
    QCOMPARE(opening.story[0].turn, std::optional<qint64>(1));

    // No ceiling, and an engine that does not say what the whole save has used.
    Table unlimited;
    apply_all(unlimited, {R"({"type":"ready","budget":{"used":5,"ceiling":null,"spent":false}})"});
    QCOMPARE(unlimited.budget.used, 5);
    QVERIFY(!unlimited.budget.ceiling);
    QVERIFY(!unlimited.budget.total);
}

void TableTest::a_turn_that_waits_at_the_start_data() {
    QTest::addColumn<QByteArray>("waiting");
    QTest::addColumn<bool>("closing");
    QTest::newRow("a turn") << QByteArray(
        R"({"kind":"turn","player":"character.ash","text":"I wait by the door."})") << false;
    QTest::newRow("a closing") << QByteArray(R"({"kind":"closing"})") << true;
}

void TableTest::a_turn_that_waits_at_the_start() {
    QFETCH(QByteArray, waiting);
    QFETCH(bool, closing);
    Table table;
    table.state = State::Starting;
    const Change change = apply_all(table, {waiting_ready(waiting)});
    QCOMPARE(change.story_from, 0);
    QCOMPARE(table.state, State::TurnWaits);
    QCOMPARE(permits(table), u"srcl"_s);
    QCOMPARE(table.continued, true);
    QCOMPARE(table.story.size(), 1);
    const Entry entry = table.story[0];
    QCOMPARE(entry.kind, closing ? Entry::Kind::Closing : Entry::Kind::Turn);
    QCOMPARE(entry.status, Entry::Status::PutBack);
    QCOMPARE(entry.turn, std::optional<qint64>(7));
    QCOMPARE(entry.player, closing ? QString() : u"character.ash"_s);
    QCOMPARE(entry.line, closing ? QString() : u"I wait by the door."_s);
    QVERIFY(entry.items.isEmpty());

    // The engine started again on the same save: the story shows the turn already.
    const Change again = apply_all(table, {waiting_ready(waiting)});
    QCOMPARE(again.story_from, -1);
    QCOMPARE(table.story.size(), 1);

    // A story that ends otherwise gets it.
    table.story[0].status = Entry::Status::CutOff;
    apply_all(table, {waiting_ready(waiting)});
    QCOMPARE(table.story.size(), 2);
    QCOMPARE(table.story[1].status, Entry::Status::PutBack);
}

void TableTest::values() {
    Table table;
    const Change all = apply_all(table, {
        R"({"type":"state","viewer":"character.ash","entities":{)"
        R"("character.ash":{"name":"Ash","oil":3,"bag":["thing.rope"]},)"
        R"("scene.mill":{"lit":false}}})",
    });
    QVERIFY(all.values);
    QVERIFY(!all.rest);
    QCOMPARE(all.story_from, -1);
    QCOMPARE(table.values.size(), 2);
    QCOMPARE(table.values[u"character.ash"_s][u"oil"_s].toInteger(), 3);
    QCOMPARE(table.values[u"character.ash"_s][u"bag"_s].toArray().size(), 1);

    const Change one = apply_all(table, {
        R"({"type":"change","entity":"character.ash","value":"oil","to":2})",
    });
    QVERIFY(one.values);
    QVERIFY(!one.rest);
    QCOMPARE(one.story_from, -1);
    QCOMPARE(table.values[u"character.ash"_s][u"oil"_s].toInteger(), 2);
    QCOMPARE(table.values[u"character.ash"_s][u"name"_s].toString(), u"Ash"_s);

    // An entity made in play is first heard of in a change.
    apply_all(table, {
        R"({"type":"change","entity":"thing.lamp","value":"lit","to":true})",
    });
    QCOMPARE(table.values.size(), 3);
    QCOMPARE(table.values[u"thing.lamp"_s][u"lit"_s], QJsonValue(true));

    apply_all(table, {R"({"type":"state","entities":{"scene.mill":{"lit":true}}})"});
    QCOMPARE(table.values.size(), 1);
    QCOMPARE(table.values[u"scene.mill"_s].size(), 1);
    QCOMPARE(table.values[u"scene.mill"_s][u"lit"_s], QJsonValue(true));
}

void TableTest::narration() {
    Table table;
    apply_all(table, {
        kReady, kStart, piece(2, "The door "), piece(2, "opens."), piece(3, "Rain."),
    });
    QCOMPARE(items(table), (QStringList{u"N2:The door opens."_s, u"N3:Rain."_s}));

    // A discard takes its own reply and no other, and one with nothing to take does nothing.
    apply_all(table, {R"({"type":"discard","viewer":"character.ash","reply":3})"});
    QCOMPARE(items(table), QStringList{u"N2:The door opens."_s});
    const Change none = apply_all(table, {R"({"type":"discard","reply":3})"});
    QCOMPARE(none.story_from, -1);
    QCOMPARE(items(table), QStringList{u"N2:The door opens."_s});

    // The whole takes the place of the pieces, wherever they stood.
    apply_all(table, {
        R"({"type":"whisper","viewer":"character.ash","text":"It was never locked."})",
        piece(4, "A step."),
        turn_end(R"(The door opens.\n\nA step.)"),
    });
    QCOMPARE(items(table), (QStringList{u"N0:The door opens.\n\nA step."_s,
                                        u"W:It was never locked."_s}));
    QCOMPARE(table.story[0].status, Entry::Status::Played);
    QCOMPARE(table.state, State::WaitingForLine);
    QCOMPARE(table.digest, u"00bb"_s);
    QCOMPARE(table.budget.used, 900);
    QCOMPARE(table.budget.total, std::optional<qint64>(1900));
    QCOMPARE(table.status[0].text, u"2"_s);

    // With no piece before it, the narration goes at the end.
    Table whole;
    apply_all(whole, {
        kReady, kStart, R"({"type":"whisper","viewer":"character.ash","text":"Hush."})",
        turn_end("Nothing stirs."),
    });
    QCOMPARE(items(whole), (QStringList{u"W:Hush."_s, u"N0:Nothing stirs."_s}));

    // A turn that ends with no narration leaves none.
    Table silent;
    apply_all(silent, {kReady, kStart, piece(1, "The"), turn_end("")});
    QVERIFY(silent.story[0].items.isEmpty());
    QCOMPARE(silent.story[0].status, Entry::Status::Played);
}

void TableTest::actions_whispers_and_notices() {
    Table table;
    apply_all(table, {
        kReady, kStart,
        R"({"type":"action","viewer":"character.ash","name":"action.climb",)"
        R"("args":{"difficulty":12,"with":["thing.rope"]},"result":{"passed":true},)"
        R"("rolls":[{"sides":20,"tag":"climb","dice":[17]},{"sides":6,"tag":"","dice":[2,5,2]}]})",
        R"({"type":"action","name":"action.wait","args":{},"result":null,"rolls":[]})",
        R"({"type":"action","name":"action.dawn","args":{},"result":[],"rolls":[]})",
        R"({"type":"whisper","viewer":"character.ash","text":"<b>Not</b> bold."})",
        R"({"type":"notice","kind":"a_kind_of_tomorrow","text":"The tide turns."})",
    });
    QCOMPARE(items(table), (QStringList{u"A:action.climb"_s, u"A:action.wait"_s, u"A:action.dawn"_s,
                                        u"W:<b>Not</b> bold."_s,
                                        u"!a_kind_of_tomorrow:The tide turns."_s}));
    const QList<Item>& items = table.story[0].items;
    QCOMPARE(items[0].args[u"difficulty"_s].toInteger(), 12);
    QCOMPARE(items[0].result[u"passed"_s], QJsonValue(true));
    QCOMPARE(items[0].rolls.size(), 2);
    QCOMPARE(items[0].rolls[0].sides, 20);
    QCOMPARE(items[0].rolls[0].tag, u"climb"_s);
    QCOMPARE(items[0].rolls[0].dice, QList<qint64>{17});
    QCOMPARE(items[0].rolls[1].sides, 6);
    QCOMPARE(items[0].rolls[1].tag, u""_s);
    QCOMPARE(items[0].rolls[1].dice, (QList<qint64>{2, 5, 2}));
    QVERIFY(items[1].rolls.isEmpty());
    QVERIFY(items[1].result.isNull());
    QCOMPARE(items[2].result, QJsonValue(QJsonArray()));
}

void TableTest::a_turn_put_back_data() {
    QTest::addColumn<QByteArray>("start");
    QTest::addColumn<QString>("permitted");
    QTest::newRow("a turn") << kStart << u"srcl"_s;
    QTest::newRow("an opening")
        << QByteArray(R"({"type":"opening","viewer":"character.ash","turn":1})") << u"rl"_s;
    QTest::newRow("a closing")
        << QByteArray(R"({"type":"closing","viewer":"character.ash","turn":1})") << u"srcl"_s;
}

void TableTest::a_turn_put_back() {
    QFETCH(QByteArray, start);
    QFETCH(QString, permitted);
    const QByteArray die =
        R"({"type":"action","viewer":"character.ash","name":"action.dusk","args":{},"result":null,)"
        R"("rolls":[{"sides":6,"tag":"oil","dice":[4]}]})";
    Table table;
    apply_all(table, {
        kReady, start, die,
        R"({"type":"whisper","viewer":"character.ash","text":"Hush."})",
        piece(2, "The light"),
        R"({"type":"discard","viewer":"character.ash","reply":2})",
        R"({"type":"notice","kind":"model_unreachable","text":"Timed out."})",
        turn_end("", true),
        R"({"type":"state","viewer":"character.ash","entities":{"character.ash":{"oil":3}}})",
    });
    // What the player has read stays, and so does why.
    QCOMPARE(items(table), (QStringList{u"A:action.dusk"_s, u"W:Hush."_s,
                                        u"!model_unreachable:Timed out."_s}));
    QCOMPARE(table.story[0].status, Entry::Status::PutBack);
    QCOMPARE(table.values[u"character.ash"_s][u"oil"_s].toInteger(), 3);
    QCOMPARE(table.state, State::TurnWaits);
    QCOMPARE(permits(table), permitted);

    // Played again, it takes its own place.
    Table again = table;
    const Change change = apply_all(again, {start});
    QCOMPARE(change.story_from, 0);
    QCOMPARE(again.state, State::Playing);
    QCOMPARE(permits(again), u"l"_s);
    QCOMPARE(again.story.size(), 1);
    QCOMPARE(again.story[0].status, Entry::Status::Playing);
    QVERIFY(again.story[0].items.isEmpty());

    // Another line, or the same line from another player, leaves it where it is.
    const QByteArray another_line = QByteArray(kStart).replace("I wait", "I knock");
    const QByteArray another_player = QByteArray(kStart).replace("character.ash", "character.wren");
    for (const QByteArray& other : {another_line, another_player}) {
        Table on = table;
        const Change added = apply_all(on, {other});
        QCOMPARE(added.story_from, 1);
        QCOMPARE(on.story.size(), 2);
        QCOMPARE(on.story[0].status, Entry::Status::PutBack);
        QCOMPARE(on.story[1].status, Entry::Status::Playing);
    }
}

void TableTest::a_closing() {
    Table table;
    apply_all(table, {
        kReady, R"({"type":"closing","viewer":"character.ash","turn":4})", piece(2, "Dawn."),
        turn_end("Dawn."),
    });
    QCOMPARE(table.story[0].kind, Entry::Kind::Closing);
    QCOMPARE(table.story[0].turn, std::optional<qint64>(4));
    QCOMPARE(table.story[0].status, Entry::Status::Played);
    QCOMPARE(table.state, State::Finishing);
    QCOMPARE(permits(table), u""_s);

    // One with no turn of its own is over at once.
    Table short_one;
    apply_all(short_one, {kReady, R"({"type":"closing","viewer":"character.ash","turn":null})"});
    QCOMPARE(short_one.story[0].kind, Entry::Kind::Closing);
    QCOMPARE(short_one.story[0].status, Entry::Status::Played);
    QVERIFY(!short_one.story[0].turn);
    QCOMPARE(short_one.state, State::Finishing);
}

void TableTest::the_ceiling() {
    Table table;
    apply_all(table, {kReady, kStart, turn_end("Enough.", false, true)});
    QVERIFY(table.budget.spent);
    QCOMPARE(table.state, State::WaitingForLine);
    QCOMPARE(permits(table), u"cl"_s);

    // A turn that waits can be tried again, and the session closed.
    apply_all(table, {kStart, turn_end("", true, true)});
    QCOMPARE(permits(table), u"rcl"_s);

    // Nothing can be closed before the session's opening has been played.
    Table opening;
    apply_all(opening, {
        opening_ready(), R"({"type":"opening","turn":1})", turn_end("", true, true),
    });
    QCOMPARE(permits(opening), u"rl"_s);

    // A higher ceiling lifts it.
    apply_all(table, {kReady});
    QCOMPARE(permits(table), u"scl"_s);
}

void TableTest::large_numbers() {
    // 2^53 + 1 and the largest there is: neither survives as a double.
    constexpr qint64 kOdd = 9007199254740993;
    constexpr qint64 kLargest = 9223372036854775807;
    Table table;
    apply_all(table, {
        kReady, kStart,
        R"({"type":"change","entity":"character.ash","value":"debt","to":9007199254740993})",
        R"({"type":"action","name":"action.count","args":{"n":9007199254740993},)"
        R"("result":9223372036854775807,)"
        R"("rolls":[{"sides":9007199254740993,"dice":[9007199254740993]}]})",
        R"({"type":"turn_end","budget":{"used":9007199254740993,"ceiling":9223372036854775807}})",
    });
    QCOMPARE(table.values[u"character.ash"_s][u"debt"_s].toInteger(), kOdd);
    const Item& item = table.story[0].items[0];
    QCOMPARE(item.args[u"n"_s].toInteger(), kOdd);
    QCOMPARE(item.result.toInteger(), kLargest);
    QCOMPARE(item.rolls[0].sides, kOdd);
    QCOMPARE(item.rolls[0].dice, QList<qint64>{kOdd});
    QCOMPARE(table.budget.used, kOdd);
    QCOMPARE(table.budget.ceiling, std::optional<qint64>(kLargest));
}

void TableTest::what_it_does_not_know_data() {
    QTest::addColumn<QByteArray>("message");
    QTest::newRow("a type of tomorrow") << QByteArray(R"({"type":"weather","text":"Rain."})");
    QTest::newRow("no type") << QByteArray(R"({"text":"Rain."})");
    QTest::newRow("a type that is no text") << QByteArray(R"({"type":7,"text":"Rain."})");
    QTest::newRow("nothing") << QByteArray("{}");
    // Session's to handle, or for a later stage of the app.
    QTest::newRow("error") << QByteArray(R"({"type":"error","kind":"failed","text":"No."})");
    QTest::newRow("flag") << QByteArray(
        R"({"type":"flag","turn":1,"kind":"possible_leak","words":["mill"]})");
    QTest::newRow("correction") << QByteArray(
        R"({"type":"correction","turn":1,"by":"character.ash","note":"No."})");
    QTest::newRow("turn_replaced") << QByteArray(
        R"({"type":"turn_replaced","viewer":"character.ash","turn":1,"by":"character.ash",)"
        R"("note":"No.","player":"character.ash","text":"I knock."})");
}

void TableTest::what_it_does_not_know() {
    QFETCH(QByteArray, message);
    Table table;
    apply_all(table, {
        kReady, kStart, R"({"type":"summarising","viewer":"character.ash","turns":4})",
    });
    QVERIFY(table.summarising);
    const Change change = apply_all(table, {message});
    QCOMPARE(change.story_from, -1);
    QVERIFY(!change.values);
    QVERIFY(!change.rest);
    QVERIFY(table.summarising);
    QCOMPARE(table.story.size(), 1);
    QVERIFY(table.story[0].items.isEmpty());
    QCOMPARE(table.state, State::Playing);

    // A field it does not know changes nothing either.
    apply_all(table, {
        R"({"type":"text","reply":1,"text":"Rain.","colour":{"deep":[1]}})",
    });
    QCOMPARE(items(table), QStringList{u"N1:Rain."_s});
}

void TableTest::what_is_missing_data() {
    QTest::addColumn<QByteArray>("message");
    for (const char* const type :
         {"text", "discard", "action", "whisper", "notice", "change", "state"}) {
        QTest::addRow("%s, bare", type) << QByteArray(R"({"type":")") + type + R"("})";
        // Every field any of them has, each of a kind it never is.
        QTest::addRow("%s, of the wrong kinds", type)
            << QByteArray(R"({"type":")") + type
                   + R"(","reply":"one","text":[1],"name":3,"args":4,"rolls":"many","kind":{},)"
                     R"("entity":null,"value":false,"to":1,"entities":[1,2]})";
    }
    QTest::newRow("text of no reply") << QByteArray(R"({"type":"text","reply":0,"text":"Rain."})");
    QTest::newRow("text of half a reply")
        << QByteArray(R"({"type":"text","reply":1.5,"text":"Rain."})");
    QTest::newRow("a change to nothing") << QByteArray(
        R"({"type":"change","entity":"character.ash","value":"oil"})");
}

void TableTest::what_is_missing() {
    QFETCH(QByteArray, message);
    // Before anything, too, when there is no entry for it to belong to.
    Table empty;
    apply_all(empty, {message});
    QCOMPARE(empty.state, State::NotRunning);
    QVERIFY(empty.story.isEmpty());
    QVERIFY(empty.values.isEmpty());

    Table table;
    apply_all(table, {
        kReady, R"({"type":"state","entities":{"character.ash":{"oil":3}}})", kStart,
        piece(1, "Rain."),
    });
    const Change change = apply_all(table, {message});
    QCOMPARE(change.story_from, -1);
    QVERIFY(!change.values);
    QCOMPARE(items(table), QStringList{u"N1:Rain."_s});
    QCOMPARE(table.values.size(), 1);
    QCOMPARE(table.values[u"character.ash"_s][u"oil"_s].toInteger(), 3);
    QCOMPARE(table.state, State::Playing);

    // The messages that move the session on do so with whatever they hold, and lose nothing else.
    apply_all(table, {R"({"type":"turn_end"})"});
    QCOMPARE(table.state, State::WaitingForLine);
    QCOMPARE(table.story[0].status, Entry::Status::Played);
    QCOMPARE(items(table), QStringList{u"N1:Rain."_s});
    QCOMPARE(table.digest, u"00aa"_s);
    QCOMPARE(table.budget.used, 120);
    QCOMPARE(table.status.size(), 1);
    apply_all(table, {
        R"({"type":"ready","experience":1,"players":"all","continued":"no","status":{"label":1},)"
        R"("budget":[],"digest":2,"opening":"soon","waiting":"yes","turn":"last"})",
        R"({"type":"turn_start","turn":"two","player":2,"text":2})",
        R"({"type":"action","name":"action.climb","rolls":[7,{"sides":6},{"dice":[1]},)"
        R"({"sides":6,"dice":[1,"two"]},{"sides":6,"dice":[3]}]})",
        R"({"type":"turn_end","narration":7,)"
        R"("status":[7,{"label":"Oil"},{"label":"Lamp","text":"lit"}],)"
        R"("budget":{"used":"much","ceiling":"high","spent":"no","total":{}}})",
    });
    QCOMPARE(table.experience, u"The Mill"_s);
    QCOMPARE(table.players, QStringList{u"character.ash"_s});
    QCOMPARE(table.story.size(), 2);
    QVERIFY(!table.story[1].turn);
    QCOMPARE(table.story[1].items[0].rolls.size(), 1);
    QCOMPARE(table.story[1].items[0].rolls[0].dice, QList<qint64>{3});
    QCOMPARE(table.status.size(), 1);
    QCOMPARE(table.status[0].label, u"Lamp"_s);
    QCOMPARE(table.budget.used, 120);
    QCOMPARE(table.budget.ceiling, std::optional<qint64>(50000));
    QCOMPARE(table.budget.total, std::optional<qint64>(120));
}

void TableTest::while_finishing() {
    // The user left during a turn: its end still comes, and nothing can be sent after it.
    for (const bool put_back : {false, true}) {
        Table table;
        apply_all(table, {kReady, kStart});
        table.state = State::Finishing;
        apply_all(table, {piece(1, "Rain."), turn_end(put_back ? "" : "Rain.", put_back)});
        QCOMPARE(table.state, State::Finishing);
        QCOMPARE(permits(table), u""_s);
        QCOMPARE(table.story[0].status, put_back ? Entry::Status::PutBack : Entry::Status::Played);
    }
    Table ended;
    ended.state = State::Ended;
    QCOMPARE(permits(ended), u""_s);
}

void TableTest::what_changed() {
    Table table;
    const auto changed = [&table](const QByteArray& message) {
        const Change change = apply(table, json(message));
        return QString::number(change.story_from) + (change.values ? u" values"_s : QString())
               + (change.rest ? u" rest"_s : QString());
    };
    QCOMPARE(changed(kReady), u"-1 rest"_s);
    QCOMPARE(changed(R"({"type":"state","entities":{}})"), u"-1 values"_s);
    QCOMPARE(changed(kStart), u"0 rest"_s);
    QCOMPARE(changed(piece(1, "Rain.")), u"0"_s);
    QCOMPARE(changed(turn_end("Rain.")), u"0 rest"_s);
    QCOMPARE(changed(kStart), u"1 rest"_s);
    QCOMPARE(changed(R"({"type":"summarising","turns":4})"), u"-1 rest"_s);
    QVERIFY(table.summarising);
    // Whatever comes next says that the summary is over.
    QCOMPARE(changed(R"({"type":"change","entity":"a.b","value":"c","to":1})"),
             u"-1 values rest"_s);
    QVERIFY(!table.summarising);
    QCOMPARE(changed(R"({"type":"whisper","text":"Hush."})"), u"1"_s);
    QCOMPARE(changed(R"({"type":"notice","kind":"refused","text":"No."})"), u"1"_s);
    QCOMPARE(changed(R"({"type":"action","name":"action.wait"})"), u"1"_s);
    QCOMPARE(changed(piece(2, "More.")), u"1"_s);
    QCOMPARE(changed(R"({"type":"discard","reply":2})"), u"1"_s);
    QCOMPARE(changed(turn_end("", true)), u"1 rest"_s);
    QCOMPARE(changed(R"({"type":"closing","turn":null})"), u"2 rest"_s);
}

QTEST_GUILESS_MAIN(TableTest)
#include "table_test.moc"
