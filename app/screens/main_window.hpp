// The app's one window (app/DESIGN.md, section 8).
#pragma once
#include <QMainWindow>
#include <functional>
#include <memory>

#include "core/launch.hpp"
#include "core/session.hpp"
#include "core/settings.hpp"

class QPushButton;
class QStackedWidget;

namespace app {

class PlayScreen;
class SettingsPanel;
class StartPanel;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const Launch& launch, QWidget* parent = nullptr);
    Session& session();
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    enum class Place { Play, Settings };

    void show_place(Place place);
    void mark_play(bool turn_ended);
    void show_start_panel();

    QString engine() const;  // the one to play with; empty when there is none
    void look_for_engine();
    void describe_engine();
    void change_settings(const std::function<void(Settings&)>& change);
    void apply_text_size();

    void begin(const SessionOptions& options);
    void follow_turn();
    void run_ended(const Ending& how);

    Session session_;
    Launch launch_;
    QString settings_file_;
    Settings settings_;

    QPushButton* play_button_;
    QPushButton* settings_button_;
    QStackedWidget* places_;
    QStackedWidget* play_place_;  // the start panel or the Play screen
    QWidget* start_place_;        // the start panel, in the area that scrolls it
    StartPanel* start_panel_;
    PlayScreen* play_screen_;
    SettingsPanel* settings_panel_;

    // Each holds the question a program is being asked: a new one takes the place of an old one.
    std::unique_ptr<QObject> start_check_;
    std::unique_ptr<QObject> engine_check_;
    bool engine_missing_ = false;  // and the start panel says so
    bool turn_plays_ = false;      // the story's last entry is still being played
    bool closing_ = false;         // the window shuts when the run has ended
};

}  // namespace app
