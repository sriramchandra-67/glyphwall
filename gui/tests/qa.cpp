#include "Controller.hpp"
#include "Library.hpp"
#include "FolderState.hpp"
#include <glyphfall/control.hpp>
#include <QGuiApplication>
#include <QScreen>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <QWinEventNotifier>
#include <QProcess>
#else
#include <QSocketNotifier>
#endif
#include <QtTest>

namespace {
QByteArray readFile(const QString& file) {
    QFile f(file);
    return f.open(QFile::ReadOnly) ? f.readAll() : QByteArray{};
}
bool writeFile(const QString& file, const QByteArray& contents) {
    QFile f(file);
    return f.open(QFile::WriteOnly) && f.write(contents) == contents.size();
}

// Decode real v1 packets with the same parser used by the desktop daemon.
// Tests decide when the listener and its outputs appear, and can withhold replies.
struct Recorder {
    gf::Socket socket;
#ifdef Q_OS_WIN
    QWinEventNotifier ready{reinterpret_cast<void*>(socket.fd)};
#else
    QSocketNotifier ready{socket.fd, QSocketNotifier::Read};
#endif
    gf::Json outputs, failure;
    std::string playlist;
    int statuses = 0, playlistCount = 0, minutes = 0;
    bool paused = false, compatible = true, hold = false, ripple = false;
    gf::Client pending;
    std::vector<gf::Options> commands;
    Recorder() {
        auto screen = QGuiApplication::primaryScreen();
#ifdef Q_OS_WIN
        auto name = QString("Primary display");
#else
        auto name = screen->name().isEmpty() ? QString("Screen 1") : screen->name();
#endif
        auto size = screen->size() * screen->devicePixelRatio();
        outputs = {{{"output", name.toStdString()},
                    {"size", {size.width(), size.height()}},
                    {"source", ""},
                    {"pts", 0},
                    {"id", 0}}};
        QObject::connect(&ready, &decltype(ready)::activated, [&] {
            socket.acceptOne([&](gf::Client client, gf::Options o) {
                if (o.command == "status") {
                    ++statuses;
                    gf::Json state{{"outputs", outputs},   {"paused", paused}, {"last_error", ""},
                                   {"playlist", playlist}, {"pending", ""},    {"backend", "wayland"}};
                    if (compatible)
                        state["explicit_overrides"] = true;
                    state["live_settings"] = compatible;
                    state["mouse_ripple"] = ripple;
                    if (compatible) {
                        state["playlist_count"] = playlistCount;
                        state["interval_minutes"] = minutes;
                    }
                    client->reply(state);
                    return;
                }
                commands.push_back(o);
                if (hold)
                    pending = client;
                else if (!failure.is_null())
                    client->reply(failure);
                else {
                    if (o.command == "pause" || o.command == "resume")
                        paused = o.command == "pause";
                    client->reply({{"ok", true}, {"id", commands.size()}});
                }
            });
        });
    }
};
} // namespace

class PickerTest : public QObject {
    Q_OBJECT
    const QString folder = QDir::current().filePath("photos '雪'");
#ifdef Q_OS_WIN
    const QString file = folder + "/a 'two' $name; 夏.png";
#else
    const QString file = folder + "/a \"two\" $name; 夏.png";
#endif
    const QString config = QString::fromStdString(gf::utf8(gf::xdgPath(false)));
    const QString starts = qEnvironmentVariable("XDG_RUNTIME_DIR") + "/starts";

    void prepare(Controller& picker) {
        picker.choose(file);
        picker.edit("duration-ms", 0);
        picker.preview();
    }

