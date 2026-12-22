#include "FolderState.hpp"
#include "Library.hpp"
#include "Controller.hpp"
#include <glyphfall/control.hpp>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

FolderState FolderState::load(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const auto data = QJsonDocument::fromJson(file.read(65536)).object();
    const auto directory = data.value("directory").toString();
    if (!QDir::isAbsolutePath(directory))
        return {};
    return {directory, data.value("selected").toString()};
}

bool FolderState::save(const QString& path) const {
    if (path.isEmpty() || !QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    QSaveFile file(path);
    const auto bytes = QJsonDocument(QJsonObject{{"directory", directory}, {"selected", selected}})
                           .toJson(QJsonDocument::Compact);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
}

// Browser history stays separate from the daemon playlist and rendering config.
void FolderState::attach(Library& library, Controller& picker, bool restore) {
    QString playlistPath;
    try {
        playlistPath = QString::fromStdString(gf::utf8(gf::xdgPath(true)));
    } catch (const std::exception& e) {
        qWarning("Cannot locate folder history: %s", e.what());
        return;
    }
    const auto historyPath = QFileInfo(playlistPath).dir().filePath("picker.json");
    QObject::connect(&library, &Library::folderSelection, &library,
                     [historyPath](const QString& folder, const QString& path) {
                         if (!FolderState{folder, path}.save(historyPath))
                             qWarning("Cannot remember the selected folder");
                     });
    if (!restore)
        return;
    QObject::connect(
        &picker, &Controller::statusReceived, &library,
        [&library, historyPath, playlistPath](QString directory, QString selected) {
            // A user choice made while the initial status request was pending wins.
            if (!library.folder().isEmpty() || library.count())
                return;
            const FolderState playing{directory, selected};
            auto recent = load(historyPath);
            if (recent.directory == playing.directory && !playing.selected.isEmpty())
                recent.selected = playing.selected;
            for (const auto& state : {recent, playing, load(playlistPath)}) {
                if (state.directory.isEmpty())
                    continue;
                QFileInfo dir(state.directory);
                if (dir.isAbsolute() && dir.isDir() && dir.isReadable()) {
                    library.openFolder(QUrl::fromLocalFile(state.directory), state.selected);
                    return;
                }
            }
        },
        Qt::SingleShotConnection);
}
