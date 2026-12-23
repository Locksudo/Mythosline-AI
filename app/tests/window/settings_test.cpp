// app_settings: the settings file, always one in APP_TEST_WORK and never a person's own.
#include <QFile>
#include <QTest>

#include "core/settings.hpp"

using namespace Qt::StringLiterals;

namespace {

const QString kWork = qEnvironmentVariable("APP_TEST_WORK");

QByteArray content(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool put(const QString& path, const QByteArray& text) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(text) == text.size();
}

}  // namespace

class SettingsTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void begins_with_the_defaults() {
        const app::Settings none = app::read_settings(kWork + u"/none.ini"_s);
        QCOMPARE(none.engine, QString());
        QCOMPARE(none.text_size, 0);
        QCOMPARE(none.last_experience, QString());
        QCOMPARE(none.last_save, QString());
        QVERIFY(!QFile::exists(kWork + u"/none.ini"_s));
    }

    void reads_back_what_was_written() {
        const QString path = kWork + u"/a new folder/app.ini"_s;
        app::Settings settings;
        settings.engine = u"C:/Program Files, all/mythosline.exe"_s;
        settings.text_size = 14;
        settings.last_experience = u"/home/\u03c0\u03b1\u03b9\u03c7\u03bd\u03af\u03b4\u03b9"_s;
        settings.last_save = u"/home/two words/a save"_s;
        QVERIFY(app::write_settings(path, settings));
        const app::Settings read = app::read_settings(path);
        QCOMPARE(read.engine, settings.engine);
        QCOMPARE(read.text_size, settings.text_size);
        QCOMPARE(read.last_experience, settings.last_experience);
        QCOMPARE(read.last_save, settings.last_save);
        for (const char* heading : {"[programs]", "[display]", "[last]", "text_size=14"}) {
            QVERIFY2(content(path).contains(heading), heading);
        }
    }

    void leaves_alone_what_it_does_not_know() {
        const QString path = kWork + u"/newer.ini"_s;
        QVERIFY(put(path, "[chronicles]\nsize=1\n1\\title=Edinburgh\n\n"
                          "[display]\ntext_size=10\nmargin=3\n"));
        app::Settings settings = app::read_settings(path);
        QCOMPARE(settings.text_size, 10);
        settings.text_size = 12;
        QVERIFY(app::write_settings(path, settings));
        const QByteArray now = content(path);
        for (const char* line : {"size=1", "1\\title=Edinburgh", "margin=3", "text_size=12"}) {
            QVERIFY2(now.contains(line), now.constData());
        }
    }

    void keeps_a_size_within_its_limits() {
        const QString path = kWork + u"/size.ini"_s;
        const std::pair<QByteArray, int> sizes[] = {
            {"7", 8}, {"8", 8}, {"32", 32}, {"400", 32}, {"0", 0}, {"-3", 0}, {"large", 0}};
        for (const auto& [written, read] : sizes) {
            const QString file = path + QString::fromLatin1(written);
            QVERIFY(put(file, "[display]\ntext_size=" + written + '\n'));
            QCOMPARE(app::read_settings(file).text_size, read);
        }
    }

    void says_when_it_cannot_write() {
        const QString file = kWork + u"/a file"_s;
        QVERIFY(put(file, "no folder"));
        QVERIFY(!app::write_settings(file + u"/app.ini"_s, app::Settings{}));
        QCOMPARE(content(file), QByteArray("no folder"));
    }

    void has_its_place_in_the_users_own_folder() {
        const QString path = app::settings_path();
        QVERIFY2(path.endsWith("/Mythosline/mythosline-app.ini"_L1), qPrintable(path));
    }
};

QTEST_GUILESS_MAIN(SettingsTest)
#include "settings_test.moc"
