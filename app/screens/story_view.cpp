// The story, as the Play screen shows it (story_view.hpp).
//
// Everything the engine sends goes into the document through QTextCursor::insertText, which takes
// it as plain text: a model wrote it, or it comes from a stranger's experience, and Qt would act on
// markup in it. No function that reads HTML or Markdown is used here.
#include "screens/story_view.hpp"

#include <QEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QPalette>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QStringList>
#include <QTextBlockFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QUrl>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace app {

namespace {

// ---- Dice lines ----

// "[action.check: normal 7 2 9; hunger 6 4]", or "[action.rest]" for an action that rolled nothing.
QString dice_line(const Item& action) {
    QStringList rolls;
    for (const Roll& roll : action.rolls) {
        QStringList words;
        if (!roll.tag.isEmpty()) words << roll.tag;
        for (const qint64 die : roll.dice) words << QString::number(die);
        rolls << words.join(u' ');
    }
    if (rolls.isEmpty()) return u'[' + action.name + u']';
    return u'[' + action.name + ": "_L1 + rolls.join("; "_L1) + u']';
}

QString as_json(const QJsonValue& value) {
    const QJsonDocument document =
        value.isArray() ? QJsonDocument(value.toArray()) : QJsonDocument(value.toObject());
    return QString::fromUtf8(document.toJson(QJsonDocument::Compact));
}

// One value, in the words of someone who does not read JSON; a list or an object as JSON.
QString in_words(const QJsonValue& value) {
    switch (value.type()) {
        case QJsonValue::Bool:
            return value.toBool() ? StoryView::tr("yes") : StoryView::tr("no");
        case QJsonValue::Double: {
            // A whole number keeps every digit. toInteger gives back its argument for any other.
            const qint64 whole = value.toInteger(0);
            if (whole == value.toInteger(1)) return QString::number(whole);
            return QString::number(value.toDouble(), 'g', QLocale::FloatingPointShortest);
        }
        case QJsonValue::String:
            return value.toString();
        case QJsonValue::Array:
        case QJsonValue::Object:
            return as_json(value);
        case QJsonValue::Null:
        case QJsonValue::Undefined:
            break;
    }
    return StoryView::tr("none");
}

// The value beside a name: as above, but for a list, whose items are separated by commas.
QString named_value(const QJsonValue& value) {
    if (!value.isArray()) return in_words(value);
    QStringList items;
    const QJsonArray array = value.toArray();
    for (const QJsonValue& item : array) items << in_words(item);
    return items.isEmpty() ? StoryView::tr("none") : items.join(", "_L1);
}

// What a dice line shows when it is open: the arguments and the result, one to a line.
QStringList details(const Item& action) {
    QStringList lines;
    for (auto arg = action.args.begin(); arg != action.args.end(); ++arg) {
        lines << StoryView::tr("Asked with: %1 %2").arg(arg.key(), named_value(arg.value()));
    }
    if (action.result.isObject()) {
        const QJsonObject result = action.result.toObject();
        for (auto part = result.begin(); part != result.end(); ++part) {
            lines << StoryView::tr("Result: %1 %2").arg(part.key(), named_value(part.value()));
        }
    } else if (!action.result.isNull() && action.result != QJsonValue(QJsonArray())) {
        // (An action whose script returns nothing arrives with an empty list.)
        lines << StoryView::tr("Result: %1").arg(named_value(action.result));
    }
    if (lines.isEmpty()) lines << StoryView::tr("Asked with nothing, and gave no result.");
    return lines;
}

// ---- Links ----

// The address of a dice line's link, and back. It names no file and no place on the network.
QString link_to(qsizetype entry, qsizetype action) {
    return u"dice:%1/%2"_s.arg(entry).arg(action);
}

std::pair<qsizetype, qsizetype> linked(const QUrl& link) {
    const QStringList numbers = link.path().split(u'/');
    if (numbers.size() != 2) return {-1, -1};
    return {numbers.at(0).toLongLong(), numbers.at(1).toLongLong()};
}

// ---- The document ----

QString text_between(QTextDocument* document, int from, int to) {
    QTextCursor cursor(document);
    cursor.setPosition(from);
    cursor.setPosition(to, QTextCursor::KeepAnchor);
    return cursor.selectedText();
}

qsizetype actions_in(const Entry& entry) {
    return std::count_if(entry.items.begin(), entry.items.end(),
                         [](const Item& item) { return item.kind == Item::Kind::Action; });
}

}  // namespace

StoryView::StoryView(QWidget* parent) : QTextBrowser(parent) {
    setOpenLinks(false);
    setOpenExternalLinks(false);
    setUndoRedoEnabled(false);
    // With the keyboard too: a caret to read by, and to select and copy with. Tab goes from one
    // dice line to the next.
    setTextInteractionFlags(Qt::TextBrowserInteraction | Qt::TextSelectableByKeyboard);

    connect(this, &QTextBrowser::anchorClicked, this, &StoryView::open_or_close);
    // Whether the view follows the newest text is the user's doing: they scroll away from the end,
    // or back to it.
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int value) {
        if (drawing_) return;
        // A caret on the last line leaves the page's margin below it.
        const int near = verticalScrollBar()->maximum() - qRound(document()->documentMargin());
        follows_ = value >= near;
    });
}

void StoryView::show_story(const QList<Entry>& story, qsizetype from) {
    story_ = story;
    // A dice line that is gone is not open any more. A turn that is played again begins with none,
    // so that its lines do not open by themselves in the place of the old ones.
    open_.removeIf([this](const DiceLine& line) {
        return line.first >= story_.size() || line.second >= actions_in(story_.at(line.first));
    });
    draw(from);
}