  private slots:
    void initTestCase() {
        QCOMPARE(QGuiApplication::platformName(), "offscreen");
#ifdef Q_OS_WIN
        QCOMPARE(QCoreApplication::applicationDirPath(), qEnvironmentVariable("GF_TEST_HOME"));
        QVERIFY(QFile::exists(QDir::current().filePath("glyphfall.exe")));
#else
        QCOMPARE(QCoreApplication::applicationDirPath(), QDir::homePath());
        QCOMPARE(qEnvironmentVariable("XDG_RUNTIME_DIR"), QDir::homePath() + "/run");
        QCOMPARE(qEnvironmentVariable("XDG_CONFIG_HOME"), QDir::homePath() + "/config");
        QVERIFY(readFile(QDir::homePath() + "/glyphfall").contains("$XDG_RUNTIME_DIR/starts"));
#endif
        QVERIFY(QDir().mkpath(folder));
    }
    void init() {
        QFile::remove(config);
        QFile::remove(starts);
        QImage image(120, 90, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(file));
    }
    void restoreFolderBeforeActivePlaylist() {
        const auto state = QString::fromStdString(gf::utf8(gf::xdgPath(true)));
        const auto history = QFileInfo(state).dir().filePath("picker.json");
        QTemporaryDir playing;
        QVERIFY(playing.isValid());
        const auto active = playing.filePath("active.png");
        QVERIFY(QFile::copy(file, active));
        const FolderState other{playing.path(), active};
        QVERIFY(other.save(state));
        const auto playlistBefore = readFile(state);
        Recorder daemon;
        daemon.playlist = playing.path().toStdString();
        daemon.playlistCount = 1;
        daemon.outputs[0]["source"] = active.toStdString();
        {
            Controller picker;
            Library sources;
            FolderState::attach(sources, picker, false);
            sources.openFolder(QUrl::fromLocalFile(folder), file);
            QTRY_COMPARE(sources.current(), 0);
            QCOMPARE(FolderState::load(history).directory, folder);
        }
        {
            Controller picker;
            Library sources;
            FolderState::attach(sources, picker, true);
            connect(&sources, &Library::selected, &picker, &Controller::choose);
            QTRY_COMPARE(picker.source(), file);
            QCOMPARE(picker.activePath(), active);
            QCOMPARE(sources.folder(), folder);
            picker.refresh();
            QTest::qWait(50);
            QCOMPARE(sources.folder(), folder);
        }
        QVERIFY(writeFile(history, "{broken"));
        {
            Controller picker;
            Library sources;
            FolderState::attach(sources, picker, true);
            QTRY_COMPARE(sources.current(), 0);
            QCOMPARE(sources.folder(), playing.path());
        }
        QCOMPARE(readFile(state), playlistBefore);
        QVERIFY(daemon.commands.empty());
        QVERIFY(!QFile::exists(config));
        QVERIFY(!QFile::exists(starts));
        QFile::remove(state);
        QFile::remove(history);
    }

