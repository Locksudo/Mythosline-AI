// The settings panel (app/DESIGN.md, section 10). It shows the settings and says when one has been
// changed; the window keeps them.
#pragma once
#include <QString>
#include <QWidget>
#include <functional>

#include "core/settings.hpp"

class QLabel;
class QLineEdit;

namespace app {

class TextSizeBox;  // in settings_panel.cpp

class SettingsPanel : public QWidget {
    Q_OBJECT
public:
    explicit SettingsPanel(QWidget* parent = nullptr);

    // Lets the user pick a program, beginning at `from`, and gives it, or nothing. It opens the
    // system's own picker; a test, with nobody to answer that, puts a function of its own here.
    std::function<QString(QWidget* parent, const QString& title, const QString& from)> pick_program;

    void fill(const Settings& settings);
    // The engine used when the box is empty, shown in the empty box; empty when there is none.
    void set_usual_engine(const QString& engine);
    void say_engine(const QString& found);
    // The settings file could not be written; empty: it was.
    void say_not_written(const QString& path);
    // Takes what stands in the engine's box as the user's choice, though they have not left it yet.
    void commit();

Q_SIGNALS:
    void engine_changed(const QString& engine);  // may be empty
    void text_size_changed(int points);          // 0: the system's own

private:
    QLineEdit* engine_;
    QLabel* engine_note_;
    TextSizeBox* text_size_;
    QLabel* not_written_;
    QString engine_known_;  // the path the window has been told
};

}  // namespace app
