// The app's settings: one plain-text file (app/DESIGN.md, section 10). The key is never in it.
#pragma once
#include <QString>

namespace app {

struct Settings {
    QString engine;           // [programs] engine
    int text_size = 0;        // [display] text_size, in points; 0: the system's own
    QString last_experience;  // [last] experience
    QString last_save;        // [last] save
};

QString settings_path();  // the file in the user's own settings folder
Settings read_settings(const QString& path);
bool write_settings(const QString& path, const Settings& settings);  // false: not written

}  // namespace app
