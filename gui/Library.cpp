#include "Library.hpp"
#include <glyphfall/media.hpp>
#include <QCache>
#include <QDir>
#include <QQmlContext>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QPainter>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QtConcurrentRun>
#include <algorithm>
#include <atomic>

namespace {
enum Role { Filename = Qt::UserRole + 1, Video, Thumbnail, Unreadable, FilePath, IsFolder };
using Cache = QCache<QString, QImage>;

// Images load synchronously from memory on the model thread. No second QML disk
// or pixmap cache, and no file paths, escape sequences or queries in the URLs.
class Provider final : public QQuickImageProvider {
    std::shared_ptr<Cache> images;

  public:
    explicit Provider(std::shared_ptr<Cache> cache)
        : QQuickImageProvider(Image), images(std::move(cache)) {}
    QImage requestImage(const QString& id, QSize* size, const QSize&) override {
        auto* img = images->object(id);
        if (img && size)
            *size = img->size();
        return img ? *img : QImage{};
    }
};

struct Scan {
    QStringList folders, files;
    QString error;
};
using Cancel = std::shared_ptr<std::atomic_bool>;

bool isVideo(const QString& extension) {
    return extension == ".mp4" || extension == ".webm" || extension == ".mkv";
}

Scan scanFolder(QString folder, Cancel cancel, bool browse) {
    Scan result;
    try {
        // Match Playlist::open's case-insensitive filter and native path order.
        std::vector<gf::Path> sorted;
        for (const auto& entry : std::filesystem::directory_iterator(gf::pathFromUtf8(folder.toStdString()))) {
            if (*cancel)
                return {};
            auto ext = QString::fromStdString(gf::utf8(entry.path().extension())).toLower();
            std::error_code ec;
            if (browse && entry.is_directory(ec)) {
                if (!gf::utf8(entry.path().filename()).starts_with('.'))
                    result.folders.append(QString::fromStdString(gf::utf8(entry.path())));
                continue;
            }
            if ((isVideo(ext) || ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".webp") &&
                entry.is_regular_file(ec))
                sorted.push_back(entry.path());
        }
        result.folders.sort(Qt::CaseInsensitive);
        std::sort(sorted.begin(), sorted.end());
        for (auto& file : sorted) {
            if (*cancel)
                return {};
            result.files.append(QString::fromStdString(gf::utf8(file)));
        }
    } catch (const std::exception&) {
        result.error = "Cannot read this folder. Check its location and permissions.";
    }
    return result;
}

QImage makeThumbnail(QString path) {
    try {
        auto frame = gf::Decoder(gf::pathFromUtf8(path.toStdString())).at(0);
        QImage pixels(frame->rgba.data(), frame->w, frame->h, QImage::Format_RGBA8888);
        // Center crop before scaling, including non-square pixels. Never allocate
        // an intermediate proportional to an untrusted aspect ratio.
        QImage thumb(240, 120, QImage::Format_ARGB32_Premultiplied);
        const double w = std::min<double>(frame->w, 2 * frame->h / frame->sar);
        const double h = std::min<double>(frame->h, frame->w * frame->sar / 2);
        QPainter painter(&thumb);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.drawImage(thumb.rect(), pixels, QRectF((frame->w - w) / 2, (frame->h - h) / 2, w, h));
        return thumb;
    } catch (const std::exception&) {
        return {};
    }
}
} // namespace

struct Library::Impl {
    bool browser = false;
    Scan listingData;
    QString query;
    QList<int> originalRows;
    int directories = 0;
    QStringList files;
    QString folder, notice, preferredFile;
    int current = -1, first = 0, last = -1;
    quint64 generation = 0;
    bool scanning = false, decoding = false;
    Cancel scan;
    QFutureWatcher<Scan> listing;
    QFutureWatcher<QImage> image;
    int imageRow = -1;
    quint64 imageGeneration = 0;
    std::shared_ptr<Cache> cache = std::make_shared<Cache>(96);
    QString key(int row) const {
        // A filename keeps its cache entry as the search narrows or expands.
        if (browser)
            return QString::number(originalRows.at(row));
        return QString::number(generation) + "/" + QString::number(row);
    }
};

