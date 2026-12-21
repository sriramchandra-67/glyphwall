#include "Controller.hpp"
#include "Library.hpp"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QtTest>

class PickerWindow : public QObject {
    Q_OBJECT
  private slots:
    void previewAndEdit() {
        Controller picker;
        Library library;
        QQmlApplicationEngine engine;
        picker.install(&engine);
        library.install(&engine);
        connect(&library, &Library::selected, &picker, &Controller::choose);
        engine.rootContext()->setContextProperty("library", &library);
        engine.rootContext()->setContextProperty("picker", &picker);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto w = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        QVERIFY(w);
        QVERIFY(QTest::qWaitForWindowExposed(w));
        auto apply = w->findChild<QQuickItem*>("apply");
        auto settings = w->findChild<QQuickItem*>("settings");
        auto preview = w->findChild<QQuickItem*>("preview");
        QVERIFY(apply && settings && preview);
        auto click = [w](QQuickItem* button) {
            auto point = button->mapToScene(button->boundingRect().center()).toPoint();
            QVERIFY(button->isVisible() && button->isEnabled());
            QVERIFY(QRect(QPoint(), w->size()).contains(point));
            QTest::mouseClick(w, Qt::LeftButton, Qt::NoModifier, point);
        };
        library.openFolder(
            QUrl::fromLocalFile(qEnvironmentVariable("GLYPHFALL_ROOT") + "/examples/media"));
        QTRY_COMPARE(picker.sourceName(), QString("landscape.png"));
        QVERIFY(apply->isEnabled() && !picker.canReplay());
        QCOMPARE(picker.settings()["duration-ms"].toInt(), 5000);
        click(settings);
        auto duration = w->findChild<QQuickItem*>("duration");
        QVERIFY(duration);
        QTest::qWait(100);
        click(duration);
        QTest::keyClick(w, Qt::Key_A, Qt::ControlModifier);
        for (auto digit : {Qt::Key_4, Qt::Key_3, Qt::Key_2, Qt::Key_1})
            QTest::keyClick(w, digit);
        QCOMPARE(picker.settings()["duration-ms"].toInt(), 4321);
        auto cap = w->findChild<QQuickItem*>("maxCols");
        QVERIFY(cap && cap->isVisible());
        QCOMPARE(cap->property("value").toInt(), 200);
        click(cap);
        QTest::keyClick(w, Qt::Key_A, Qt::ControlModifier);
        for (auto digit : {Qt::Key_1, Qt::Key_4, Qt::Key_9})
            QTest::keyClick(w, digit);
        QCOMPARE(picker.settings()["max-cols"].toInt(), 149);
        click(settings);
        QTRY_COMPARE(picker.settings()["duration-ms"].toInt(), 4321);
        QCOMPARE(picker.settings()["max-cols"].toInt(), 149);
        picker.edit("transition", "none");
        click(preview);
        QTRY_VERIFY_WITH_TIMEOUT(!picker.rendering(), 10000);
        QVERIFY2(apply->isEnabled(), qPrintable(picker.message()));
        auto reference = picker.reference();
        auto frame = picker.frameUrl();
        w->resize(600, 440);
        QTest::qWait(120);
        click(settings);
        QTRY_VERIFY(settings->property("checked").toBool());
        QVERIFY(apply->isEnabled() && apply->isVisible());
        QCOMPARE(picker.reference(), reference);
        QCOMPARE(picker.frameUrl(), frame);
        QTest::keyClick(w, Qt::Key_Escape);
        QTRY_VERIFY(!settings->property("checked").toBool());
        QVERIFY(w->isVisible() && apply->isEnabled());
        picker.edit("mono", true);
        QTRY_VERIFY(apply->isEnabled() && !picker.canReplay());
        QVERIFY(picker.stale());
        QCOMPARE(picker.frameUrl(), frame);
        auto blank = w->findChild<QQuickItem*>("blankHint");
        QVERIFY(blank && !blank->isVisible());
        picker.edit("spaces", true);
        click(preview);
        QTRY_VERIFY_WITH_TIMEOUT(picker.canApply(), 10000);
        QVERIFY(blank->isVisible());
        picker.edit("spaces", false);
        QVERIFY(!blank->isVisible());
        QVERIFY(!QFile::exists(qEnvironmentVariable("XDG_RUNTIME_DIR") + "/starts"));
    }
};
int main(int argc, char** argv) {
    qputenv("QT_QUICK_BACKEND", "software");
    qputenv("QT_SCALE_FACTOR", "1.25");
    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle("Basic");
    PickerWindow test;
    return QTest::qExec(&test, argc, argv);
}
#include "window.moc"
