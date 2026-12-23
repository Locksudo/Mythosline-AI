// The app's one window (main_window.hpp): the bar, its places, and what happens between them.
#include "screens/main_window.hpp"

#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QHBoxLayout>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStringList>
#include <QVBoxLayout>

#include "core/programs.hpp"
#include "core/start.hpp"
#include "screens/play_screen.hpp"
#include "screens/settings_panel.hpp"
#include "screens/start_panel.hpp"

using namespace Qt::StringLiterals;

namespace app {

namespace {

// `panel` in an area that scrolls when the text is so large that the window cannot hold it.
QWidget* scrolling(QWidget* panel) {
    auto* area = new QScrollArea;
    area->setWidget(panel);
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setFocusPolicy(Qt::NoFocus);  // it is no control: Tab goes to what is in it
    return area;
}

// Where a folder is, whatever directory the app is next started in.
QString whole_path(const QString& path) {
    return path.isEmpty() ? path : QDir::cleanPath(QDir(path).absolutePath());
}

// What the engine wrote on standard error, without the sentence that is shown already: the engine
// writes that there too, as its last line.
QString problems_beside(const QString& sentence, const QString& problems) {
    QStringList lines = problems.trimmed().split(u'\n');
    if (lines.constLast().trimmed() == sentence.trimmed()) lines.removeLast();
    return lines.join(u'\n').trimmed();
}

}  // namespace

MainWindow::MainWindow(const Launch& launch, QWidget* parent)
    : QMainWindow(parent),
      launch_(launch),
      settings_file_(launch.settings.isEmpty() ? settings_path() : launch.settings),
      settings_(read_settings(settings_file_)) {
    setWindowTitle(u"Mythosline"_s);

    auto* central = new QWidget(this);
    auto* bar = new QWidget(central);
    const auto place_button = [bar](const QString& name) {
        auto* button = new QPushButton(bar);
        button->setObjectName(name);
        button->setCheckable(true);  // the one that is down is the place that is shown
        button->setAutoDefault(true);
        return button;
    };
    play_button_ = place_button(u"place_play"_s);
    settings_button_ = place_button(u"place_settings"_s);
    settings_button_->setText(tr("&Settings"));
    settings_button_->setAccessibleName(tr("Settings"));
    mark_play(false);
    auto* bar_layout = new QVBoxLayout(bar);
    bar_layout->setContentsMargins(0, 0, 0, 0);
    bar_layout->addWidget(play_button_);
    bar_layout->addStretch();
    bar_layout->addWidget(settings_button_);

    start_panel_ = new StartPanel;
    start_place_ = scrolling(start_panel_);
    play_screen_ = new PlayScreen(session_);
    play_place_ = new QStackedWidget;
    play_place_->addWidget(start_place_);
    play_place_->addWidget(play_screen_);
    settings_panel_ = new SettingsPanel;
    places_ = new QStackedWidget(central);
    places_->addWidget(play_place_);
    places_->addWidget(scrolling(settings_panel_));

    auto* layout = new QHBoxLayout(central);
    layout->addWidget(bar);
    layout->addWidget(places_, 1);
    setCentralWidget(central);

    connect(play_button_, &QPushButton::clicked, this, [this] { show_place(Place::Play); });
    connect(settings_button_, &QPushButton::clicked, this, [this] { show_place(Place::Settings); });
    connect(start_panel_, &StartPanel::begin, this,
            [this](const QString& experience, const QString& save) {
                SessionOptions options;
                options.experience = whole_path(experience);
                options.save = whole_path(save);
                begin(options);
            });
    connect(play_screen_, &PlayScreen::back_to_start, this, &MainWindow::show_start_panel);
    connect(settings_panel_, &SettingsPanel::engine_changed, this, [this](const QString& engine) {
        change_settings([&engine](Settings& settings) { settings.engine = engine; });
        look_for_engine();
        describe_engine();
    });
    connect(settings_panel_, &SettingsPanel::text_size_changed, this, [this](int points) {
        change_settings([points](Settings& settings) { settings.text_size = points; });
        apply_text_size();
    });
    connect(&session_, &Session::changed, this, &MainWindow::follow_turn);
    connect(&session_, &Session::ended, this, &MainWindow::run_ended);

    // The game and the save that the command line names come before the last ones played.
    const QString experience =
        launch.experience.isEmpty() ? settings_.last_experience : whole_path(launch.experience);
    QString save = whole_path(launch.save);
    if (save.isEmpty() && experience == settings_.last_experience) save = settings_.last_save;
    if (save.isEmpty()) save = usual_save(experience);
    start_panel_->fill(experience, save, !launch.save.isEmpty());
    settings_panel_->fill(settings_);
    apply_text_size();
    look_for_engine();
    show_place(Place::Play);
    start_panel_->setFocus();

    // 1100 by 750, or most of a screen too small for that with its bars and the window's frame.
    setMinimumSize(700, 450);
    resize(QSize(1100, 750).boundedTo(screen()->availableSize() * 0.9));

    if (launch.start_now()) {
        SessionOptions options;
        options.experience = experience;
        if (launch.scripted.isEmpty()) options.save = save;
        options.scripted = launch.scripted;
        begin(options);
    }
}

// The screens go before what they speak to and speak of: the session above all. The box of the
// engine's path speaks as it loses the keyboard, and here there is no more to do about it.
MainWindow::~MainWindow() {
    settings_panel_->disconnect(this);
    delete takeCentralWidget();
}

Session& MainWindow::session() {
    return session_;
}

void MainWindow::closeEvent(QCloseEvent* event) {
    settings_panel_->commit();
    const State state = session_.table().state;
    if (state == State::NotRunning || state == State::Ended) {
        start_check_.reset();  // or its answer could start a session behind a window that is shut
        QMainWindow::closeEvent(event);
        return;
    }
    event->ignore();
    show_place(Place::Play);  // which says what is waited for, and offers to stop at once
    if (closing_) return;
    closing_ = true;
    session_.leave();
}

void MainWindow::show_place(Place place) {
    const bool play = place == Place::Play;
    places_->setCurrentIndex(play ? 0 : 1);
    for (QPushButton* button : {play_button_, settings_button_}) {
        const bool here = (button == play_button_) == play;
        button->setChecked(here);
        QFont font;
        font.setBold(here);  // in dark colours, a button that is down looks much like the other
        button->setFont(font);
    }
    if (play) {
        mark_play(false);
    } else {
        describe_engine();
    }
}

void MainWindow::mark_play(bool turn_ended) {
    play_button_->setText(turn_ended ? tr("&Play •") : tr("&Play"));
    play_button_->setAccessibleName(turn_ended ? tr("Play: a turn has ended") : tr("Play"));
}

void MainWindow::show_start_panel() {
    start_panel_->show_anew();
    look_for_engine();
    play_place_->setCurrentWidget(start_place_);
}

QString MainWindow::engine() const {
    if (!launch_.engine.isEmpty()) return launch_.engine;
    return find_engine(QCoreApplication::applicationDirPath(), settings_.engine);
}

// Says on the start panel that there is no engine, or no longer says it.
void MainWindow::look_for_engine() {
    const QString found = engine();
    settings_panel_->set_usual_engine(found);
    if (found.isEmpty()) {
        start_panel_->say(tr("The engine, mythosline, was not found beside this app. You can say "
                             "where it is in Settings."));
    } else if (engine_missing_) {
        start_panel_->say({});
    }
    engine_missing_ = found.isEmpty();
}

// Says in Settings what is at the engine's path there, or, with none, what is played with anyway.
void MainWindow::describe_engine() {
    engine_check_ = std::make_unique<QObject>();
    const QString used = engine();
    const QString asked = settings_.engine.isEmpty() ? used : settings_.engine;
    if (asked.isEmpty()) {
        settings_panel_->say_engine(tr("mythosline was not found beside this app."));
        return;
    }
    settings_panel_->say_engine({});
    QString instead;
    if (!used.isEmpty() && used != asked) {
        instead = u'\n' + tr("The engine at %1 comes first, so that one is used.")
                              .arg(QDir::toNativeSeparators(used));
    }
    check_engine(asked, engine_check_.get(), [this, instead](bool, const QString& found) {
        settings_panel_->say_engine(found + instead);
    });
}

void MainWindow::change_settings(const std::function<void(Settings&)>& change) {
    change(settings_);
    // Another window of the app may have written the file since: only this change goes into it.
    Settings kept = read_settings(settings_file_);
    change(kept);
    const bool written = write_settings(settings_file_, kept);
    settings_panel_->say_not_written(written ? QString() : settings_file_);
}

void MainWindow::apply_text_size() {
    QFont font;
    if (settings_.text_size > 0) font.setPointSize(settings_.text_size);
    centralWidget()->setFont(font);
}

void MainWindow::begin(const SessionOptions& options) {
    look_for_engine();
    if (engine_missing_) return;
    SessionOptions checked = options;
    checked.engine = engine();
    checked.log = launch_.log;
    start_panel_->set_checking(true);
    start_check_ = std::make_unique<QObject>();
    check_start(checked.engine, checked.experience, start_check_.get(),
                [this, checked](const StartCheck& check) {
                    start_panel_->set_checking(false);
                    if (!check.good) {
                        start_panel_->say(check.text, check.problems);
                        return;
                    }
                    if (checked.scripted.isEmpty()) {  // a test case leaves no game to come back to
                        change_settings([&checked](Settings& settings) {
                            settings.last_experience = checked.experience;
                            settings.last_save = checked.save;
                        });
                    }
                    play_place_->setCurrentWidget(play_screen_);
                    if (play_screen_->isVisible()) play_screen_->setFocus();
                    session_.start(checked);
                });
}

// Marks Play when a turn ends while the user is elsewhere.
void MainWindow::follow_turn() {
    const QList<Entry>& story = session_.table().story;
    const bool plays = !story.isEmpty() && story.constLast().status == Entry::Status::Playing;
    if (turn_plays_ && !plays && places_->currentIndex() != 0) mark_play(true);
    turn_plays_ = plays;
}

void MainWindow::run_ended(const Ending& how) {
    follow_turn();
    if (closing_) {
        closing_ = false;
        close();
        return;
    }
    const bool refused = how.how == Ending::How::NotStarted;
    const bool cancelled = how.how == Ending::How::Stopped;
    if ((!refused && !cancelled) || !session_.table().story.isEmpty()) return;
    show_start_panel();
    if (!refused) return;
    QString said = how.text;
    const QString more = advice(how.reason, session_.options());
    if (!more.isEmpty()) said += u"\n\n"_s + more;
    start_panel_->say(said, problems_beside(how.text, how.problems));
}

}  // namespace app