    void browseAndReplay() {
        Recorder daemon;
        {
            Controller picker;
            Library browser;
            connect(&browser, &Library::selected, &picker, &Controller::choose);
            connect(&browser, &Library::cleared, &picker, [&] { picker.choose({}); });
            QTRY_VERIFY(picker.online());
            QVERIFY(!picker.canApply());
            browser.openFolder(QUrl::fromLocalFile(folder));
            QTRY_VERIFY(!browser.scanning() && browser.rowCount() >= 1);
            browser.select(0);
            QCOMPARE(picker.source(), file);
            picker.edit("duration-ms", 0);
            picker.saveDefaults();
            QVERIFY(picker.canApply() && !picker.canReplay());
            picker.preview();
            QVERIFY(picker.rendering() && !picker.canApply());
            QTRY_VERIFY_WITH_TIMEOUT(picker.canApply(), 10000);
            QVERIFY(picker.canReplay());
            picker.replay();
            QVERIFY(picker.rendering() && !picker.canApply());
            QTRY_VERIFY(picker.canApply());
        }
        QCoreApplication::processEvents();
        QVERIFY(daemon.commands.empty());
        QVERIFY(!QFile::exists(starts));
    }
    void applyWithoutPreview() {
        Recorder daemon;
        Controller picker;
        QTRY_VERIFY(picker.online());
        picker.choose(file);
        picker.edit("max-cols", 143);
        QVERIFY(picker.canApply() && !picker.canReplay() && picker.frameUrl().isEmpty());
        picker.apply();
        picker.apply();
        QTRY_VERIFY(!picker.busy());
        QCOMPARE(daemon.commands.size(), 1u);
        QCOMPARE(daemon.commands.front().command, "set");
        QCOMPARE(daemon.commands.front().paths.front(), file.toStdString());
        QCOMPARE(daemon.commands.front().get("max-cols"), "143");
        QCOMPARE(daemon.commands.front().get("interval-minutes"), "2");
        QVERIFY(!picker.canReplay());
        picker.choose(folder + "/missing.png");
        QVERIFY(!picker.canApply());
    }
    void liveSettings() {
        Recorder daemon;
        daemon.ripple = true;
        daemon.outputs[0]["source"] = "/active/desktop.mp4";
        daemon.outputs[0]["output"] = "Main";
        daemon.outputs[0]["size"] = {1920, 1080};
        Controller picker;
        QTRY_VERIFY(picker.online());
        QCOMPARE(picker.autoCols(), 200);
        picker.choose(file);
        picker.setTarget("Main");
        picker.edit("max-cols", 148);
        picker.edit("max-cols", 177);
        picker.edit("mono", true);
        picker.edit("ripple-speed", 1.8);
        picker.edit("ripple-style", "water");
        picker.saveDefaults();
        QCOMPARE(picker.autoCols(), 177);
        auto saved = gf::parseConfig(gf::Json::parse(readFile(config).toStdString()));
        QCOMPARE(saved.maxCols, 177);
        QCOMPARE(saved.rippleSpeed, 1.8);
        QCOMPARE(saved.rippleStyle, gf::RippleStyle::Water);
        QTRY_VERIFY(picker.liveStatus().contains("updated"));
        QCOMPARE(daemon.commands.size(), 1u);
        const auto& sent = daemon.commands.front();
        QCOMPARE(sent.command, "adjust");
        QVERIFY(sent.paths.empty() && sent.has("mono"));
        QCOMPARE(sent.get("output"), "Main");
        QCOMPARE(sent.get("max-cols"), "177");
        QCOMPARE(sent.get("ripple-speed"), "1.8");
        QCOMPARE(sent.get("ripple-style"), "water");
        QCOMPARE(sent.values.size(), 5u); // output, max-cols, mono, ripple speed and style
        QCOMPARE(picker.source(), file);
        QVERIFY(picker.canApply() && !picker.canReplay());
        daemon.hold = true;
        picker.edit("max-cols", 199);
        QTRY_VERIFY(daemon.pending);
        picker.edit("max-cols", 205);
        QTest::qWait(300);
        QCOMPARE(daemon.commands.size(), 2u);
        daemon.hold = false;
        daemon.pending->reply({{"ok", true}});
        QTRY_COMPARE(daemon.commands.size(), 3u);
        QCOMPARE(daemon.commands.back().get("max-cols"), "205");
        picker.edit("ripple-style", "ascii");
        QTRY_COMPARE(daemon.commands.size(), 4u);
        QCOMPARE(daemon.commands.back().get("ripple-style"), "ascii");
        daemon.failure = {{"error", "Live command rejected"}};
        picker.edit("fps", 30);
        QTRY_VERIFY(picker.error());
        QVERIFY(picker.message().contains("rejected"));
        QVERIFY(!QFile::exists(starts));
    }
    void fpsOnlyPreservesActiveSettings() {
        Recorder daemon;
        daemon.outputs[0]["output"] = "Panel";
        daemon.outputs[0]["source"] = "/active/one.mp4";
        daemon.outputs.push_back(
            {{"output", "Desk"}, {"size", {640, 360}}, {"source", "/active/two.mp4"}, {"pts", 0}});
        Controller picker;
        QTRY_VERIFY(picker.online());
        picker.choose(file); // a candidate, not a request to replace either active source
        picker.edit("fps", 30);
        QTRY_VERIFY(picker.liveStatus().contains("updated"));
        QCOMPARE(daemon.commands.size(), 1u);
        const auto& sent = daemon.commands.front();
        QCOMPARE(sent.command, "adjust");
        QVERIFY(sent.paths.empty());
        QCOMPARE(sent.get("fps"), "30");
        QCOMPARE(sent.values.size(), 1u); // global: no output override

        // Apply the real daemon parser to two different active profiles. Neither
        // monitor should inherit the picker's colors, grid or transition length.
        gf::Settings panel, desk;
        panel.mono = true;
        panel.cols = 96;
        panel.durationMs = 1700;
        desk.cols = 320;
        desk.durationMs = 3400;
        for (const auto& active : {panel, desk}) {
            auto expected = active;
            expected.fps = 30;
            QVERIFY(gf::parseSettings(sent.values, active) == expected);
        }
        QCOMPARE(picker.source(), file);
    }
    void settingsAndApply() {
        Recorder daemon;
        daemon.outputs[0]["output"] = "Panel";
        daemon.outputs.push_back({{"output", "Desk"}, {"size", {640, 360}}, {"source", ""}, {"pts", 0}});
        daemon.outputs[1]["source"] = "/active/desktop.mp4";
        daemon.paused = true;
        Controller picker;
        QTRY_VERIFY(picker.online());
        picker.setTarget("Desk");
        picker.edit("transition", "wipe");
        picker.edit("direction", "right-to-left");
        picker.edit("cols", 99);
        picker.edit("start-cols", 47);
        picker.edit("fps", 120);
        picker.edit("fit", "contain");
        picker.edit("seed", 2147483647);
        picker.edit("mono", true);
        picker.edit("spaces", true);
        prepare(picker);
        QTRY_VERIFY(picker.canApply());
        QCOMPARE(picker.activeName(), "desktop.mp4");
        daemon.outputs[1]["pts"] = 4.5;
        int before = daemon.statuses;
        picker.refresh();
        QTRY_VERIFY(daemon.statuses > before && !picker.busy());
        QVERIFY(picker.canApply());
        // Make live debounce versus Apply ordering deterministic. Editing the
        // current desktop is intentional; selecting a candidate must not set it.
        QTRY_VERIFY(picker.liveStatus().contains("updated"));
        QCOMPARE(daemon.commands.size(), 1u);
        QCOMPARE(daemon.commands.front().command, "adjust");
        QCOMPARE(daemon.commands.front().get("output"), "Desk");
        QVERIFY(daemon.commands.front().paths.empty());
        picker.apply();
        picker.apply();
        QTRY_VERIFY(!picker.busy() && daemon.commands.size() >= 2);
        QCOMPARE(daemon.commands.size(), 2u);
        const auto& set = daemon.commands.back();
        QCOMPARE(set.command, "set");
        QCOMPARE(set.paths.at(0), file.toStdString());
        QCOMPARE(set.get("output"), "Desk");
        QVERIFY(!set.has("replay"));
        gf::Settings expected{gf::Effect::Wipe, 0, 47, 99, 120, true, true, true, true, 2147483647};
        QVERIFY(gf::parseSettings(set.values) == expected);
        QVERIFY(!picker.error() && picker.paused());
        picker.setTarget("");
        QVERIFY(picker.stale() && !picker.canReplay());
        picker.edit("cols", 0);
        picker.edit("spaces", false);
        picker.edit("mono", false);
        picker.preview();
        QTRY_VERIFY(picker.canApply());
        QTRY_VERIFY(picker.liveStatus().contains("updated"));
        QCOMPARE(daemon.commands.size(), 3u);
        const auto& adjustAll = daemon.commands.back();
        QCOMPARE(adjustAll.command, "adjust");
        QVERIFY(adjustAll.paths.empty());
        QCOMPARE(adjustAll.get("cols"), "auto");
        QVERIFY(adjustAll.has("no-spaces") && adjustAll.has("color"));
        QCOMPARE(adjustAll.values.size(), 3u); // no target or unrelated settings
        picker.apply();
        QTRY_VERIFY(!picker.busy() && daemon.commands.size() >= 4);
        QCOMPARE(daemon.commands.size(), 4u);
        const auto& all = daemon.commands.back();
        QCOMPARE(all.command, "set");
        QVERIFY(!all.has("output") && all.has("no-spaces") && all.has("color"));
        QCOMPARE(all.get("cols"), "auto");
        QCOMPARE(all.get("max-cols"), "200");
        QVERIFY(!QFile::exists(config));
        QVERIFY(!QFile::exists(starts));
    }
    void playbackControls() {
        Recorder daemon;
        Controller picker;
        QTRY_VERIFY(picker.online());
        picker.choose(file);
        picker.edit("seed", 17);
        for (auto cmd : {"playlist", "next", "prev", "pause", "resume", "stop"}) {
            auto count = daemon.commands.size();
            int before = daemon.statuses;
            if (QString(cmd) == "playlist")
                picker.playlist(folder);
            else
                picker.playback(cmd);
            QTRY_VERIFY(daemon.commands.size() > count && !picker.busy() && daemon.statuses > before);
            QCOMPARE(daemon.commands.size(), count + 1);
            const auto& sent = daemon.commands.back();
            QCOMPARE(sent.command, cmd);
            if (sent.command == "playlist") {
                QCOMPARE(sent.paths.at(0), folder.toStdString());
                QCOMPARE(sent.get("interval-minutes"), "2");
            } else
                QVERIFY(sent.values.empty());
            QCOMPARE(picker.source(), file);
            QCOMPARE(picker.settings()["seed"].toInt(), 17);
            QTRY_COMPARE(picker.paused(), daemon.paused);
        }
    }
    void freshness() {
        Recorder daemon;
        Controller picker;
        QTRY_VERIFY(picker.online());
        prepare(picker);
        QTRY_VERIFY(picker.canApply());
        auto old = picker.frameUrl();
        QVERIFY(!old.isEmpty());
        picker.choose(folder + "/other.png");
        QVERIFY(picker.stale() && !picker.canReplay());
        QCOMPARE(picker.frameUrl(), old);
        prepare(picker);
        QTRY_VERIFY(picker.canApply());
        old = picker.frameUrl();
        picker.edit("seed", 99);
        QVERIFY(picker.stale() && !picker.canReplay());
        QCOMPARE(picker.frameUrl(), old);

        // Hold back queued events from a zero-duration render, then invalidate it.
        picker.preview();
        QTest::qSleep(250);
        picker.edit("duration-ms", 60000);
        picker.edit("fps", 240);
        picker.preview();
        QTRY_VERIFY(picker.frameUrl() != old);
        QVERIFY(picker.rendering() && !picker.canApply());
        picker.cancel();
        QTest::qWait(100);
        QVERIFY(!picker.rendering() && picker.canApply() && !picker.canReplay());

        prepare(picker);
        QTRY_VERIFY(picker.canApply());
        old = picker.frameUrl();
        QVERIFY(writeFile(file, "not a PNG"));
        picker.apply();
        QTRY_VERIFY(!picker.busy() && !picker.canReplay());
        QVERIFY(picker.stale());
        QCOMPARE(picker.frameUrl(), old);
        picker.preview();
        QTRY_VERIFY(!picker.rendering() && picker.error());
        QVERIFY(!picker.canReplay());
        QVERIFY(daemon.commands.empty());
    }
    void missingTarget() {
        Recorder daemon;
        daemon.outputs[0]["output"] = "Desk";
        Controller picker;
        QTRY_VERIFY(picker.online());
        picker.setTarget("Desk");
        prepare(picker);
        QTRY_VERIFY(picker.canApply());
        daemon.outputs[0]["output"] = "Laptop";
        picker.apply();
        QTRY_VERIFY(!picker.busy() && picker.stale());
        QVERIFY(!picker.canReplay() && !picker.message().isEmpty());
        QCOMPARE(picker.target(), "Desk");
        QVERIFY(daemon.commands.empty());
    }
    void persistence() {
        QVERIFY(writeFile(config, R"({"cols":87,"spaces":true})"));
        Controller picker;
        QCOMPARE(picker.settings()["cols"].toInt(), 87);
        picker.choose(file);
        picker.edit("cols", 0);
        picker.edit("spaces", false);
        picker.edit("fps", 35);
#ifdef Q_OS_WIN
        // Readers must share deletion to allow atomic replacement on Windows.
        HANDLE original = CreateFileW(reinterpret_cast<const wchar_t*>(config.utf16()), GENERIC_READ,
                                      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                      nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        QVERIFY(original != INVALID_HANDLE_VALUE);
        auto closeOriginal = qScopeGuard([&] { CloseHandle(original); });
#else
        QFile original(config);
        QVERIFY(original.open(QFile::ReadOnly));
#endif
        picker.saveDefaults();
        QTRY_VERIFY(!picker.busy());
        QVERIFY2(!picker.error(), qPrintable(picker.message()));
#ifdef Q_OS_WIN
        char bytes[128];
        DWORD count = 0;
        QVERIFY(ReadFile(original, bytes, sizeof bytes, &count, nullptr));
        QCOMPARE(QByteArray(bytes, count), R"({"cols":87,"spaces":true})");
#else
        QCOMPARE(original.readAll(), R"({"cols":87,"spaces":true})");
#endif
        auto json = gf::Json::parse(readFile(config).toStdString());
        QVERIFY(!json.contains("cols"));
        auto settings = gf::parseConfig(json);
        QVERIFY(!settings.spaces && settings.fps == 35);
        for (QByteArray bad : {R"({"fps":)", R"({"extra":1})", R"({"fps":999})"}) {
            QVERIFY(writeFile(config, bad));
            picker.saveDefaults();
            QTRY_VERIFY(!picker.busy() && picker.error());
            QCOMPARE(readFile(config), bad);
        }
        QVERIFY(!QFile::exists(starts));
    }
    void readOnlyConfig() {
        const QByteArray text = R"({"seed":53})";
        QVERIFY(writeFile(config, text));
        auto directory = QFileInfo(config).absolutePath();
        QVERIFY(QFile::setPermissions(config, QFile::ReadOwner));
        if (QFileInfo(config).isWritable())
            QSKIP("Effective user can write to a read-only file");
        Controller picker;
        picker.edit("seed", 71);
        picker.saveDefaults();
        QTRY_VERIFY(!picker.busy() && picker.error());
        QCOMPARE(readFile(config), text);
        QVERIFY(QFile::setPermissions(config, QFile::ReadOwner | QFile::WriteOwner));
#ifndef Q_OS_WIN
        QVERIFY(QFile::setPermissions(directory, QFile::ReadOwner | QFile::ExeOwner));
        auto restore = qScopeGuard([&] {
            QFile::setPermissions(directory, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        });
        picker.edit("seed", 72);
        picker.saveDefaults();
        QTRY_VERIFY(!picker.busy() && picker.error());
        QCOMPARE(readFile(config), text);
#endif
    }
    void daemonFailures() {
        Recorder daemon;
        Controller picker;
        QTRY_VERIFY(picker.online());
        prepare(picker);
        QTRY_VERIFY(picker.canApply());
        for (auto reason : {"Selection failed", "Superseded by a newer selection"}) {
            auto count = daemon.commands.size();
            daemon.failure = {{"error", reason}, {"id", 42}};
            picker.apply();
            QTRY_VERIFY(!picker.busy() && daemon.commands.size() > count);
            QVERIFY2(picker.error() && picker.message().contains(reason, Qt::CaseInsensitive),
                     qPrintable(picker.message()));
        }
        daemon.failure = {{"ok", false}};
        picker.apply();
        QTRY_VERIFY(!picker.busy() && picker.error() && daemon.commands.size() == 3);
        daemon.hold = true;
        picker.apply();
        QTRY_VERIFY(daemon.pending);
        int before = daemon.statuses;
        QVERIFY(picker.busy() && !picker.canApply());
        QVERIFY(!picker.message().contains("accepted", Qt::CaseInsensitive));
        QTRY_VERIFY_WITH_TIMEOUT(!picker.busy() && picker.error(), 12000);
        QVERIFY2(picker.message().contains("time", Qt::CaseInsensitive), qPrintable(picker.message()));
        QTRY_VERIFY(daemon.statuses > before);
        daemon.pending->reply({{"ok", true}});
        QTest::qWait(50);
        QVERIFY(picker.error());
        QCOMPARE(daemon.commands.size(), 4u);
    }
    void legacyDaemon() {
        Recorder daemon;
        daemon.compatible = false;
        Controller picker;
        QTRY_VERIFY(picker.online());
        prepare(picker);
        QTRY_VERIFY(!picker.rendering());
        picker.apply();
        QTRY_VERIFY(!picker.busy() && picker.error());
        QVERIFY(picker.message().contains("daemon", Qt::CaseInsensitive));
        QVERIFY(daemon.commands.empty());
        picker.edit("spaces", true);
        picker.edit("cols", 72);
        picker.preview();
        QTRY_VERIFY(picker.canApply());
        picker.apply();
        QTRY_VERIFY(!picker.busy() && !picker.error());
        QCOMPARE(daemon.commands.size(), 1u);
        QVERIFY(daemon.commands.front().has("spaces"));
        QCOMPARE(daemon.commands.front().get("cols"), "72");
        QVERIFY(!QFile::exists(starts));
    }
    void startup() {
        std::unique_ptr<Recorder> daemon;
        {
            Controller picker;
            prepare(picker);
            QTRY_VERIFY(picker.canApply());
            QVERIFY(!picker.online());
            picker.saveDefaults();
            picker.replay();
            QTRY_VERIFY(picker.canApply());
            picker.playback("pause");
            picker.playlist(folder);
            QVERIFY(!QFile::exists(starts));
            picker.apply();
            picker.apply();
            QTRY_COMPARE(readFile(starts), "daemon\n");
            daemon = std::make_unique<Recorder>();
            auto ready = daemon->outputs;
            daemon->outputs.clear();
            QTRY_VERIFY(daemon->statuses > 0);
            QVERIFY(daemon->commands.empty() && picker.busy());
            ready[0]["source"] = "/active/other.mp4";
            daemon->outputs = ready;
            QTRY_VERIFY(!picker.busy());
            QVERIFY2(!picker.error(), qPrintable(picker.message()));
        }
        QCoreApplication::processEvents();
        QCOMPARE(readFile(starts), "daemon\n");
        QCOMPARE(daemon->commands.size(), 1u);
        QCOMPARE(daemon->commands.front().command, "set");
    }
    void directStartupWithRotation() {
        Controller picker;
        picker.choose(file);
        picker.setIntervalMinutes(9);
        QVERIFY(!QFile::exists(starts));
        QVERIFY(picker.canApply() && !picker.canReplay());
        picker.apply();
        QTRY_COMPARE(readFile(starts), "daemon\n");
        Recorder daemon;
        QTRY_VERIFY(!picker.busy());
        QCOMPARE(daemon.commands.size(), 1u);
        QCOMPARE(daemon.commands.at(0).get("interval-minutes"), "9");
        daemon.playlistCount = 5;
        daemon.minutes = 9;
        picker.refresh();
        QTRY_COMPARE(picker.playlistCount(), 5);
        picker.setIntervalMinutes(0);
        QTRY_VERIFY(!picker.busy());
        QCOMPARE(daemon.commands.size(), 2u);
        QCOMPARE(daemon.commands.back().command, "rotation");
        QCOMPARE(daemon.commands.back().get("interval-minutes"), "0");
    }
    void concurrentStart() {
        Controller picker;
        prepare(picker);
        QTRY_VERIFY(picker.canApply());
        picker.apply();
        Recorder daemon; // wins the race before the queued status request connects
        QTRY_VERIFY(!picker.busy());
        QCOMPARE(daemon.commands.size(), 1u);
        QVERIFY(!QFile::exists(starts));
    }
    void resizedAtStartup() {
        Controller picker;
        prepare(picker);
        QTRY_VERIFY(picker.canApply());
        picker.apply();
        QTRY_COMPARE(readFile(starts), "daemon\n");
        Recorder daemon;
        daemon.outputs[0]["size"] = {997, 567};
        QTRY_VERIFY(!picker.busy() && picker.stale());
        QVERIFY(!picker.canReplay() && !picker.message().isEmpty());
        QVERIFY(daemon.commands.empty());
    }
    void replacedDuringStartup() {
        Controller picker;
        prepare(picker);
        QTRY_VERIFY(picker.canApply());
        picker.apply();
        QTRY_COMPARE(readFile(starts), "daemon\n");
        QVERIFY(writeFile(file, "new content"));
        Recorder daemon;
        QTRY_VERIFY(!picker.busy() && picker.stale());
        QVERIFY(!picker.canReplay() && !picker.message().isEmpty());
        QVERIFY(daemon.commands.empty());
    }
    void readinessTimeout() {
        Controller picker;
        prepare(picker);
        QTRY_VERIFY(picker.canApply());
        picker.apply();
        int ticks = 0;
        QTimer heartbeat;
        connect(&heartbeat, &QTimer::timeout, [&] { ++ticks; });
        heartbeat.start(100);
        QTRY_COMPARE(readFile(starts), "daemon\n");
        QTRY_VERIFY_WITH_TIMEOUT(!picker.busy() && picker.error(), 12000);
        QVERIFY(ticks > 5);
        QCOMPARE(readFile(starts), "daemon\n");
        QVERIFY2(picker.message().contains("time", Qt::CaseInsensitive), qPrintable(picker.message()));
    }
#ifndef Q_OS_WIN
    void inaccessibleSocket() {
        auto path = qEnvironmentVariable("XDG_RUNTIME_DIR") + "/glyphfall.sock";
        QVERIFY(writeFile(path, "untouched"));
        QVERIFY(QFile::setPermissions(path, QFile::ReadOwner));
        auto remove = qScopeGuard([&] { QFile::remove(path); });
        Controller picker;
        prepare(picker);
        QTRY_VERIFY(!picker.rendering());
        picker.apply();
        QTRY_VERIFY(!picker.busy() && picker.error());
        QCOMPARE(readFile(path), "untouched");
        QVERIFY(!QFile::exists(starts));
    }
#endif
};

#ifdef Q_OS_WIN
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    if (app.arguments().value(1) == "daemon") {
        QFile starts(qEnvironmentVariable("GF_TEST_HOME") + "/starts");
        return starts.open(QIODevice::WriteOnly | QIODevice::Append) &&
               starts.write("daemon\n") == 7 ? 0 : 1;
    }
    if (app.arguments().value(1) == "--isolated") {
        PickerTest test;
        return QTest::qExec(&test, QStringList{"gui-qa", "-o", "result.txt,txt"});
    }
    // The test and the startup stub share an isolated application directory.
    QTemporaryDir dir;
    const auto binary = QCoreApplication::applicationFilePath();
    if (!dir.isValid() || !QFile::copy(binary, dir.filePath("qa.exe")) ||
        !QFile::copy(binary, dir.filePath("glyphfall.exe")))
        return 1;
    QProcess child;
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("GF_TEST_HOME", dir.path());
    env.insert("XDG_RUNTIME_DIR", dir.path());
    child.setProcessEnvironment(env);
    child.setWorkingDirectory(dir.path());
    child.start(dir.filePath("qa.exe"), {"--isolated"});
    if (!child.waitForFinished(140000))
        return 1;
    auto report = readFile(dir.filePath("result.txt"));
    fwrite(report.data(), 1, report.size(), stdout);
    return child.exitStatus() == QProcess::NormalExit ? child.exitCode() : 1;
}
#else
QTEST_MAIN(PickerTest)
#endif
#include "qa.moc"
