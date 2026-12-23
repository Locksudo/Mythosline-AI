// The start panel (start_panel.hpp).
#include "screens/start_panel.hpp"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "core/start.hpp"

using namespace Qt::StringLiterals;

namespace app {

namespace {

// The path a person typed: a space at either end came with a copy, not from them.
QString typed_path(const QLineEdit* box) {
    return QDir::fromNativeSeparators(box->text().trimmed());
}

// `path`, or the nearest folder above it that is there, for the picker to begin in.
QString nearest_folder(QString path) {
    while (!path.isEmpty() && !QFileInfo(path).isDir()) {
        const QString above = QFileInfo(path).path();
        if (above == path) return {};
        path = above;
    }
    return path;
}

}  // namespace

StartPanel::StartPanel(QWidget* parent) : QWidget(parent) {
    pick_folder = [](QWidget* over, const QString& title, const QString& from) {
        return QFileDialog::getExistingDirectory(over, title, from);
    };

    auto* title = new QLabel(tr("Start or continue a game"), this);
    QFont bold;
    bold.setBold(true);  // and nothing else, so that the size is still the window's
    title->setFont(bold);

    form_ = new QWidget(this);
    // One row: the label, its box, and the button that opens the picker.
    const auto row_of = [this](const QString& label, const QString& name,
                               const QString& accessible, const QString& hint,
                               const QString& pick) {
        auto* box = new QLineEdit(form_);
        box->setObjectName(name);
        box->setAccessibleName(accessible);
        box->setPlaceholderText(hint);
        auto* text = new QLabel(label, form_);
        text->setBuddy(box);
        auto* button = new QPushButton(tr("Choose…"), form_);
        button->setObjectName(name + "_browse"_L1);
        button->setAccessibleName(pick);
        button->setAutoDefault(true);
        auto* grid = static_cast<QGridLayout*>(form_->layout());
        const int row = grid->rowCount();
        grid->addWidget(text, row, 0);
        grid->addWidget(box, row, 1);
        grid->addWidget(button, row, 2);
        connect(box, &QLineEdit::returnPressed, this, &StartPanel::ask_to_begin);
        return std::pair(box, button);
    };
    auto* grid = new QGridLayout(form_);
    grid->setContentsMargins(0, 0, 0, 0);
    const auto [experience_box, experience_pick] =
        row_of(tr("&Game folder"), u"start_experience"_s, tr("Game folder"),
               tr("The folder that holds the game's experience.toml"),
               tr("Choose the game folder"));
    const auto [save_box, save_pick] =
        row_of(tr("Sa&ve folder"), u"start_save"_s, tr("Save folder"),
               tr("The folder in which your game is kept"), tr("Choose the save folder"));
    experience_ = experience_box;
    save_ = save_box;

    note_ = new QLabel(form_);
    note_->setObjectName(u"start_note"_s);
    note_->setTextFormat(Qt::PlainText);
    note_->setWordWrap(true);
    grid->addWidget(note_, grid->rowCount(), 1, 1, 2);

    begin_ = new QPushButton(tr("S&tart"), form_);
    begin_->setObjectName(u"start_begin"_s);
    begin_->setAccessibleName(tr("Start"));
    begin_->setAutoDefault(true);
    grid->addWidget(begin_, grid->rowCount(), 1, Qt::AlignLeft);

    message_ = new QLabel(this);
    message_->setObjectName(u"start_message"_s);
    message_->setTextFormat(Qt::PlainText);
    message_->setWordWrap(true);
    // It may hold a command to copy, with the keyboard too.
    message_->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    message_->setFocusPolicy(Qt::StrongFocus);

    problems_place_ = new QWidget(this);
    problems_ = new QPlainTextEdit(problems_place_);
    problems_->setObjectName(u"start_problems"_s);
    problems_->setAccessibleName(tr("Problems"));
    problems_->setReadOnly(true);
    problems_->setTabChangesFocus(true);
    problems_->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    auto* problems_label = new QLabel(tr("P&roblems"), problems_place_);
    problems_label->setBuddy(problems_);
    auto* problems_layout = new QVBoxLayout(problems_place_);
    problems_layout->setContentsMargins(0, 0, 0, 0);
    problems_layout->addWidget(problems_label);
    problems_layout->addWidget(problems_);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(title);
    layout->addWidget(form_);
    layout->addWidget(message_);
    layout->addWidget(problems_place_, 1);
    layout->addStretch();  // takes the space that is left when there are no problems

    connect(experience_, &QLineEdit::textEdited, this, &StartPanel::game_chosen);
    connect(experience_, &QLineEdit::textChanged, this, &StartPanel::save_changed);
    connect(experience_pick, &QPushButton::clicked, this, [this] {
        const QString picked =
            pick_folder(this, tr("Choose the game folder"), nearest_folder(experience()));
        if (picked.isEmpty()) return;
        experience_->setText(QDir::toNativeSeparators(picked));
        game_chosen();
    });
    connect(save_, &QLineEdit::textEdited, this, [this] { save_chosen_ = !save().isEmpty(); });
    connect(save_, &QLineEdit::textChanged, this, &StartPanel::save_changed);
    connect(save_pick, &QPushButton::clicked, this, [this] {
        const QString picked =
            pick_folder(this, tr("Choose the save folder"), nearest_folder(save()));
        if (picked.isEmpty()) return;
        save_->setText(QDir::toNativeSeparators(picked));
        save_chosen_ = true;
    });
    connect(begin_, &QPushButton::clicked, this, &StartPanel::ask_to_begin);

    setFocusProxy(experience_);
    save_changed();
    say({});
}

void StartPanel::fill(const QString& experience, const QString& save, bool chosen) {
    experience_->setText(QDir::toNativeSeparators(experience));
    save_->setText(QDir::toNativeSeparators(save));
    save_chosen_ = chosen;
}

void StartPanel::show_anew() {
    save_chosen_ = false;
    save_changed();  // the folder may hold a game by now
    say({});
}

void StartPanel::set_checking(bool checking) {
    if (checking) {
        say(tr("Checking the engine and the game."));
        QWidget* const focused = window()->focusWidget();
        had_focus_ = form_->isAncestorOf(focused) ? focused : nullptr;
        form_->setEnabled(false);
    } else {
        say({});
        form_->setEnabled(true);
        if (had_focus_ && isVisible()) had_focus_->setFocus();
        had_focus_ = nullptr;
    }
}

void StartPanel::say(const QString& message, const QString& problems) {
    message_->setText(message);
    message_->setVisible(!message.isEmpty());
    problems_->setPlainText(problems);
    problems_place_->setVisible(!problems.isEmpty());
}

void StartPanel::showEvent(QShowEvent* event) {
    save_changed();
    QWidget::showEvent(event);
}

QString StartPanel::experience() const {
    return typed_path(experience_);
}

QString StartPanel::save() const {
    return typed_path(save_);
}

void StartPanel::game_chosen() {
    if (!save_chosen_) save_->setText(QDir::toNativeSeparators(usual_save(experience())));
}

void StartPanel::save_changed() {
    if (save().isEmpty()) {
        note_->clear();
    } else if (holds_a_game(save())) {
        note_->setText(tr("The game in this folder will be continued."));
    } else {
        note_->setText(tr("A new game will start in this folder."));
    }
    begin_->setEnabled(!experience().isEmpty() && !save().isEmpty());
}

void StartPanel::ask_to_begin() {
    if (!experience().isEmpty() && !save().isEmpty()) Q_EMIT begin(experience(), save());
}

}  // namespace app
