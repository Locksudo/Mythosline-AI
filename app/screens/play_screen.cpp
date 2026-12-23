// The Play screen (play_screen.hpp): the story, the line to type in, what the session is doing, and
// beside them the status lines, the tokens and Leave.
#include "screens/play_screen.hpp"

#include <QAbstractTextDocumentLayout>
#include <QBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStringList>
#include <QStyle>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QtMath>
#include <utility>

#include "core/start.hpp"
#include "screens/story_view.hpp"

using namespace Qt::StringLiterals;

namespace app {

// Words to be read and copied, as tall as they are. A text box and not a label, since a label that
// has a name, as this has, tells a screen reader the name in place of what it says.
class Words : public QTextEdit {
public:
    explicit Words(QWidget* parent) : QTextEdit(parent) {
        setReadOnly(true);
        setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
        setTabChangesFocus(true);
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        viewport()->setAutoFillBackground(false);
        document()->setDocumentMargin(0);  // in line with the button below
        connect(document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged,
                this, [this](const QSizeF& size) { setFixedHeight(qCeil(size.height())); });
    }

    // Nothing to say takes no room.
    void say(const QString& words) {
        if (words != toPlainText()) setPlainText(words);
        setVisible(!words.isEmpty());
    }
};

namespace {

// Takes the room it is given. A QScrollArea would go on asking for as much as its content wanted
// when it was first asked, and the story would have that much less.
class Area : public QScrollArea {
public:
    using QScrollArea::QScrollArea;
    QSize sizeHint() const override { return minimumSizeHint(); }
};

// An area that shows `content` whole, and scrolls when it cannot.
QScrollArea* scrolling(QWidget* content, QWidget* parent) {
    auto* area = new Area(parent);
    area->setWidget(content);
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setFocusPolicy(Qt::NoFocus);  // it is no control: Tab goes to what is in it
    return area;
}

// With commas between thousands, whatever the computer's own language.
QString with_commas(qint64 number) {
    return QLocale(QLocale::English, QLocale::UnitedKingdom).toString(number);
}

// What the engine wrote on standard error, without the sentence that is shown already: the engine
// writes that there too, as its last line.
QString problems_beside(const QString& sentence, const QString& problems) {
    QStringList lines = problems.trimmed().split(u'\n');
    if (lines.constLast().trimmed() == sentence.trimmed()) lines.removeLast();
    return lines.join(u'\n').trimmed();
}

bool is_enter(const QKeyEvent* key) {
    return key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter;
}

// The entry of the turn that waits, or was played last; null when there is none.
const Entry* last_entry(const Table& table) {
    return table.story.isEmpty() ? nullptr : &table.story.constLast();
}

bool waits(const Table& table, Entry::Kind kind) {
    const Entry* last = last_entry(table);
    return table.state == State::TurnWaits && last != nullptr && last->kind == kind;
}

// The engine is playing a turn, also when the user has left already.
bool turn_plays(const Table& table) {
    const Entry* last = last_entry(table);
    return last != nullptr && last->status == Entry::Status::Playing;
}

bool narrates(const Entry& entry) {
    for (const Item& item : entry.items) {
        if (item.kind == Item::Kind::Narration && !item.text.isEmpty()) return true;
    }
    return false;
}

// Why the turn that waits was not played, in the engine's words: its last notice, since that is
// what ended it. Empty for one that was put back in an earlier run.
QString why_it_waits(const Table& table) {
    const Entry* last = last_entry(table);
    if (last == nullptr) return {};
    for (auto item = last->items.rbegin(); item != last->items.rend(); ++item) {
        if (item->kind == Item::Kind::Notice) return item->text;
    }
    return {};
}

// Those of `parts` that say something, each beginning a line.
QString lines_of(QStringList parts) {
    parts.removeAll(QString());
    return parts.join(u'\n');
}

}  // namespace

PlayScreen::PlayScreen(Session& session, QWidget* parent) : QWidget(parent), session_(session) {
    auto* content = new QWidget;
    const auto button = [this](QWidget* place, const QString& name, const QString& text) {
        auto* made = new QPushButton(text, place);
        made->setObjectName(name);
        made->setAutoDefault(true);  // so that Enter presses it
        made->installEventFilter(this);
        return made;
    };

    continued_note_ = new QLabel(tr("The story so far is in the save. This version of the app "
                                    "shows it from here on."), content);
    continued_note_->setObjectName(u"continued_note"_s);
    continued_note_->setWordWrap(true);
    story_ = new StoryView(content);
    story_->setObjectName(u"story"_s);
    story_->setAccessibleName(tr("Story"));
    story_->installEventFilter(this);

    message_ = new QLabel(content);
    message_->setObjectName(u"message"_s);
    message_->setTextFormat(Qt::PlainText);
    message_->setWordWrap(true);
    message_->installEventFilter(this);
    retry_ = button(content, u"retry"_s, tr("&Try again"));
    carry_on_ = button(content, u"carry_on"_s, {});
    stop_ = button(content, u"stop"_s, {});
    open_again_ = button(content, u"open_again"_s, tr("&Open the save again"));
    back_to_start_ = button(content, u"back_to_start"_s, tr("&Back to the start"));
    buttons_ = new QHBoxLayout;
    for (QPushButton* made : {retry_, carry_on_, stop_, open_again_, back_to_start_}) {
        buttons_->addWidget(made);
    }
    buttons_->addStretch();
    message_row_ = new QHBoxLayout;
    message_row_->addWidget(message_, 1);
    message_row_->addLayout(buttons_);

    line_ = new QPlainTextEdit(content);
    line_->setObjectName(u"line"_s);
    line_->setAccessibleName(tr("Your line"));
    line_->setPlaceholderText(tr("What do you do?"));
    line_->setTabChangesFocus(true);
    line_->installEventFilter(this);
    send_ = button(content, u"send"_s, {});
    line_row_ = new QHBoxLayout;
    line_row_->addWidget(line_, 1);
    line_row_->addWidget(send_, 0, Qt::AlignTop | Qt::AlignLeft);

    auto* beside = new QWidget;
    status_ = new Words(beside);
    status_->setObjectName(u"status"_s);
    status_->setAccessibleName(tr("Status"));
    tokens_ = new Words(beside);
    tokens_->setObjectName(u"tokens"_s);
    tokens_->setAccessibleName(tr("Tokens"));
    leave_ = button(beside, u"leave"_s, tr("&Leave"));
    leave_->setToolTip(tr("Stops playing for now. The session stays open, and no closing turn is "
                          "played."));
    auto* beside_layout = new QVBoxLayout(beside);
    beside_layout->setContentsMargins(0, 0, 0, 0);
    beside_layout->addWidget(status_);
    beside_layout->addWidget(tokens_);
    beside_layout->addWidget(leave_, 0, Qt::AlignLeft);
    beside_layout->addStretch();
    side_ = scrolling(beside, content);
    for (QWidget* watched : std::initializer_list<QWidget*>{beside, status_, tokens_}) {
        watched->installEventFilter(this);
    }

    auto* story_column = new QVBoxLayout;
    story_column->addWidget(continued_note_);
    story_column->addWidget(story_, 1);
    story_column->addLayout(message_row_);
    story_column->addLayout(line_row_);
    columns_ = new QHBoxLayout(content);
    columns_->setContentsMargins(0, 0, 0, 0);
    columns_->addLayout(story_column, 1);
    columns_->addWidget(side_);
    page_ = scrolling(content, this);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(page_);

    const QList<QWidget*> in_order = {story_,  line_,       send_,          message_, retry_,
                                      carry_on_, stop_, open_again_, back_to_start_, status_,
                                      tokens_, leave_};
    for (qsizetype i = 1; i < in_order.size(); ++i) setTabOrder(in_order[i - 1], in_order[i]);

    connect(line_, &QPlainTextEdit::textChanged, this, &PlayScreen::show_state);
    connect(send_, &QPushButton::clicked, this, &PlayScreen::send);
    connect(retry_, &QPushButton::clicked, this, [this] { session_.retry(); });
    connect(carry_on_, &QPushButton::clicked, this, &PlayScreen::carry_on);
    connect(stop_, &QPushButton::clicked, this, [this] { session_.stop(); });
    connect(open_again_, &QPushButton::clicked, this, [this] { session_.reopen(); });
    connect(back_to_start_, &QPushButton::clicked, this, &PlayScreen::back_to_start);
    connect(leave_, &QPushButton::clicked, this, [this] { session_.leave(); });
    // Once everything has its new place, which is after the range is known.
    connect(page_->verticalScrollBar(), &QScrollBar::rangeChanged, this, [this] {
        QWidget* focused = window()->focusWidget();
        if (focused != nullptr && isAncestorOf(focused)) keep_in_sight(focused);
    }, Qt::QueuedConnection);

    connect(&session_, &Session::changed, this, &PlayScreen::follow);
    connect(&session_, &Session::refused, this, &PlayScreen::line_refused);
    connect(&session_, &Session::ended, this, &PlayScreen::run_ended);
    fit_to_letters();
    follow({.story_from = 0, .values = true, .rest = true});
}

// ---- What the session says ----

void PlayScreen::follow(const Change& change) {
    const Table& table = session_.table();
    if (table.state == State::Starting) {
        ending_.reset();
        began_empty_ = table.story.isEmpty();
        ready_ = false;
        line_had_keyboard_ = false;
    }
    if (table.state != State::WaitingForLine && table.state != State::TurnWaits) refusal_.clear();
    if (change.story_from >= 0) story_->show_story(table.story, change.story_from);
    if (change.rest) show_side();
    if (change.story_from >= 0 || change.rest) show_state();
}

// `changed` came first, with the state as it was before the line was sent.
void PlayScreen::line_refused(const QString& text, const QString& line) {
    refusal_ = line.isEmpty() ? tr("The engine did not take that: %1").arg(text)
                              : tr("The engine did not take that line: %1").arg(text);
    if (!line.isEmpty()) {
        QTextCursor top(line_->document());
        top.insertText(line_->document()->isEmpty() ? line : line + u'\n');
    }
    show_state();
}

void PlayScreen::run_ended(const Ending& how) {
    ending_ = how;
    ending_->problems.remove(u'\r');  // from an engine on Windows, at the end of each line
    show_state();
}

// ---- What the user does ----

void PlayScreen::enter_pressed() {
    if (!send_->isEnabled()) return;
    if (session_.table().state == State::TurnWaits) {
        send_->setFocus();  // and its text says what a second press does
    } else {
        send();
    }
}

void PlayScreen::send() {
    if (!session_.say(line_->toPlainText())) return;
    line_->clear();
    line_had_keyboard_ = true;
}

void PlayScreen::carry_on() {
    if (const auto ceiling = session_.table().budget.ceiling) session_.reopen(2 * *ceiling);
}

// The window gives the keyboard to the screen, which passes it to the line box: now, or once a run
// starts and the box can be typed in. A focus proxy would do the same, but Tab, on its way from the
// bar, would then meet the screen first and go to the line box past the story.
void PlayScreen::focusInEvent(QFocusEvent* event) {
    QWidget::focusInEvent(event);
    if (line_->isEnabled()) line_->setFocus(event->reason());
}

bool PlayScreen::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::KeyPress) {
        const auto* key = static_cast<QKeyEvent*>(event);
        if (is_enter(key) && watched == line_ && !(key->modifiers() & Qt::ShiftModifier)) {
            if (!key->isAutoRepeat()) enter_pressed();
            return true;
        }
        // Enter that is held down since it was pressed in the line box is no second press.
        if (is_enter(key) && watched == send_ && key->isAutoRepeat()) return true;
    } else if (event->type() == QEvent::FocusIn) {
        // Not for the mouse: what it pressed must not move away from under it.
        if (static_cast<QFocusEvent*>(event)->reason() != Qt::MouseFocusReason) {
            keep_in_sight(static_cast<QWidget*>(watched));
        }
    } else if (event->type() == QEvent::LayoutRequest && watched == side_->widget()) {
        arrange();
    }
    return QWidget::eventFilter(watched, event);
}

