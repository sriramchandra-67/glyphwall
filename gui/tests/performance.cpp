#include "Controller.hpp"
#include "Library.hpp"
#include "PerformanceModel.hpp"
#include <glyphfall/control.hpp>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QtTest>

class PerformanceTest : public QObject {
    Q_OBJECT
  private slots:
    void drawer() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        qputenv("GF_TEST_HOME", dir.path().toUtf8());
        QCOMPARE(QString::fromStdString(gf::utf8(gf::xdgPath(false).parent_path())), dir.path());
        PerformanceModel model;
        Controller picker;
        Library library;
        QQmlApplicationEngine engine;
        picker.install(&engine);
        library.install(&engine);
        engine.rootContext()->setContextProperty("library", &library);
        engine.rootContext()->setContextProperty("picker", &picker);
        engine.rootContext()->setContextProperty("performanceModel", &model);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto settings = window->findChild<QQuickItem*>("settings");
        QVERIFY(settings && QMetaObject::invokeMethod(settings, "toggleDrawer"));
        auto toggle = window->findChild<QQuickItem*>("performance");
        QVERIFY(toggle);
        toggle->setProperty("checked", true);
        auto panel = window->contentItem();
        auto control = [](auto&& self, QQuickItem* parent, const QString& name) -> QQuickItem* {
            if (parent->objectName() == name)
                return parent;
            for (auto item : parent->childItems())
                if (auto found = self(self, item, name))
                    return found;
            return nullptr;
        };
        auto action = control(control, panel, "playback-fullscreen");
        QVERIFY(action);
        QTRY_VERIFY(action->width() > 80 && action->width() < 268);
        QCOMPARE(action->property("currentIndex").toInt(), 1);
        model.setValue("fullscreen", 2);
        QCOMPARE(action->property("currentIndex").toInt(), 2);
        auto first = dir.filePath("日本 語.exe");
        auto second = dir.filePath("Other.exe");
        QVERIFY(QFile(first).open(QIODevice::WriteOnly));
        QVERIFY(QFile(second).open(QIODevice::WriteOnly));
        model.choose(QUrl::fromLocalFile(first), -1);
        model.choose(QUrl::fromLocalFile(second), -1);
        model.edit(0, "filenameOnly", true);
        model.edit(0, "enabled", false);
        model.edit(0, "when", 0);
        model.moveUp(1);
        QVERIFY2(model.error().isEmpty(), qPrintable(model.error()));
        auto match = control(control, panel, "match-1");
        QVERIFY(match);
        QCOMPARE(match->property("currentIndex").toInt(), 1);
        PerformanceModel reopened;
        QCOMPARE(reopened.values(), model.values());
        auto rules = reopened.values()["rules"].toList();
        QCOMPARE(rules.at(1).toMap()["path"].toString(), first);
        QVERIFY(!rules.at(1).toMap()["enabled"].toBool());
        model.remove(0);
        QCOMPARE(model.values()["rules"].toList().size(), 1);
        reopened.setValue("batteryFps", 20);
        QVERIFY(!reopened.error().isEmpty()); // Conflicting writer.
        QFile file(dir.filePath("performance.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{");
        file.close();
        model.reload();
        QVERIFY(!model.error().isEmpty());
        model.setValue("focused", 2);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("{"));
    }
};
int main(int argc, char** argv) {
    qputenv("QT_QUICK_BACKEND", "software");
    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle("Basic");
    PerformanceTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "performance.moc"
