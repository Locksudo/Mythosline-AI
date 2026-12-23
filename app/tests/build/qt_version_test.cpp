// app_qt_version: the Qt that runs is the one the app was built with, or newer, and at least 6.4.
#include <QTest>
#include <QVersionNumber>

class QtVersionTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void runs_with_the_version_it_was_built_with_or_newer() {
        const QVersionNumber running = QVersionNumber::fromString(QLatin1StringView(qVersion()));
        const QVersionNumber built(QT_VERSION_MAJOR, QT_VERSION_MINOR, QT_VERSION_PATCH);
        qInfo("built with Qt %s, running with Qt %s", QT_VERSION_STR, qVersion());
        QVERIFY(running >= built);
        QVERIFY(running >= QVersionNumber(6, 4));
    }
};

QTEST_GUILESS_MAIN(QtVersionTest)
#include "qt_version_test.moc"
