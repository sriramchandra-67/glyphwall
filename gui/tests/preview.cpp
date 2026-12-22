#include "Preview.hpp"
#include <QElapsedTimer>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <cstring>

class PreviewTest : public QObject {
    Q_OBJECT

    PreviewRequest request() {
        PreviewRequest r;
        r.id = 1;
        r.root = std::filesystem::current_path();
        r.source = r.root / "examples/media/scarlet.png";
        r.size = {640, 360};
        r.settings.fps = 5;
        return r;
    }

  private slots:
    void captureParity_data() {
        QTest::addColumn<QString>("effect");
        QTest::addColumn<bool>("video");
        QTest::addColumn<int>("duration");
        QTest::newRow("fall-from-video") << QString("fall") << false << 1200;
        QTest::newRow("wipe-short-loop") << QString("wipe") << true << 800;
        QTest::newRow("none-still") << QString("none") << false << 2800;
        QTest::newRow("zero-video") << QString("fall") << true << 0;
    }

    void captureParity() {
        QFETCH(QString, effect);
        QFETCH(bool, video);
        QFETCH(int, duration);
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        auto r = request();
        if (video)
            r.source = r.root / "examples/media/motion.mp4"; // exactly 3 seconds
        else
            r.size = {1920, 1080};
        r.settings.effect = effect == "fall"   ? gf::Effect::Fall
                            : effect == "wipe" ? gf::Effect::Wipe
                                               : gf::Effect::None;
        r.settings.rtl = true;
        r.settings.durationMs = duration;
        const double end = (effect == "none" ? 0. : duration / 1000.) + (video ? 3 : 0);
#ifdef Q_OS_WIN
        const auto source = tmp.filePath(video ? "Film '夜'.mp4" : "Art '夜'.png");
#else
        const auto source = tmp.filePath(video ? "Film '夜'.mp4" : "Art \"夜\".png");
#endif
        QVERIFY(QFile::copy(QString::fromStdString(gf::utf8(r.source)), source));
        r.source = gf::pathFromUtf8(source.toStdString());
        QStringList args{"capture",
                         "--to",
                         source,
                         "--dir",
                         tmp.path(),
                         "--transition",
                         effect,
                         "--duration-ms",
                         QString::number(duration),
                         "--size",
                         QString("%1x%2").arg(r.size.w).arg(r.size.h),
                         "--fps",
                         "5",
                         "--direction",
                         "right-to-left"};

        if (!video && duration && effect != "none") {
            r.outgoing = r.root / "examples/media/motion.mp4";
            r.oldTime = 1.4;
            r.oldSettings.cols = 128;
            r.oldSettings.mono = true;
            args << "--from" << QString::fromStdString(gf::utf8(r.outgoing)) << "--old-time" << "1.4"
                 << "--old-cols" << "128" << "--old-mono";
        }
        Preview preview;
        QSignalSpy frames(&preview, &Preview::frame), done(&preview, &Preview::finished);
        QElapsedTimer clock;
        qint64 last = 0;
        connect(&preview, &Preview::frame, this, [&] {
            if (!clock.isValid())
                clock.start();
            last = clock.elapsed();
        });
        preview.start(r);
        QVERIFY(done.wait(20000));
        QCOMPARE(done.size(), 1);
        QVERIFY2(done.first()[1].toString().isEmpty(), qPrintable(done.first()[1].toString()));
        QVERIFY(!frames.empty());
        QCOMPARE(frames.last()[2].toDouble(), 1.);
        if (end) {
            QCOMPARE(frames.first()[2].toDouble(), 0.);
            QVERIFY(last >= end * 1000 - 400 && last < end * 1000 + 2000);
            QVERIFY(frames.size() >= 3 && frames.size() <= 2 + end * r.settings.fps);
        } else
            QCOMPARE(frames.size(), 1);

        // Match the actual sampling history, including dropped ticks. The
        // renderer uses the previous frame to stabilize glyphs in video.
        QStringList times;
        for (const auto& f : frames) {
            QCOMPARE(f[0].toULongLong(), r.id);
            if (duration && effect != "none")
                QCOMPARE(f[3].toString(), video ? "Neutral background" : "Approx. outgoing");
            times << QString::number(f[2].toDouble() * end, 'g', 17);
        }
        QProcess capture;
        capture.start(qEnvironmentVariable("GLYPHFALL_CAPTURE"), args << "--times" << times.join(','));
        QVERIFY(capture.waitForFinished(30000));
        QVERIFY2(capture.exitStatus() == QProcess::NormalExit && !capture.exitCode(),
                 capture.readAllStandardError().constData());
        for (int i = 0; i < frames.size(); ++i) {
            QImage expected(tmp.filePath(QString("%1.png").arg(i, 6, 10, QChar('0'))));
            QVERIFY(!expected.isNull());
            auto actual = frames.at(i)[1].value<QImage>();
            auto rgba = expected.convertToFormat(QImage::Format_RGBA8888);
            QCOMPARE(actual.size(), rgba.size());
            QCOMPARE(actual.format(), rgba.format());
            QCOMPARE(actual.sizeInBytes(), rgba.sizeInBytes());
            QVERIFY2(!std::memcmp(actual.constBits(), rgba.constBits(), rgba.sizeInBytes()),
                     qPrintable(QString("Different RGBA at %1 s").arg(times[i])));
        }
        qInfo() << frames.size() << "frames matched capture in" << last << "ms of playback";
    }