Library::Library(QObject* parent, Mode mode) : QAbstractListModel(parent), p(std::make_unique<Impl>()) {
    p->browser = mode == Mode::Browser;
    connect(&p->listing, &QFutureWatcher<Scan>::finished, this, [this] {
        bool cancelled = *p->scan;
        p->scan.reset();
        if (cancelled) {
            if (p->scanning)
                startScan();
            return;
        }
        const auto result = p->listing.result();
        p->scanning = false;
        p->notice = result.error;
        if (p->browser) {
            p->listingData = result;
            applyFilter();
            return;
        }
        beginResetModel();
        p->files = result.files;
        endResetModel();
        if (rowCount()) {
            select(std::max<qsizetype>(0, p->files.indexOf(p->preferredFile)));
        } else {
            if (p->notice.isEmpty()) {
                p->notice = "No supported images or videos in this folder.";
                emit folderSelection(p->folder, {});
            }
            emit changed();
        }
    });
    connect(&p->image, &QFutureWatcher<QImage>::finished, this, [this] {
        if (p->imageGeneration == p->generation) {
            const auto row = p->imageRow;
            p->cache->insert(p->key(row), new QImage(p->image.result()));
            emit dataChanged(index(row), index(row), {Thumbnail, Unreadable});
        }
        p->decoding = false;
        nextThumbnail();
    });
}

Library::~Library() {
    if (p->scan)
        *p->scan = true;
    // Workers only hold value arguments. The Qt pool joins them at app exit.
}

void Library::install(QQmlEngine* engine) {
    engine->addImageProvider("thumbnail", new Provider(p->cache));
    auto* browser = new Library(engine, Mode::Browser);
    engine->addImageProvider("browse", new Provider(browser->p->cache));
    engine->rootContext()->setContextProperty("folderBrowser", browser);
    connect(browser, &Library::folderChosen, this, &Library::openFolder);
}

int Library::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : p->files.size();
}

QHash<int, QByteArray> Library::roleNames() const {
    return {{FilePath, "filePath"}, {IsFolder, "isFolder"},   {Filename, "filename"},
            {Video, "video"},       {Thumbnail, "thumbnail"}, {Unreadable, "unreadable"}};
}

QVariant Library::data(const QModelIndex& index, int role) const {
    auto row = index.row();
    if (row < 0 || row >= rowCount())
        return {};
    switch (role) {
    case IsFolder:
        return row < p->directories;
    case FilePath:
        return p->files[row];
    case Filename:
        return QFileInfo(p->files[row]).fileName();
    case Video:
        return row >= p->directories && isVideo("." + QFileInfo(p->files[row]).suffix().toLower());
    case Thumbnail:
    case Unreadable: {
        auto key = p->key(row);
        auto* image = p->cache->object(key);
        if (role == Unreadable)
            return image && image->isNull();
        if (!image || image->isNull())
            return QString{};
        return (p->browser ? "image://browse/" : "image://thumbnail/") + key;
    }
    default:
        return {};
    }
}

QString Library::folder() const {
    return p->folder;
}
QString Library::notice() const {
    return p->notice;
}
bool Library::scanning() const {
    return p->scanning;
}
int Library::directoryCount() const {
    return p->directories;
}
int Library::current() const {
    return p->current;
}

void Library::reset() {
    if (p->scan)
        *p->scan = true;
    ++p->generation;
    p->scanning = false;
    p->current = -1;
    p->folder.clear();
    p->preferredFile.clear();
    p->listingData = {};
    p->originalRows.clear();
    p->directories = 0;
    p->query.clear();
    p->files.clear();
    p->notice.clear();
    p->cache->clear();
}

