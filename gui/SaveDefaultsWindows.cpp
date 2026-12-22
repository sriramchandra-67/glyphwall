#include <glyphfall/core.hpp>
#include <windows.h>
#include <QByteArray>
#include <QDir>
#include <QString>
#include <QUuid>
#include <system_error>
#include <cstring>

namespace gf {
// Preserve the original handle's contents for readers across replacement.
// Windows 10 supports POSIX-style rename on NTFS even with an open target.
void saveDefaultsWindows(const QString& filename, const QByteArray& bytes) {
    auto path = QDir::toNativeSeparators(filename).toStdWString();
    auto temp = path + L"." + QUuid::createUuid().toString(QUuid::Id128).toStdWString();
    auto size = DWORD(path.size() * sizeof(wchar_t));
    std::vector<unsigned char> buffer(sizeof(FILE_RENAME_INFO) + size);
    auto rename = reinterpret_cast<FILE_RENAME_INFO*>(buffer.data());
    rename->Flags = FILE_RENAME_FLAG_REPLACE_IF_EXISTS | FILE_RENAME_FLAG_POSIX_SEMANTICS;
    rename->FileNameLength = size;
    std::memcpy(rename->FileName, path.data(), size);
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE | DELETE, 0, nullptr,
                              CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        throw std::system_error(GetLastError(), std::system_category(), "Create temporary settings");
    DWORD written = 0;
    bool complete = WriteFile(file, bytes.data(), DWORD(bytes.size()), &written, nullptr) &&
                    written == bytes.size() && FlushFileBuffers(file);
    bool renamed = complete && SetFileInformationByHandle(file, FileRenameInfoEx, rename,
                                                         DWORD(buffer.size()));
    DWORD error = GetLastError();
    CloseHandle(file);
    if (renamed)
        return;
    if (complete && (error == ERROR_INVALID_PARAMETER || error == ERROR_NOT_SUPPORTED)) {
        if (MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return;
        error = GetLastError();
    }
    DeleteFileW(temp.c_str());
    throw std::system_error(error, std::system_category(), "Replace settings");
}
} // namespace gf