// ---- What is on screen ----

// The ceiling stops what could be played now. A closing may pass it.
bool PlayScreen::ceiling_stops() const {
    const Table& table = session_.table();
    return table.budget.spent && !waits(table, Entry::Kind::Closing)
           && (table.state == State::WaitingForLine || table.state == State::TurnWaits);
}

bool PlayScreen::has_save() const {
    const SessionOptions& options = session_.options();
    return options.scripted.isEmpty() && !options.save.isEmpty();
}

QString PlayScreen::message() const {
    const Table& table = session_.table();
    switch (table.state) {
        case State::NotRunning:
            return {};
        case State::Starting:
            return tr("Starting the game.");
        case State::Playing:
            if (table.summarising) {
                return tr("The Storyteller is summing up earlier turns first, so this turn takes "
                          "longer.");
            }
            if (turn_plays(table) && narrates(table.story.constLast())) return {};
            return tr("The Storyteller is thinking.");
        case State::WaitingForLine:
        case State::TurnWaits:
            if (ceiling_stops()) {
                const qint64 limit = table.budget.ceiling.value_or(table.budget.used);
                return tr("This session has reached its limit of %1 tokens.")
                    .arg(with_commas(limit));
            }
            if (table.state == State::WaitingForLine) return {};
            if (waits(table, Entry::Kind::Opening)) {
                return lines_of({why_it_waits(table),
                                 tr("The session's opening was not played. Nothing else can be "
                                    "played before it.")});
            }
            if (waits(table, Entry::Kind::Closing)) {
                return lines_of({why_it_waits(table),
                                 tr("The session's closing was not played, and the session is "
                                    "still open. Try it again, or send a new line, which drops "
                                    "the closing.")});
            }
            return lines_of({why_it_waits(table),
                             tr("This turn was not played, and nothing in it counts. Try it again "
                                "with the same dice, or send a new line, which drops this turn "
                                "for good.")});
        case State::Finishing:
            if (!turn_plays(table)) return {};
            return tr("Finishing the turn before leaving, which can take a minute. You can stop at "
                      "once instead: the save still opens, but keeps whatever this turn has "
                      "already changed, with no story for it.");
        case State::Ended:
            break;
    }
    if (!ending_) return {};  // it is said in a moment, by `ended`
    switch (ending_->how) {
        case Ending::How::Left:
            return tr("You have left. The session is still open, and carries on when you next "
                      "start this save.");
        case Ending::How::Closed:
            return tr("The session is closed.");
        case Ending::How::Stopped:
            return tr("The engine was stopped.");
        case Ending::How::Failed:
            return tr("The engine could not go on: %1").arg(ending_->text);
        case Ending::How::Died:
            return lines_of({tr("The engine stopped unexpectedly."), ending_->problems.trimmed()});
        case Ending::How::NotStarted:
            return lines_of({ending_->text, advice(ending_->reason, session_.options()),
                             problems_beside(ending_->text, ending_->problems)});
    }
    return {};
}

