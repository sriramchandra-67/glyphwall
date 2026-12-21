#pragma once
#include <QString>

class Controller;
class Library;

struct FolderState {
    QString directory;
    QString selected;

    static void attach(Library& library, Controller& picker, bool restore);
    static FolderState load(const QString& path);
    bool save(const QString& path) const;
};
