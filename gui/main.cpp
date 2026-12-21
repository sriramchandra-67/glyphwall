#include "Controller.hpp"
#include "Library.hpp"
#include "FolderState.hpp"
#include <QGuiApplication>
#include <QFileInfo>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName("Glyphfall");
    app.setApplicationName("Glyphfall");
    app.setDesktopFileName("glyphfall-gui");
    QQuickStyle::setStyle("Basic");
    Controller picker;
    Library library;
    FolderState::attach(library, picker, app.arguments().size() == 1);
    QQmlApplicationEngine engine;
    picker.install(&engine);
    QObject::connect(&picker, &Controller::followPlayback, &library, &Library::follow);
    library.install(&engine);
    QObject::connect(&library, &Library::selected, &picker, &Controller::choose);
    QObject::connect(&library, &Library::cleared, &picker, [&] { picker.choose({}); });
    engine.rootContext()->setContextProperty("library", &library);
    engine.rootContext()->setContextProperty("picker", &picker);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    if (app.arguments().size() > 1) {
        QFileInfo path(app.arguments()[1]);
        auto url = QUrl::fromLocalFile(path.absoluteFilePath());
        if (path.isDir())
            library.openFolder(url);
        else
            library.openFile(url);
    }
    return app.exec();
}