QSize StoryView::sizeHint() const {
    return minimumSizeHint();
}

QVariant StoryView::loadResource(int, const QUrl&) {
    return {};
}

void StoryView::open_or_close(const QUrl& link) {
    const DiceLine line = linked(link);
    if (line.first < 0 || line.first >= story_.size()) return;
    if (!open_.remove(line)) open_.insert(line);
    draw(line.first);
}

// Removes the entries from `from` on from the page, and writes them again.
void StoryView::draw(qsizetype from) {
    from = std::clamp<qsizetype>(from, 0, begins_.size());
    const bool follows = follows_;
    const int scrolled = verticalScrollBar()->value();
    {
        const QScopedValueRollback guard(drawing_, true);
        QTextCursor cursor(document());
        cursor.movePosition(QTextCursor::End);
        const int end = cursor.position();
        const int begin = from < begins_.size() ? begins_.at(from) : end;

        // What is selected, a dice line that Tab went to, and the caret of someone who reads by it
        // lie where they did if the text up to there comes out the same. Otherwise what is left of
        // them is what lies in the entries that are not written again.
        const int anchor = textCursor().anchor();
        const int position = textCursor().position();
        const int reach = qMax(anchor, position);
        const bool to_keep = reach >= begin && (anchor != position || position != end);
        const QString kept = to_keep ? text_between(document(), begin, reach) : QString();

        cursor.beginEditBlock();
        cursor.setPosition(begin);
        cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        begins_.resize(from);
        for (qsizetype number = from; number < story_.size(); ++number) {
            begins_.append(cursor.position());
            write_entry(cursor, number);
        }
        cursor.endEditBlock();

        if (to_keep) {
            const bool same = cursor.position() >= reach
                              && text_between(document(), begin, reach) == kept;
            QTextCursor again(document());
            again.setPosition(same ? anchor : qMin(anchor, begin));
            again.setPosition(same ? position : qMin(position, begin), QTextCursor::KeepAnchor);
            setTextCursor(again);
        }
        (void)document()->size();  // lays out what is left to lay out, so that the end is known
        verticalScrollBar()->setValue(scrolled);
    }
    follows_ = follows;
    if (follows_) to_end();
}

// Writes the entry at `number` at the end of the page: its items in their order, each beginning a
// line, and a blank line. An entry with nothing to show leaves no trace.
void StoryView::write_entry(QTextCursor& cursor, qsizetype number) {
    const Entry& entry = story_.at(number);
    const QTextCharFormat plain;
    QTextCharFormat quiet;
    quiet.setForeground(palette().brush(QPalette::Active, QPalette::PlaceholderText));

    bool written = false;
    const auto write = [&](const QString& text, const QTextCharFormat& format) {
        // The page's first line is there already.
        if (cursor.position() > 0) cursor.insertBlock(QTextBlockFormat(), plain);
        cursor.insertText(text, format);
        written = true;
    };

    if (entry.kind == Entry::Kind::Turn) write(tr("You: ") + entry.line, quiet);
    qsizetype action = 0;
    for (const Item& item : entry.items) {
        switch (item.kind) {
            case Item::Kind::Narration:
                if (!item.text.isEmpty()) write(item.text, plain);
                break;
            case Item::Kind::Action: {
                const DiceLine line(number, action++);
                QTextCharFormat link;
                link.setAnchor(true);
                link.setAnchorHref(link_to(line.first, line.second));
                link.setFontUnderline(true);
                write(dice_line(item), link);
                if (!open_.contains(line)) break;
                const QStringList lines = details(item);
                for (const QString& detail : lines) write("    "_L1 + detail, plain);
                break;
            }
            case Item::Kind::Whisper:
                write(tr("Whispered to you: ") + item.text, quiet);
                break;
            case Item::Kind::Notice:
                write(u'[' + item.text + u']', quiet);
                break;
        }
    }
    if (entry.status == Entry::Status::PutBack) {
        write(tr("[Not played: nothing in this turn counts.]"), quiet);
    } else if (entry.status == Entry::Status::CutOff) {
        write(tr("[The engine stopped before this turn was finished.]"), quiet);
    }
    if (written) cursor.insertBlock(QTextBlockFormat(), plain);
}

void StoryView::changeEvent(QEvent* event) {
    if (event->type() != QEvent::PaletteChange && event->type() != QEvent::FontChange) {
        QTextBrowser::changeEvent(event);
        return;
    }
    in_place([this, event] {
        QTextBrowser::changeEvent(event);
        draw(0);
    });
}

void StoryView::resizeEvent(QResizeEvent* event) {
    in_place([this, event] { QTextBrowser::resizeEvent(event); });
}

// Makes a change after which the lines of the page may lie elsewhere. A view that follows is at its
// end again, and any other has the line at its top that it had there before.
void StoryView::in_place(const std::function<void()>& change) {
    const bool follows = follows_;
    QTextCursor top = cursorForPosition({0, 0});
    const int number = top.position();
    const int offset = cursorRect(top).top();
    change();
    follows_ = follows;
    if (follows_) {
        to_end();
        return;
    }
    const QScopedValueRollback guard(drawing_, true);
    (void)document()->size();
    top.setPosition(number);
    verticalScrollBar()->setValue(verticalScrollBar()->value() + cursorRect(top).top() - offset);
}

void StoryView::to_end() {
    const QScopedValueRollback guard(drawing_, true);
    (void)document()->size();
    verticalScrollBar()->setValue(verticalScrollBar()->maximum());
}

}  // namespace app
