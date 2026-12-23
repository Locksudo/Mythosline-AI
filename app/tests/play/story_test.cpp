// app_story: the story as it is drawn (screens/story_view.hpp), from entries made here, on the
// offscreen display.
#include <QApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QPalette>
#include <QScrollBar>
#include <QTest>
#include <QTextBlock>
#include <QTextFragment>

#include "screens/story_view.hpp"

using namespace app;
using namespace Qt::StringLiterals;

namespace {

Item narration(const QString& text, qint64 reply = 0) {
    Item item;
    item.text = text;
    item.reply = reply;
    return item;
}

Item whisper(const QString& text) {
    Item item;
    item.kind = Item::Kind::Whisper;
    item.text = text;
    return item;
}

Item notice(const QString& text) {
    Item item;
    item.kind = Item::Kind::Notice;
    item.name = u"cut_short"_s;
    item.text = text;
    return item;
}

Item action(const QString& name, const QList<Roll>& rolls, const QJsonObject& args = {},
            const QJsonValue& result = QJsonArray()) {
    Item item;
    item.kind = Item::Kind::Action;
    item.name = name;
    item.rolls = rolls;
    item.args = args;
    item.result = result;
    return item;
}

// The check that BRIEF-AP1-04 draws.
Item check() {
    return action(u"action.check"_s, {{10, u"normal"_s, {7, 2, 9}}, {10, u"hunger"_s, {6, 4}}},
                  {{u"pool"_s, QJsonArray{u"attribute.charisma"_s, u"skill.persuasion"_s}},
                   {u"difficulty"_s, 2}},
                  QJsonObject{{u"passed"_s, true}, {u"successes"_s, 3}});
}

const QString kCheck = u"[action.check: normal 7 2 9; hunger 6 4]"_s;
const QString kCheckOpen = kCheck + u"\n"
                                    "    Asked with: difficulty 2\n"
                                    "    Asked with: pool attribute.charisma, skill.persuasion\n"
                                    "    Result: passed yes\n"
                                    "    Result: successes 3"_s;

Entry turn(const QString& line, const QList<Item>& items,
           Entry::Status status = Entry::Status::Played) {
    Entry entry;
    entry.line = line;
    entry.items = items;
    entry.status = status;
    return entry;
}

Entry other(Entry::Kind kind, const QList<Item>& items,
            Entry::Status status = Entry::Status::Played) {
    Entry entry = turn({}, items, status);
    entry.kind = kind;
    return entry;
}

// A story that is longer than the view is tall.
QList<Entry> long_story(int turns = 12) {
    QList<Entry> story;
    for (int i = 1; i <= turns; ++i) {
        story << turn(
            u"I go on, for the %1th time."_s.arg(i),
            {narration(u"The road goes on as well, past the mill.\nThe mill is dark."_s)});
    }
    return story;
}

// A view that keeps count of what it is asked to load.
class Watched : public StoryView {
public:
    QVariant loadResource(int type, const QUrl& name) override {
        ++asked;
        return StoryView::loadResource(type, name);
    }
    int asked = 0;
};

// Every piece of text in one format, with the format: a link's address, or its colour.
QStringList formats(const StoryView& view) {
    QStringList all;
    for (QTextBlock block = view.document()->begin(); block.isValid(); block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextCharFormat format = it.fragment().charFormat();
            const QBrush colour = format.foreground();
            all << it.fragment().text() + u" / "_s + format.anchorHref() + u" / "_s
                       + (colour.style() == Qt::NoBrush ? QString()
                                                        : colour.color().name(QColor::HexArgb));
        }
    }
    return all;
}

QString selected(const StoryView& view) {
    return view.textCursor().selectedText().replace(QChar::ParagraphSeparator, u'\n');
}

void select(StoryView& view, const QString& words) {
    const QTextCursor found = view.document()->find(words);
    QVERIFY2(!found.isNull(), qPrintable(words));
    view.setTextCursor(found);
}

