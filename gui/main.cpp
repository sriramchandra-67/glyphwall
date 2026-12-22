#include "Controller.hpp"
#include "Library.hpp"
#include "FolderState.hpp"
#include <QGuiApplication>
#include <QFileInfo>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#ifdef Q_OS_WIN
#include "PerformanceModel.hpp"
#include <glyphfall/control.hpp>
#include <glyphfall/tray.hpp>
#include <QDir>
#include <QQuickWindow>
#include <QSettings>
#include <QTimer>
#include <windows.h>

namespace {
class Lifecycle final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool startup READ startup WRITE setStartup NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    QString failure;
    const QString key = QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run");
    const QString command = QStringLiteral("\"%1\" --restore").arg(
        QDir::toNativeSeparators(QCoreApplication::applicationFilePath()));

  public:
    bool startup() const {
        return QSettings(key, QSettings::NativeFormat).value("Glyphfall").toString() == command;
    }
    QString error() const { return failure; }
    void setStartup(bool enabled) {
        QSettings run(key, QSettings::NativeFormat);
        failure.clear();
        if (command.size() > 260 || qEnvironmentVariableIsSet("GF_TEST_HOME"))
            failure = "Startup unavailable in this location.";
        else {
            if (enabled)
                run.setValue("Glyphfall", command);
            else if (startup())
                run.remove("Glyphfall");
            run.sync();
            if (run.status() != QSettings::NoError || startup() != enabled)
                failure = "Cannot update the sign-in setting.";
        }
        emit changed();
    }
  signals:
    void changed();
};

class PickerSession {
    HANDLE lock = nullptr;
    HWND mailbox = nullptr;
    QQuickWindow* window = nullptr;
    bool minimized = false;
    std::unique_ptr<gf::Tray> fallback;

    static LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
        if (message == WM_NCCREATE)
            SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                              LONG_PTR(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
        auto self = reinterpret_cast<PickerSession*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (message == gf::exitPicker) {
            QCoreApplication::quit();
            return 0;
        }
        if (message == gf::showPicker && self && self->window) {
            auto win = self->window;
            if (win->windowState() == Qt::WindowMinimized || !win->isVisible())
                win->showNormal();
            win->raise();
            win->requestActivate();
            return 0;
        }
        return DefWindowProcW(hwnd, message, w, l);
    }

  public:
    bool acquire() {
        auto name = gf::sessionName() + L"-picker";
        const auto key = L"Local\\" + name;
        lock = CreateMutexW(nullptr, FALSE, key.c_str());
        if (!lock)
            throw std::runtime_error("Cannot create picker mutex");
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            for (int attempt = 0; attempt < 40; ++attempt) {
                if (gf::notifyPicker(gf::showPicker))
                    return false;
                Sleep(50);
            }
            throw std::runtime_error("Cannot reach existing Glyphfall picker");
        }
        WNDCLASSW wc{};
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = name.c_str();
        wc.lpfnWndProc = procedure;
        RegisterClassW(&wc);
        mailbox = CreateWindowExW(0, wc.lpszClassName, nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE,
                                  nullptr, wc.hInstance, this);
        if (!mailbox)
            throw std::runtime_error("Cannot create picker activation endpoint");
        return true;
    }
    void attach(QQuickWindow* root, Controller& picker, Library& library) {
        window = root;
        auto updateTray = [this, &picker] {
            if (!minimized || picker.online())
                fallback.reset();
            else if (!fallback) {
                fallback = std::make_unique<gf::Tray>(true);
                fallback->update(gf::Json::object());
            }
        };
        QObject::connect(root, &QWindow::visibilityChanged, root,
                         [this, &picker, &library, updateTray](QWindow::Visibility state) {
            if (state == QWindow::Minimized) {
                minimized = true;
                picker.cancel();
                library.viewport(0, -1);
                window->hide();
                window->releaseResources();
            } else if (state != QWindow::Hidden) {
                minimized = false;
                auto first = std::max(0, library.current() - 8);
                library.viewport(first, first + 16);
            }
            updateTray();
        });
        QObject::connect(&picker, &Controller::changed, root, updateTray);
    }
    ~PickerSession() {
        if (mailbox)
            DestroyWindow(mailbox);
        if (lock)
            CloseHandle(lock);
    }
};

int shutdownInstallation() {
    try {
        if (!gf::notifyPicker(gf::exitPicker, true))
            return 1;
        return gf::stopOwnedDaemon() ? 0 : 1;
    } catch (const std::system_error& error) {
        return error.code().value() == ERROR_FILE_NOT_FOUND ? 0 : 1;
    } catch (const std::exception&) {
        return 1;
    }
}
} // namespace
#include "main.moc"
#endif

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
#ifdef Q_OS_WIN
    if (app.arguments().value(1) == "--restore")
        return gf::startDaemon(true) ? 0 : 1;
    if (app.arguments().value(1) == "--shutdown")
        return shutdownInstallation();
    PickerSession session;
    try {
        if (!session.acquire())
            return 0;
    } catch (const std::exception& e) {
        qWarning("%s", e.what());
        return 1;
    }
#endif
    app.setOrganizationName("Glyphfall");
    app.setApplicationName("Glyphfall");
    app.setDesktopFileName("glyphfall-gui");
    QQuickStyle::setStyle("Basic");
    Controller picker;
    Library library;
    FolderState::attach(library, picker, app.arguments().size() == 1);
#ifdef Q_OS_WIN
    Lifecycle lifecycle;
    PerformanceModel performanceModel;
#endif
    QQmlApplicationEngine engine;
#ifdef Q_OS_WIN
    engine.rootContext()->setContextProperty("lifecycle", &lifecycle);
    engine.rootContext()->setContextProperty("performanceModel", &performanceModel);
#endif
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
#ifdef Q_OS_WIN
    session.attach(qobject_cast<QQuickWindow*>(engine.rootObjects().first()), picker, library);
#endif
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
