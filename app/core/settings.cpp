// The app's settings file (settings.hpp).
#include "core/settings.hpp"

#include <QSettings>
#include <QtGlobal>

using namespace Qt::StringLiterals;

namespace app {

namespace {

constexpr auto kEngine = "programs/engine"_L1;
constexpr auto kTextSize = "display/text_size"_L1;
constexpr auto kLastExperience = "last/experience"_L1;
constexpr auto kLastSave = "last/save"_L1;

}  // namespace

QString settings_path() {
    return QSettings(QSettings::IniFormat, QSettings::UserScope, u"Mythosline"_s,
                     u"mythosline-app"_s)
        .fileName();
}

Settings read_settings(const QString& path) {
    const QSettings file(path, QSettings::IniFormat);
    Settings settings;
    settings.engine = file.value(kEngine).toString();
    // A person may have written the file by hand: a size past the limits becomes the nearest one.
    const int size = file.value(kTextSize).toInt();
    settings.text_size = size <= 0 ? 0 : qBound(8, size, 32);
    settings.last_experience = file.value(kLastExperience).toString();
    settings.last_save = file.value(kLastSave).toString();
    return settings;
}

bool write_settings(const QString& path, const Settings& settings) {
    QSettings file(path, QSettings::IniFormat);
    file.setValue(kEngine, settings.engine);
    file.setValue(kTextSize, settings.text_size);
    file.setValue(kLastExperience, settings.last_experience);
    file.setValue(kLastSave, settings.last_save);
    file.sync();
    return file.status() == QSettings::NoError;
}

}  // namespace app