void PlayScreen::show_state() {
    const Table& table = session_.table();
    const Allowed allow = allowed(table);
    const bool turn_waits = table.state == State::TurnWaits;
    const bool opening_waits = waits(table, Entry::Kind::Opening);
    const bool ended = table.state == State::Ended;
    QWidget* const focused = window()->focusWidget();

    continued_note_->setVisible(table.continued && began_empty_);
    message_->setText(lines_of({refusal_, message()}));
    // What it says at the end may hold a command to copy, so the keyboard can reach it then.
    Qt::TextInteractionFlags to_copy = Qt::TextSelectableByMouse;
    if (ended) to_copy |= Qt::TextSelectableByKeyboard;
    message_->setTextInteractionFlags(to_copy);
    message_->setFocusPolicy(ended ? Qt::StrongFocus : Qt::NoFocus);

    const std::optional<qint64> ceiling = table.budget.ceiling;
    retry_->setVisible(allow.retry && !ceiling_stops());
    carry_on_->setVisible(ceiling_stops() && ceiling && has_save());
    if (ceiling) {
        carry_on_->setText(tr("&Carry on, up to %1 tokens").arg(with_commas(2 * *ceiling)));
    }
    stop_->setVisible(table.state == State::Starting
                      || (table.state == State::Finishing && turn_plays(table)));
    stop_->setText(table.state == State::Starting ? tr("C&ancel") : tr("St&op at once"));
    const bool can_open =
        ending_
        && (ending_->how == Ending::How::Failed || ending_->how == Ending::How::Stopped
            || ending_->how == Ending::How::Died
            || (ending_->how == Ending::How::NotStarted && !table.story.isEmpty()));
    open_again_->setVisible(ended && can_open && has_save());
    back_to_start_->setVisible(ended);

    line_->setEnabled(table.state != State::NotRunning && !ended && !opening_waits);
    send_->setText(turn_waits && !opening_waits ? tr("Sen&d, and drop the waiting turn")
                                                : tr("Sen&d"));
    send_->setEnabled(allow.say && !line_->toPlainText().trimmed().isEmpty());
    leave_->setEnabled(allow.leave);
    arrange();

    // The keyboard. The line box has it again when its turn has ended, or the opening that it was
    // off for. And what was pressed may be gone or off now: then the line box has it too, or the
    // story, where a key that was meant for the line presses nothing.
    const bool turn_ended = table.state == State::WaitingForLine || turn_waits;
    const bool back_again =
        turn_ended && line_->isEnabled() && std::exchange(line_had_keyboard_, false);
    const bool lost = focused != nullptr && isAncestorOf(focused)
                      && (!focused->isVisibleTo(this) || !focused->isEnabled());
    const bool waits_for_line = focused == this && line_->isEnabled();  // focusInEvent
    if (!isVisible() || !(lost || back_again || waits_for_line)) return;
    if (line_->isEnabled()) {
        line_->setFocus();
    } else {
        if (focused == line_) line_had_keyboard_ = true;
        story_->setFocus();
    }
}

