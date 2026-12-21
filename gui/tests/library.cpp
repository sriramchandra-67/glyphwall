#include "Library.hpp"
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