    void cancelAndReplay() {
        auto r = request();
        r.settings.fps = 240;
        r.settings.durationMs = 60000;
        r.outgoing = r.root / "missing.png";
        Preview preview;
        QSignalSpy frames(&preview, &Preview::frame), done(&preview, &Preview::finished);
        preview.start(r);
        QVERIFY(frames.wait(10000));
        QCOMPARE(frames.first()[3].toString(), "Neutral background");
        frames.clear();
        // Stall delivery while the worker renders. Only one frame may queue.
        QTest::qSleep(300);
        QCoreApplication::sendPostedEvents(&preview, QEvent::MetaCall);
        QCOMPARE(frames.size(), 1);
        frames.clear();
        QTest::qSleep(100);
        preview.cancel();
        QTest::qWait(100);
        QVERIFY(frames.empty());
        QVERIFY(done.empty());

        r.settings.durationMs = 0;
        for (int i = 2; i <= 32; ++i) {
            r.id = i;
            preview.start(r);
        }
        QVERIFY(done.wait(10000));
        QCOMPARE(done.size(), 1);
        QCOMPARE(done.first()[0].toULongLong(), r.id);
        QCOMPARE(frames.size(), 1);
        QCOMPARE(frames.first()[0].toULongLong(), r.id);
        auto finalImage = frames.first()[1].value<QImage>();
        r.id++;
        preview.start(r);
        QVERIFY(done.wait(10000));
        QCOMPARE(frames.size(), 2);
        QCOMPARE(frames.last()[1].value<QImage>(), finalImage);
        QTest::qWait(100);
        QCOMPARE(frames.size(), 2);
    }

    void errors() {
        Preview preview;
        QSignalSpy frames(&preview, &Preview::frame), done(&preview, &Preview::finished);
        auto r = request();
        r.source = r.root / "CMakeLists.txt";
        preview.start(r);
        QVERIFY(done.wait(10000));
        QVERIFY(!done.last()[1].toString().isEmpty());
        r = request();
        r.root /= "missing-assets";
        preview.start(r);
        QVERIFY(done.wait(10000));
        QVERIFY(done.last()[1].toString().contains("shader"));
        QVERIFY(frames.empty());
    }
};

QTEST_GUILESS_MAIN(PreviewTest)
#include "preview.moc"
