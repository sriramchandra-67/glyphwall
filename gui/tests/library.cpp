#include "Library.hpp"
#include "FolderState.hpp"
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class LibraryTest : public QObject {
    Q_OBJECT

  private slots:
    void browsing() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Library library;
        QSignalSpy selected(&library, &Library::selected);
        QSignalSpy cleared(&library, &Library::cleared);
        QImage png(64, 48, QImage::Format_RGB32);
        png.fill(Qt::magenta);
        auto path = dir.filePath("a # '観%.PNG");
        QVERIFY(png.save(path));
        QVERIFY(QFile(dir.filePath("b.Mp4")).open(QFile::WriteOnly));
        QVERIFY(QFile(dir.filePath("other.txt")).open(QFile::WriteOnly));
        library.openFolder(QUrl::fromLocalFile(dir.path()));
        QCOMPARE(cleared.count(), 1);
        QTRY_COMPARE(library.rowCount(), 2);
        QCOMPARE(selected.constLast().at(0).toString(), path);
        auto roles = library.roleNames();
        auto url = roles.key("thumbnail");
        auto bad = roles.key("unreadable");
        QVERIFY(library.index(1).data(roles.key("video")).toBool());
        library.viewport(1, 1);
        QTRY_VERIFY(library.index(1).data(bad).toBool());
        QVERIFY(library.index(0).data(url).toString().isEmpty());
        library.viewport(0, 0);
        QTRY_VERIFY(!library.index(0).data(url).toString().isEmpty());
        library.select(1);
        QCOMPARE(library.current(), 1);
        QCOMPARE(selected.count(), 2);
        library.openFile(QUrl::fromLocalFile(path));
        QVERIFY(library.folder().isEmpty());
        QCOMPARE(library.current(), 0);
        QCOMPARE(library.rowCount(), 1);
        QCOMPARE(selected.constLast().at(0).toString(), path);
    }

    void searchAndConfirm() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto folder = dir.filePath("Summer # 夏");
        QVERIFY(QDir().mkdir(folder));
        QImage image(16, 16, QImage::Format_RGB32);
        image.fill(Qt::blue);
        QVERIFY(image.save(dir.filePath("Ocean.png")));
        QVERIFY(image.save(folder + "/Cloud.png"));
        QVERIFY(image.save(folder + "/Sunrise.png"));
        QVERIFY(QFile(dir.filePath("unrelated.txt")).open(QFile::WriteOnly));

        Library browser(nullptr, Library::Mode::Browser), sources;
        connect(&browser, &Library::folderChosen, &sources, &Library::openFolder);
        QSignalSpy selected(&sources, &Library::selected);
        browser.browse(dir.path());
        QTRY_COMPARE(browser.count(), 2);
        const auto roles = browser.roleNames();
        QCOMPARE(browser.directoryCount(), 1);
        QVERIFY(browser.index(0).data(roles.key("isFolder")).toBool());
        browser.filter("oCE");
        QCOMPARE(browser.count(), 1);
        QCOMPARE(browser.directoryCount(), 0);
        browser.viewport(0, 0);
        QTRY_VERIFY(!browser.index(0).data(roles.key("thumbnail")).toString().isEmpty());
        browser.filter("");
        QVERIFY(!browser.index(1).data(roles.key("thumbnail")).toString().isEmpty());
        browser.filter("夏");
        QCOMPARE(browser.count(), 1);
        browser.select(0);
        QTRY_COMPARE(browser.count(), 2);
        QCOMPARE(browser.folder(), folder);
        browser.filter("sun");
        browser.select(0);
        QCOMPARE(sources.count(), 0);
        QCOMPARE(selected.count(), 0);
        browser.useFolder();
        browser.dismiss();
        QTRY_COMPARE(selected.count(), 1);
        QCOMPARE(sources.count(), 2);
        QCOMPARE(sources.current(), 1);
        QCOMPARE(selected.first().at(0).toString(), folder + "/Sunrise.png");

        browser.browse(folder);
        browser.browse("..");
        QTRY_COMPARE(browser.count(), 2);
        QCOMPARE(browser.folder(), dir.path());
        browser.dismiss();
        QCOMPARE(selected.count(), 1);
        QCOMPARE(sources.folder(), folder);
        browser.browse(dir.filePath("missing"));
        QTRY_VERIFY(!browser.scanning());
        QVERIFY(!browser.notice().isEmpty());
        browser.useFolder();
        QCOMPARE(sources.folder(), folder);
    }

    void restoreSelection() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto first = dir.filePath("a.png");
        const auto second = dir.filePath("z # 雪.jpg");
        const auto state = dir.filePath("state/picker.json");
        QVERIFY(QFile(first).open(QFile::WriteOnly));
        QVERIFY(QFile(second).open(QFile::WriteOnly));
        FolderState choice{dir.path(), second};
        QVERIFY(choice.save(state));
        const auto saved = FolderState::load(state);
        QCOMPARE(saved.directory, dir.path());
        QCOMPARE(saved.selected, second);
        Library library;
        QSignalSpy selected(&library, &Library::selected);
        library.openFolder(QUrl::fromLocalFile(saved.directory), saved.selected);
        QTRY_COMPARE(selected.count(), 1);
        QCOMPARE(selected.first().at(0).toString(), second);
        QCOMPARE(library.current(), 1);
        QVERIFY(QFile::remove(second));
        library.openFolder(QUrl::fromLocalFile(saved.directory), saved.selected);
        QTRY_COMPARE(selected.count(), 2);
        QCOMPARE(selected.last().at(0).toString(), first);
        QVERIFY(QFile(state).open(QFile::WriteOnly | QFile::Truncate));
        QVERIFY(FolderState::load(state).directory.isEmpty());
    }

    void switchFolders() {
        QTemporaryDir large, empty;
        QVERIFY(large.isValid() && empty.isValid());
        for (int i = 0; i < 500; ++i)
            QVERIFY(QFile(large.filePath(QString::number(i) + ".jpg")).open(QFile::WriteOnly));
        Library library;
        QSignalSpy selected(&library, &Library::selected);
        auto url = QUrl::fromLocalFile(large.path());
        for (int i = 0; i < 100; ++i)
            library.openFolder(url);
        library.openFolder(QUrl::fromLocalFile(empty.path()));
        QTRY_VERIFY(!library.scanning());
        QVERIFY(!library.notice().isEmpty());
        QCOMPARE(library.rowCount(), 0);
        QCOMPARE(selected.count(), 0);
        library.openFolder(url);
        QTRY_COMPARE(library.rowCount(), 500);
        for (int i = 0; i < 490; ++i)
            library.viewport(i, i + 5);
        auto unreadable = library.roleNames().key("unreadable");
        QTRY_VERIFY(library.index(494).data(unreadable).toBool());
        QVERIFY(!library.index(240).data(unreadable).toBool());
        library.viewport(0, 49);
        QTRY_VERIFY(library.index(49).data(unreadable).toBool());
        library.viewport(50, 99);
        QTRY_VERIFY(library.index(99).data(unreadable).toBool());
        // Even negative cache entries must be evicted.
        QVERIFY(!library.index(0).data(unreadable).toBool());
        QVERIFY(!library.index(494).data(unreadable).toBool());
        library.openFolder(url);
        library.openFile(QUrl("https://example.invalid/"));
        QVERIFY(!library.notice().isEmpty());
        QVERIFY(!library.scanning());
        QCOMPARE(library.rowCount(), 0);
    }
};

QTEST_GUILESS_MAIN(LibraryTest)
#include "library.moc"