void PlayScreen::show_side() {
    const Table& table = session_.table();
    if (table.state == State::WaitingForLine || table.state == State::Playing
        || table.state == State::TurnWaits) {
        ready_ = true;
    }
    // Until the engine is ready the table knows neither. When a save is opened again, what they
    // were stays on screen meanwhile, with the story.
    if (!ready_ && !table.story.isEmpty()) return;

    QStringList status;
    for (const StatusLine& line : table.status) status << line.label + ": "_L1 + line.text;
    status_->say(status.join(u'\n'));

    QStringList tokens;
    const Budget& budget = table.budget;
    if (ready_) {
        tokens << (budget.ceiling ? tr("Tokens this session: %1 of %2")
                                        .arg(with_commas(budget.used), with_commas(*budget.ceiling))
                                  : tr("Tokens this session: %1").arg(with_commas(budget.used)));
        if (budget.total) tokens << tr("Whole save: %1").arg(with_commas(*budget.total));
    }
    tokens_->say(tokens.join(u'\n'));
}

// ---- Where things are ----

void PlayScreen::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::FontChange) {
        fit_to_letters();
        arrange();
    }
}

void PlayScreen::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    arrange();
}

// What is as large as some number of lines or letters: five lines of the story at the least, and
// three of the line box.
void PlayScreen::fit_to_letters() {
    const auto lines_high = [](const QAbstractScrollArea* box, qreal margin, int lines) {
        return lines * box->fontMetrics().lineSpacing() + 2 * qCeil(margin) + 2 * box->frameWidth();
    };
    story_->setMinimumHeight(lines_high(story_, story_->document()->documentMargin(), 5));
    line_->setFixedHeight(lines_high(line_, line_->document()->documentMargin(), 3));
    // A message of one line takes as much room as one with a button, so that the story does not
    // move up and down as they come and go.
    message_->setMinimumHeight(retry_->sizeHint().height());
}

