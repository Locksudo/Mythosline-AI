// The start panel, where a game and a save are chosen (app/DESIGN.md, sections 5 and 10). It asks
// for a start and shows why there was none; the window does the rest.
#pragma once
#include <QString>
#include <QWidget>
#include <functional>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QShowEvent;

namespace app {

class StartPanel : public QWidget {
    Q_OBJECT
public:
    explicit StartPanel(QWidget* parent = nullptr);

    // Lets the user pick a folder, beginning at `from`, and gives it, or nothing. It opens the
    // system's own picker; a test, with nobody to answer that, puts a function of its own here.
    std::function<QString(QWidget* parent, const QString& title, const QString& from)> pick_folder;

    // Puts both folders in their boxes. `chosen`: the user named the save, on the command line.
    void fill(const QString& experience, const QString& save, bool chosen);
    // The panel is shown anew, not only seen again after a look at the settings: what it said is
    // gone, and a save that was typed before may be replaced again.
    void show_anew();
    // While the engine and the game are checked, the controls are off and the panel says so.
    void set_checking(bool checking);
    // Why there is no session, and the problems the engine printed; both may be empty.
    void say(const QString& message, const QString& problems = {});

Q_SIGNALS:
    void begin(const QString& experience, const QString& save);  // neither is empty

protected:
    void showEvent(QShowEvent* event) override;

private:
    QString experience() const;
    QString save() const;
    void game_chosen();
    void save_changed();
    void ask_to_begin();

    QWidget* form_;
    QLineEdit* experience_;
    QLineEdit* save_;
    QLabel* note_;
    QPushButton* begin_;
    QLabel* message_;
    QWidget* problems_place_;
    QPlainTextEdit* problems_;
    bool save_chosen_ = false;     // typed or picked since the panel was shown
    QWidget* had_focus_ = nullptr;  // before the controls went off
};

}  // namespace app
