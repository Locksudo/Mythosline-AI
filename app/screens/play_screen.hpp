// The Play screen (app/DESIGN.md, section 8). It draws what the session holds and passes on what
// the user does; it keeps nothing about the game itself.
#pragma once
#include <QWidget>
#include <optional>

#include "core/session.hpp"

class QBoxLayout;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QScrollArea;

namespace app {

class StoryView;
class Words;

class PlayScreen : public QWidget {
    Q_OBJECT
public:
    explicit PlayScreen(Session& session, QWidget* parent = nullptr);

Q_SIGNALS:
    void back_to_start();  // the run is over, and the user wants the start panel

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void follow(const Change& change);
    void line_refused(const QString& text, const QString& line);
    void run_ended(const Ending& how);
    void enter_pressed();
    void send();
    void carry_on();

    void show_state();  // the message, and what can be pressed and typed in
    void show_side();   // the status lines and the tokens
    QString message() const;
    bool ceiling_stops() const;
    bool has_save() const;

    void fit_to_letters();
    void arrange();
    void keep_in_sight(QWidget* control);

    Session& session_;

    // About the run that goes on, or the last one. The session has no more to say about these.
    std::optional<Ending> ending_;  // how it ended
    QString refusal_;               // why the engine did not take what was sent last
    bool began_empty_ = true;       // there was no story on screen when it began
    bool ready_ = false;            // its status lines and tokens are known
    // When the line that is being played was sent, or when the line box went off for an opening.
    bool line_had_keyboard_ = false;

    QScrollArea* page_;  // all of the screen, which scrolls when the letters are too large for it
    QBoxLayout* columns_;
    QLabel* continued_note_;
    StoryView* story_;
    QBoxLayout* message_row_;
    QLabel* message_;
    QBoxLayout* buttons_;
    QPushButton* retry_;
    QPushButton* carry_on_;
    QPushButton* stop_;
    QPushButton* open_again_;
    QPushButton* back_to_start_;
    QBoxLayout* line_row_;
    QPlainTextEdit* line_;
    QPushButton* send_;
    QScrollArea* side_;
    Words* status_;
    Words* tokens_;
    QPushButton* leave_;
};

}  // namespace app
