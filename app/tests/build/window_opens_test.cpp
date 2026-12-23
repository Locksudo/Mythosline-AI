// app_window_opens: the app's window is shown, has its title, and closes, which ends the program.
#include <QTest>
#include <QTimer>

#include "core/launch.hpp"
#include "screens/main_window.hpp"

using namespace Qt::StringLiterals;

class WindowOpensTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void opens_with_its_title_and_closes() {
        QCOMPARE(QGuiApplication::platformName(), u"offscreen"_s);
        app::Launch launch;
        launch.settings = qEnvironmentVariable("APP_TEST_WORK") + u"/app.ini"_s;
        app::MainWindow window{launch};
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QCOMPARE(window.windowTitle(), u"Mythosline"_s);

        QTimer::singleShot(0, &window, &QWidget::close);
        QCOMPARE(QApplication::exec(), 0);
        QVERIFY(!window.isVisible());
    }
};

QTEST_MAIN(WindowOpensTest)
#include "window_opens_test.moc"