void Library::openFile(QUrl file) {
    beginResetModel();
    reset();
    if (file.isLocalFile() && QFileInfo(file.toLocalFile()).isFile())
        p->files.append(QFileInfo(file.toLocalFile()).absoluteFilePath());
    else
        p->notice = "Choose an existing local image or video.";
    endResetModel();
    if (rowCount())
        select(0);
    else {
        emit cleared();
        emit changed();
    }
}

void Library::openFolder(QUrl directory, QString preferredFile) {
    beginResetModel();
    reset();
    if (directory.isLocalFile() && !directory.toLocalFile().isEmpty()) {
        p->folder = QFileInfo(directory.toLocalFile()).absoluteFilePath();
        p->preferredFile = std::move(preferredFile);
        p->scanning = true;
    } else
        p->notice = "Choose a local folder.";
    endResetModel();
    emit cleared();
    emit changed();
    // Keep only the latest pending scan if a cancelled one is still unwinding.
    if (p->scanning && !p->scan)
        startScan();
}

void Library::startScan() {
    p->scan = std::make_shared<std::atomic_bool>(false);
    p->listing.setFuture(QtConcurrent::run(scanFolder, p->folder, p->scan, p->browser));
}

void Library::browse(QString path) {
    if (path.isEmpty() || path == "~")
        path = QDir::homePath();
    else if (path.startsWith("~/"))
        path.replace(0, 1, QDir::homePath());
    else if (QDir::isRelativePath(path))
        path = QDir(p->folder).absoluteFilePath(path);
    openFolder(QUrl::fromLocalFile(QDir::cleanPath(path)));
}

void Library::filter(QString text) {
    if (!p->browser || text == p->query)
        return;
    p->query = text;
    if (!p->scanning)
        applyFilter();
}

void Library::applyFilter() {
    beginResetModel();
    ++p->generation;
    p->current = -1;
    p->files.clear();
    p->originalRows.clear();
    int row = 0;
    auto append = [this, &row](const QStringList& paths) {
        for (const auto& path : paths) {
            if (p->query.isEmpty() ||
                QFileInfo(path).fileName().contains(p->query, Qt::CaseInsensitive)) {
                p->originalRows.append(row);
                p->files.append(path);
            }
            ++row;
        }
    };
    append(p->listingData.folders);
    p->directories = rowCount();
    append(p->listingData.files);
    endResetModel();
    emit changed();
    nextThumbnail();
}

void Library::dismiss() {
    beginResetModel();
    reset();
    endResetModel();
    emit changed();
}

void Library::useFolder() {
    if (p->browser && !p->scanning && !p->folder.isEmpty() && p->notice.isEmpty())
        emit folderChosen(QUrl::fromLocalFile(p->folder), p->files.value(p->current));
}

void Library::follow(const QString& file) {
    const auto row = p->files.indexOf(file);
    if (row >= 0 && row != p->current)
        select(row);
}
void Library::step(int direction) {
    const auto n = rowCount();
    if (n > 1)
        select((p->current + direction + n) % n);
}
void Library::select(int row) {
    if (row < 0 || row >= rowCount())
        return;
    if (row < p->directories) {
        browse(p->files.at(row));
        return;
    }
    p->current = row;
    if (!p->browser) {
        if (!p->folder.isEmpty())
            emit folderSelection(p->folder, p->files.at(row));
        emit selected(p->files.at(row));
    }
    emit changed();
    nextThumbnail();
}

void Library::viewport(int first, int last) {
    p->first = std::clamp(first, 0, rowCount());
    p->last = std::min(last, p->first + 63);
    nextThumbnail();
}

void Library::nextThumbnail() {
    // One running decoder. At completion consult just the *current* viewport,
    // so rapid flicking never builds a backlog of invisible work.
    if (p->decoding)
        return;
    for (int row = std::max(p->directories, p->first); row <= p->last && row < rowCount(); ++row) {
        QString key = p->key(row);
        if (p->cache->object(key))
            continue;
        p->decoding = true;
        p->imageRow = row;
        p->imageGeneration = p->generation;
        p->image.setFuture(QtConcurrent::run(makeThumbnail, p->files.at(row)));
        break;
    }
}