// Puts things side by side where there is room for it, and below one another where there is not:
// with large letters in a small window. Everything here is counted in letters.
void PlayScreen::arrange() {
    const int letter = fontMetrics().averageCharWidth();
    const int bar = style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, this);
    const int width = this->width() - bar;
    const int side_width = 26 * letter + bar;

    const bool two_columns = width >= side_width + 36 * letter;
    columns_->setDirection(two_columns ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    side_->setMinimumWidth(two_columns ? side_width : 0);
    side_->setMaximumWidth(two_columns ? side_width : QWIDGETSIZE_MAX);
    // Beside the story it scrolls by itself. Below everything it scrolls with the page.
    side_->setMinimumHeight(two_columns ? 0 : side_->widget()->minimumSizeHint().height());

    const int room = two_columns ? width - side_width : width;
    int pressed = 0;  // how wide the message's buttons are
    for (const QPushButton* button : {retry_, carry_on_, stop_, open_again_, back_to_start_}) {
        if (button->isVisibleTo(this)) pressed += button->sizeHint().width() + buttons_->spacing();
    }
    const int words = 30 * letter;  // for a text beside a button
    const auto beside_if = [](bool fits) {
        return fits ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom;
    };
    buttons_->setDirection(beside_if(pressed <= room));
    message_row_->setDirection(beside_if(pressed + words <= room));
    line_row_->setDirection(beside_if(send_->sizeHint().width() + words <= room));
}

// Scrolls so that the whole of `control` shows. (QScrollArea::ensureWidgetVisible looks after the
// caret alone.)
void PlayScreen::keep_in_sight(QWidget* control) {
    for (QScrollArea* area : {side_, page_}) {
        if (!area->widget()->isAncestorOf(control)) continue;
        const QRect place(control->mapTo(area->widget(), QPoint(0, 0)), control->size());
        area->ensureVisible(place.center().x(), place.center().y(), place.width() / 2 + 1,
                            place.height() / 2 + 1);
    }
}

}  // namespace app