// Clicks in the middle of `words`.
void click(StoryView& view, const QString& words) {
    QTextCursor place = view.document()->find(words);
    QVERIFY2(!place.isNull(), qPrintable(words));
    place.setPosition(place.selectionStart() + int(words.size()) / 2);
    view.setTextCursor(place);  // which brings it into view
    QTest::mouseClick(view.viewport(), Qt::LeftButton, {}, view.cursorRect(place).center());
}

bool at_end(const StoryView& view) {
    return view.verticalScrollBar()->value() == view.verticalScrollBar()->maximum();
}

// The words at the top of the view.
QString at_top(const StoryView& view) {
    return view.cursorForPosition({0, 0}).block().text();
}

}  // namespace

class StoryTest : public QObject {
    Q_OBJECT

    static void show(StoryView& view, const QSize& size = {600, 200}) {
        view.resize(size);
        view.show();
        view.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&view));
    }

private Q_SLOTS:
    void draws_each_kind_and_status_data() {
        QTest::addColumn<QList<Entry>>("story");
        QTest::addColumn<QString>("text");
        using Status = Entry::Status;
        using Kind = Entry::Kind;
        const auto row = [](const char* name, const QList<Entry>& story, const QString& text) {
            QTest::newRow(name) << story << text;
        };
        row("nothing", {}, QString());
        row("a turn", {turn(u"I ask politely."_s, {check(), narration(u"\"Go on in.\""_s)})},
            u"You: I ask politely.\n"_s + kCheck + u"\n\"Go on in.\"\n"_s);
        row("two turns", {turn(u"One."_s, {narration(u"Rain."_s)}), turn(u"Two."_s, {})},
            u"You: One.\nRain.\n\nYou: Two.\n"_s);
        row("lines in a line", {turn(u"One.\nTwo."_s, {narration(u"Rain.\n\nMore rain."_s)})},
            u"You: One.\nTwo.\nRain.\n\nMore rain.\n"_s);
        row("a whisper and a notice",
            {turn(u"I listen."_s, {whisper(u"It is your name."_s), notice(u"Cut short."_s)})},
            u"You: I listen.\nWhispered to you: It is your name.\n[Cut short.]\n"_s);
        row("an opening and a closing",
            {other(Kind::Opening, {narration(u"Dusk."_s)}),
             other(Kind::Closing, {narration(u"Dawn."_s)})},
            u"Dusk.\n\nDawn.\n"_s);
        row("an opening with nothing yet", {other(Kind::Opening, {}, Status::Playing)}, QString());
        row("an opening with nothing, and a turn", {other(Kind::Opening, {}), turn(u"One."_s, {})},
            u"You: One.\n"_s);
        row("nothing between two turns",
            {turn(u"One."_s, {}), other(Kind::Closing, {}), turn(u"Two."_s, {narration({})})},
            u"You: One.\n\nYou: Two.\n"_s);
        row("still playing", {turn(u"One."_s, {narration(u"Ra"_s, 1)}, Status::Playing)},
            u"You: One.\nRa\n"_s);
        row("put back", {turn(u"One."_s, {check(), notice(u"No answer."_s)}, Status::PutBack)},
            u"You: One.\n"_s + kCheck
                + u"\n[No answer.]\n[Not played: nothing in this turn counts.]\n"_s);
        row("an opening put back", {other(Kind::Opening, {}, Status::PutBack)},
            u"[Not played: nothing in this turn counts.]\n"_s);
        row("cut off", {turn(u"One."_s, {narration(u"Ra"_s, 1)}, Status::CutOff)},
            u"You: One.\nRa\n[The engine stopped before this turn was finished.]\n"_s);
        row("dice",
            {turn(u"One."_s,
                  {action(u"action.rest"_s, {}), action(u"action.oil"_s, {{6, {}, {4}}}),
                   action(u"action.climb"_s, {{20, u"climb"_s, {17}}, {4, {}, {1, 2}}})})},
            u"You: One.\n[action.rest]\n[action.oil: 4]\n[action.climb: climb 17; 1 2]\n"_s);
    }
    void draws_each_kind_and_status() {
        QFETCH(QList<Entry>, story);
        QFETCH(QString, text);
        StoryView view;
        view.show_story(story);
        QCOMPARE(view.toPlainText(), text);
        QVERIFY(view.isReadOnly());
    }

    void quieter_colours_and_links() {
        StoryView view;
        view.show_story({turn(u"One."_s, {narration(u"Rain."_s), check(), whisper(u"Hush."_s),
                                          notice(u"Cut."_s)}, Entry::Status::PutBack)});
        const QString quiet =
            view.palette().color(QPalette::Active, QPalette::PlaceholderText).name(QColor::HexArgb);
        QCOMPARE(formats(view),
                 QStringList({u"You: One. /  / "_s + quiet, u"Rain. /  / "_s,
                              kCheck + u" / dice:0/0 / "_s,
                              u"Whispered to you: Hush. /  / "_s + quiet,
                              u"[Cut.] /  / "_s + quiet,
                              u"[Not played: nothing in this turn counts.] /  / "_s + quiet}));
    }

    // What an action was asked with and what it gave, in words.
    void says_what_a_dice_line_holds_data() {
        QTest::addColumn<QJsonObject>("args");
        QTest::addColumn<QJsonValue>("result");
        QTest::addColumn<QStringList>("lines");
        const QJsonValue nothing = QJsonArray();
        QTest::newRow("values")
            << QJsonObject{{u"a"_s, true}, {u"b"_s, false}, {u"c"_s, -3}, {u"d"_s, 0.25},
                           {u"e"_s, u"by the door"_s}, {u"f"_s, QJsonValue()}}
            << nothing
            << QStringList{u"Asked with: a yes"_s, u"Asked with: b no"_s, u"Asked with: c -3"_s,
                           u"Asked with: d 0.25"_s, u"Asked with: e by the door"_s,
                           u"Asked with: f none"_s};
        QTest::newRow("a large number")
            << QJsonObject{{u"n"_s, qint64(9007199254740993)}} << nothing
            << QStringList{u"Asked with: n 9007199254740993"_s};
        QTest::newRow("lists")
            << QJsonObject{{u"empty"_s, QJsonArray()}, {u"mixed"_s, QJsonArray{1, true, u"x"_s}}}
            << nothing
            << QStringList{u"Asked with: empty none"_s, u"Asked with: mixed 1, yes, x"_s};
        QTest::newRow("deeper")
            << QJsonObject{{u"list"_s, QJsonArray{1, QJsonArray{2, 3}, QJsonObject{{u"k"_s, 4}}}},
                           {u"object"_s, QJsonObject{{u"k"_s, QJsonArray{true}}}}}
            << nothing
            << QStringList{u"Asked with: list 1, [2,3], {\"k\":4}"_s,
                           u"Asked with: object {\"k\":[true]}"_s};
        QTest::newRow("a result with names")
            << QJsonObject()
            << QJsonValue(QJsonObject{{u"passed"_s, true}, {u"dice"_s, QJsonArray{4, 5}}})
            << QStringList{u"Result: dice 4, 5"_s, u"Result: passed yes"_s};
        QTest::newRow("a result alone")
            << QJsonObject() << QJsonValue(12) << QStringList{u"Result: 12"_s};
        QTest::newRow("a list as the result")
            << QJsonObject() << QJsonValue(QJsonArray{12, 13}) << QStringList{u"Result: 12, 13"_s};
        const QStringList neither{u"Asked with nothing, and gave no result."_s};
        QTest::newRow("neither") << QJsonObject() << nothing << neither;
        QTest::newRow("neither, and null") << QJsonObject() << QJsonValue() << neither;
        QTest::newRow("neither, and no names")
            << QJsonObject() << QJsonValue(QJsonObject()) << neither;
    }
    void says_what_a_dice_line_holds() {
        QFETCH(QJsonObject, args);
        QFETCH(QJsonValue, result);
        QFETCH(QStringList, lines);
        StoryView view;
        show(view);
        view.show_story({other(Entry::Kind::Opening, {action(u"action.do"_s, {}, args, result)})});
        QCOMPARE(view.toPlainText(), u"[action.do]\n"_s);
        click(view, u"[action.do]"_s);
        QCOMPARE(view.toPlainText(),
                 u"[action.do]\n    "_s + lines.join(u"\n    "_s) + u'\n');
    }

    // Whatever the text is, it is shown letter for letter: no markup acts, and nothing is loaded.
    void takes_no_text_for_markup() {
        const QStringList hostile = {
            u"<b>hello</b> & <img src=x>"_s,
            u"<img src=\"file:///etc/hostname\"><a href=\"https://example.com\">here</a>"_s,
            u"&lt;i&gt; &amp;amp; <!-- gone --> <script>x()</script>"_s,
            u"**bold** _it_ `code` [link](https://example.com) ![i](x.png)"_s,
            u"# Heading 1. one - two | a | b |"_s,
            u"%1 %2 %3 %n %% \\n &Send dice:0/0"_s,
        };
        Watched view;
        show(view, {700, 500});
        for (const QString& text : hostile) {
            Roll roll{6, text, {5}};
            const Item asked = action(text, {roll}, {{text, text}, {u"list"_s, QJsonArray{text}}},
                                      QJsonObject{{text, text}});
            view.show_story({turn(text, {narration(text), asked, whisper(text), notice(text),
                                         action(u"alone"_s, {}, {}, text)})});
            // Every link is a dice line's, and nothing is drawn in place of text.
            const auto only_dice_lines = [&view] {
                int links = 0;
                for (const QString& piece : formats(view)) links += piece.contains(u" / dice:0/"_s);
                return links;
            };
            QCOMPARE(only_dice_lines(), 2);
            view.setFocus();
            for (const char* name : {"the first", "the second"}) {
                QTest::keyClick(&view, Qt::Key_Tab);
                QTest::keyClick(&view, Qt::Key_Return);
                QVERIFY2(only_dice_lines() == 2, name);
            }
            (void)view.grab();
            QVERIFY(!view.toPlainText().contains(QChar::ObjectReplacementCharacter));
            QStringList asked_with = {u"    Asked with: %1 %1"_s.arg(text),
                                      u"    Asked with: list %1"_s.arg(text)};
            if (text > u"list"_s) asked_with.swapItemsAt(0, 1);  // by their names
            const QStringList lines =
                QStringList{u"You: %1"_s.arg(text), text, u"[%1: %1 5]"_s.arg(text)} + asked_with
                + QStringList{u"    Result: %1 %1"_s.arg(text), u"Whispered to you: %1"_s.arg(text),
                              u"[%1]"_s.arg(text), u"[alone]"_s, u"    Result: %1"_s.arg(text),
                              QString()};
            QCOMPARE(view.toPlainText(), lines.join(u'\n'));
            view.show_story({});  // closed again
        }
        QCOMPARE(view.asked, 0);
        QVERIFY(!view.openLinks());
        QVERIFY(!view.openExternalLinks());
        for (const int type : {1, 2, 3, 4}) {  // HTML, an image, a style sheet, Markdown
            const QUrl file = QUrl::fromLocalFile(QCoreApplication::applicationFilePath());
            QVERIFY(!view.loadResource(type, file).isValid());
        }
    }

    void opens_a_dice_line_with_the_mouse() {
        StoryView view;
        show(view);
        const QString before = u"You: One.\n"_s + kCheck + u"\n[action.rest]\nRain.\n"_s;
        view.show_story({turn(u"One."_s, {check(), action(u"action.rest"_s, {}),
                                          narration(u"Rain."_s)})});
        QCOMPARE(view.toPlainText(), before);
        click(view, kCheck);
        QCOMPARE(view.toPlainText(),
                 u"You: One.\n"_s + kCheckOpen + u"\n[action.rest]\nRain.\n"_s);
        click(view, u"[action.rest]"_s);  // each for itself
        QCOMPARE(view.toPlainText(),
                 u"You: One.\n"_s + kCheckOpen
                     + u"\n[action.rest]\n    Asked with nothing, and gave no result.\nRain.\n"_s);
        click(view, kCheck);
        click(view, u"[action.rest]"_s);
        QCOMPARE(view.toPlainText(), before);
        click(view, u"Rain."_s);  // no link
        QCOMPARE(view.toPlainText(), before);
    }

    void opens_a_dice_line_with_the_keyboard() {
        StoryView view;
        show(view);
        QList<Entry> story{turn(u"One."_s, {check()}),
                           turn(u"Two."_s, {check()}, Entry::Status::Playing)};
        view.show_story(story);
        const QString first = u"You: One.\n%1\n\n"_s;
        const QString second = u"You: Two.\n%1\n"_s;
        view.setFocus();
        QTest::keyClick(&view, Qt::Key_Tab);
        QCOMPARE(selected(view), kCheck);
        QTest::keyClick(&view, Qt::Key_Tab);
        QTest::keyClick(&view, Qt::Key_Return);
        QCOMPARE(view.toPlainText(), first.arg(kCheck) + second.arg(kCheckOpen));

        // The entry goes on: the line stays open, and the keyboard stays on it.
        story.last().items << narration(u"Ra"_s, 1);
        view.show_story(story, 1);
        story.last().items.last().text = u"Rain."_s;
        view.show_story(story, 1);
        QCOMPARE(view.toPlainText(), first.arg(kCheck) + second.arg(kCheckOpen + u"\nRain."_s));
        QCOMPARE(selected(view), kCheck);
        QTest::keyClick(&view, Qt::Key_Enter);
        QCOMPARE(view.toPlainText(), first.arg(kCheck) + second.arg(kCheck + u"\nRain."_s));

        // Back to the first, past the last of which Tab leaves the story.
        QTest::keyClick(&view, Qt::Key_Backtab, Qt::ShiftModifier);
        QTest::keyClick(&view, Qt::Key_Return);
        QCOMPARE(view.toPlainText(), first.arg(kCheckOpen) + second.arg(kCheck + u"\nRain."_s));
    }

    // At a turn's end the whole narration takes the place of its pieces, and the action's number
    // among the items changes. A turn that is played again begins with every line closed.
    void a_line_stays_open_as_the_entry_changes() {
        StoryView view;
        show(view);
        QList<Entry> story{turn(u"One."_s, {narration(u"Ra"_s, 1), narration(u"in"_s, 2), check()},
                                Entry::Status::Playing)};
        view.show_story(story);
        click(view, kCheck);
        QCOMPARE(view.toPlainText(), u"You: One.\nRa\nin\n"_s + kCheckOpen + u'\n');
        story = {turn(u"One."_s, {narration(u"Rain."_s), check()}, Entry::Status::PutBack)};
        view.show_story(story);
        QCOMPARE(view.toPlainText(), u"You: One.\nRain.\n"_s + kCheckOpen
                                         + u"\n[Not played: nothing in this turn counts.]\n"_s);
        view.show_story({turn(u"One."_s, {}, Entry::Status::Playing)});
        view.show_story({turn(u"One."_s, {check()}, Entry::Status::Playing)});
        QCOMPARE(view.toPlainText(), u"You: One.\n"_s + kCheck + u'\n');
    }

    void a_selection_stays() {
        StoryView view;
        show(view);
        QList<Entry> story{turn(u"One."_s, {narration(u"Rain on the mill."_s)}),
                           turn(u"Two."_s, {narration(u"Wind in the reeds."_s, 1)},
                                Entry::Status::Playing)};
        const auto goes_on = [&](const QString& more) {
            story.last().items.last().text += more;
            view.show_story(story, story.size() - 1);
        };
        view.show_story(story);
        select(view, u"on the mill"_s);
        const int from = view.textCursor().selectionStart();
        goes_on(u" It rises."_s);
        QCOMPARE(selected(view), u"on the mill"_s);
        QCOMPARE(view.textCursor().selectionStart(), from);

        // One in the entry that is written again stays while the text up to its end is the same.
        select(view, u"in the reeds"_s);
        goes_on(u" It falls."_s);
        QCOMPARE(selected(view), u"in the reeds"_s);

        // From one entry into the next, and then the text there is another one.
        QTextCursor cursor = view.textCursor();
        cursor.setPosition(from);
        cursor.setPosition(view.document()->find(u"Wind"_s).position(), QTextCursor::KeepAnchor);
        view.setTextCursor(cursor);
        goes_on(u" It rises."_s);
        QCOMPARE(selected(view), u"on the mill.\n\nYou: Two.\nWind"_s);
        story.last() = turn(u"Three."_s, {narration(u"Another text, which is longer."_s)});
        view.show_story(story, 1);
        QCOMPARE(selected(view), u"on the mill.\n"_s);

        // Everything there was, before a new turn begins.
        view.selectAll();
        const QString all = selected(view);
        story << turn(u"Four."_s, {});
        view.show_story(story, 2);
        QCOMPARE(selected(view), all);
    }

    void follows_the_newest_text_unless_scrolled_up() {
        StoryView view;
        show(view);
        QScrollBar* bar = view.verticalScrollBar();
        QList<Entry> story = long_story();
        view.show_story(story);
        QVERIFY(bar->maximum() > 200);
        QVERIFY(at_end(view));

        const auto goes_on = [&] {
            const int before = bar->maximum();
            story << turn(u"More."_s, {narration(u"And more."_s)});
            view.show_story(story, story.size() - 1);
            QVERIFY(bar->maximum() > before);
        };
        goes_on();
        QVERIFY(at_end(view));

        // Scrolled up: it stays, also when the text gets shorter again.
        QTest::keyClick(&view, Qt::Key_PageUp);
        QTest::keyClick(&view, Qt::Key_PageUp);
        const int there = bar->value();
        QVERIFY(there < bar->maximum() - 20);
        goes_on();
        QCOMPARE(bar->value(), there);
        story.removeLast();
        view.show_story(story, story.size());
        QCOMPARE(bar->value(), there);

        // Also when what is selected lies elsewhere, in the text that is written again.
        select(view, u"And more"_s);
        bar->setValue(there);
        goes_on();
        story.last().items << narration(u"Still more."_s);
        view.show_story(story, story.size() - 2);
        QCOMPARE(selected(view), u"And more"_s);
        QCOMPARE(bar->value(), there);

        // Back at the end by the keyboard, it follows again.
        QTest::keyClick(&view, Qt::Key_End, Qt::ControlModifier);
        goes_on();
        QVERIFY(at_end(view));

        // As it does by the wheel or the bar.
        bar->setValue(bar->maximum() - 60);
        goes_on();
        QVERIFY(!at_end(view));
        bar->setValue(bar->maximum());
        goes_on();
        QVERIFY(at_end(view));

        // A story that fits is at its end, however it grows.
        view.show_story({});
        story = long_story(1);
        view.show_story(story);
        QCOMPARE(bar->maximum(), 0);
        for (int i = 0; i < 12; ++i) {
            story << turn(u"More."_s, {});
            view.show_story(story, story.size() - 1);
        }
        QVERIFY(bar->maximum() > 0);
        QVERIFY(at_end(view));
    }

    // The view gets smaller when a message shows below it, and another size with its window.
    void keeps_its_place_when_its_size_changes() {
        StoryView view;
        show(view);
        view.show_story(long_story(40));
        for (const QSize size :
             {QSize(600, 150), QSize(250, 150), QSize(700, 400), QSize(600, 200)}) {
            view.resize(size);
            QVERIFY(at_end(view));
        }
        QScrollBar* bar = view.verticalScrollBar();
        bar->setValue(bar->maximum() / 2);
        const QString top = at_top(view);
        const int value = bar->value();
        view.resize(600, 120);
        QCOMPARE(bar->value(), value);
        for (const QSize size : {QSize(180, 120), QSize(700, 200), QSize(600, 200)}) {
            view.resize(size);
            QCOMPARE(at_top(view), top);
            QVERIFY(!at_end(view));
        }
    }

    void draws_again_in_other_colours_and_letters() {
        StoryView view;
        show(view);
        QList<Entry> story = long_story();
        story.first().items << check();
        view.show_story(story);
        click(view, kCheck);
        const QString text = view.toPlainText();
        QVERIFY(text.contains(kCheckOpen));

        QPalette dark;
        dark.setColor(QPalette::Base, Qt::black);
        dark.setColor(QPalette::Text, Qt::white);
        dark.setColor(QPalette::PlaceholderText, QColor(1, 2, 3));
        view.verticalScrollBar()->setValue(view.verticalScrollBar()->maximum() / 2);
        const int value = view.verticalScrollBar()->value();
        view.setPalette(dark);
        QCOMPARE(formats(view).first(), u"You: I go on, for the 1th time. /  / #ff010203"_s);
        QCOMPARE(view.toPlainText(), text);
        QCOMPARE(view.verticalScrollBar()->value(), value);

        const QString top = at_top(view);
        QFont large = view.font();
        large.setPointSize(large.pointSize() * 2);
        view.setFont(large);
        QCOMPARE(view.toPlainText(), text);
        QCOMPARE(at_top(view), top);
        view.verticalScrollBar()->setValue(view.verticalScrollBar()->maximum());
        view.setFont(QFont());
        QVERIFY(at_end(view));
    }

    // Drawn piece by piece as the messages arrive, or all at once: the page is the same.
    void drawing_in_pieces_gives_the_same_page() {
        StoryView pieces;
        QList<Entry> story;
        const auto draw = [&](qsizetype from) {
            pieces.show_story(story, from);
            StoryView whole;
            whole.show_story(story);
            QCOMPARE(pieces.toPlainText(), whole.toPlainText());
            QCOMPARE(pieces.document()->toHtml(), whole.document()->toHtml());
        };
        draw(0);
        story << other(Entry::Kind::Opening, {}, Entry::Status::Playing);
        draw(0);
        story.last().items << check();
        draw(0);
        story.last().items << narration(u"Du"_s, 1);
        draw(0);
        story.last().items.last().text += u"sk.\n\nRain"_s;
        draw(0);
        story.last().items.removeLast();  // a discard
        draw(0);
        story.last().items << notice(u"No answer."_s);
        story.last().status = Entry::Status::PutBack;
        draw(0);
        story.last() = other(Entry::Kind::Opening, {narration(u"Dusk."_s)});
        draw(0);
        for (int i = 1; i < 6; ++i) {
            story << turn(u"I wait.\nAnd wait."_s, {}, Entry::Status::Playing);
            draw(i);
            story.last().items << narration(u"Rain."_s, 1) << check() << whisper(u"Hush."_s);
            draw(i);
            story.last().status = i % 2 ? Entry::Status::Played : Entry::Status::CutOff;
            draw(i);
        }
        story << other(Entry::Kind::Closing, {});
        draw(6);
        story.resize(3);
        draw(3);
        story.clear();
        draw(0);
        QCOMPARE(pieces.toPlainText(), QString());
    }

    // 200 turns of about a page each. A new piece of narration must not hold up the window.
    void a_long_story_is_quick() {
        const QString page =
            u"The rain has not let up since noon, and the road to the mill is mostly water. "_s
                .repeated(36);
        QCOMPARE(page.size(), 2808);
        QList<Entry> story;
        for (int i = 0; i < 200; ++i) {
            story << turn(u"I go on, one step after another, and look for a light."_s,
                          {check(), narration(page)});
        }
        story << turn(u"I knock."_s, {check(), narration({}, 1)}, Entry::Status::Playing);
        StoryView view;
        show(view, {800, 600});
        view.show_story(story);
        view.viewport()->repaint();

        constexpr int kPieces = 100;
        QElapsedTimer timer;
        timer.start();
        for (int i = 0; i < kPieces; ++i) {
            story.last().items.last().text += u"A lamp moves behind the door. "_s;
            view.show_story(story, story.size() - 1);
            view.viewport()->repaint();
        }
        const double average = double(timer.nsecsElapsed()) / 1e6 / kPieces;
        qInfo("a new piece of narration after 200 turns: %.2f ms, drawing included", average);
        QVERIFY(at_end(view));
        QVERIFY(average < 50);
    }
};

QTEST_MAIN(StoryTest)
#include "story_test.moc"
