// The settings panel (settings_panel.hpp).
#include "screens/settings_panel.hpp"

#include <QApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontInfo>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace app {

// The size of text in points, with the system's own as the step below the smallest. A list to
// choose from would do as well, but on Linux Qt gives a screen reader what is chosen in a list as
// its name, and not the name it was given.
class TextSizeBox : public QSpinBox {
public:
    explicit TextSizeBox(QWidget* parent) : QSpinBox(parent) {
        setRange(kSystem, 32);
        setSpecialValueText(SettingsPanel::tr("The system's own"));
        setSuffix(SettingsPanel::tr(" points"));
    }

    int points() const { return value() == kSystem ? 0 : value(); }
    void set_points(int points) { setValue(points == 0 ? kSystem : points); }

    // A step up from the system's own size begins there, and not at the smallest.
    void stepBy(int steps) override {
        if (value() == kSystem && steps > 0) {
            setValue(QFontInfo(QApplication::font()).pointSize() + steps);
        } else {
            QSpinBox::stepBy(steps);
        }
    }

private:
    static constexpr int kSystem = 7;
};

SettingsPanel::SettingsPanel(QWidget* parent) : QWidget(parent) {
    pick_program = [](QWidget* over, const QString& title, const QString& from) {
#ifdef Q_OS_WIN
        return QFileDialog::getOpenFileName(over, title, from, tr("Programs (*.exe)"));
#else
        return QFileDialog::getOpenFileName(over, title, from);
#endif
    };

    auto* title = new QLabel(tr("Settings"), this);
    QFont bold;
    bold.setBold(true);  // and nothing else, so that the size is still the window's
    title->setFont(bold);

    engine_ = new QLineEdit(this);
    engine_->setObjectName(u"settings_engine"_s);
    engine_->setAccessibleName(tr("Engine"));
    auto* engine_label = new QLabel(tr("&Engine"), this);
    engine_label->setBuddy(engine_);
    auto* engine_pick = new QPushButton(tr("Choose…"), this);
    engine_pick->setObjectName(u"settings_engine_browse"_s);
    engine_pick->setAccessibleName(tr("Choose the engine"));
    engine_pick->setAutoDefault(true);
    engine_note_ = new QLabel(this);
    engine_note_->setObjectName(u"settings_engine_note"_s);
    engine_note_->setTextFormat(Qt::PlainText);
    engine_note_->setWordWrap(true);

    text_size_ = new TextSizeBox(this);
    text_size_->setObjectName(u"settings_text_size"_s);
    text_size_->setAccessibleName(tr("Text size"));
    auto* text_size_label = new QLabel(tr("Te&xt size"), this);
    text_size_label->setBuddy(text_size_);

    not_written_ = new QLabel(this);
    not_written_->setObjectName(u"settings_not_written"_s);
    not_written_->setTextFormat(Qt::PlainText);
    not_written_->setWordWrap(true);
    not_written_->hide();

    auto* grid = new QGridLayout;
    grid->addWidget(engine_label, 0, 0);
    grid->addWidget(engine_, 0, 1);
    grid->addWidget(engine_pick, 0, 2);
    grid->addWidget(engine_note_, 1, 1, 1, 2);
    grid->addWidget(text_size_label, 2, 0);
    grid->addWidget(text_size_, 2, 1, 1, 2, Qt::AlignLeft);
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(title);
    layout->addLayout(grid);
    layout->addWidget(not_written_);
    layout->addStretch();

    connect(engine_, &QLineEdit::editingFinished, this, &SettingsPanel::commit);
    connect(engine_pick, &QPushButton::clicked, this, [this] {
        const QString now = QDir::fromNativeSeparators(engine_->text().trimmed());
        const QString picked = pick_program(this, tr("Choose the engine"),
                                            now.isEmpty() ? now : QFileInfo(now).path());
        if (picked.isEmpty()) return;
        engine_->setText(QDir::toNativeSeparators(picked));
        commit();
    });
    connect(text_size_, &QSpinBox::valueChanged, this,
            [this] { Q_EMIT text_size_changed(text_size_->points()); });
}

void SettingsPanel::fill(const Settings& settings) {
    engine_known_ = settings.engine;
    engine_->setText(QDir::toNativeSeparators(settings.engine));
    const QSignalBlocker unsaid(text_size_);  // the window knows
    text_size_->set_points(settings.text_size);
}

void SettingsPanel::set_usual_engine(const QString& engine) {
    engine_->setPlaceholderText(QDir::toNativeSeparators(engine));
}

void SettingsPanel::say_engine(const QString& found) {
    engine_note_->setText(found);
}

void SettingsPanel::say_not_written(const QString& path) {
    not_written_->setText(
        tr("The settings could not be written to %1, so they last only until the app is closed.")
            .arg(QDir::toNativeSeparators(path)));
    not_written_->setVisible(!path.isEmpty());
}

void SettingsPanel::commit() {
    const QString typed = engine_->text().trimmed();
    const QString engine =
        typed.isEmpty() ? QString()
                        : QDir::cleanPath(QFileInfo(QDir::fromNativeSeparators(typed))
                                              .absoluteFilePath());
    if (engine == engine_known_) return;
    engine_known_ = engine;
    Q_EMIT engine_changed(engine);
}

}  // namespace app
