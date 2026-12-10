#include "Renamer.h"

#include "log/Log.h"
#include "settings/Settings.h"
#include "utils/Meta.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QVector>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <string>
#else
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef Q_OS_LINUX
#include <sys/syscall.h>
#endif
#ifdef Q_OS_MACOS
#include <stdio.h>
#endif
#endif

namespace {

enum class NativeRenameResult
{
    Success,
    CrossDevice,
    Failure
};

bool pathEntryExists(const QFileInfo& fileInfo)
{
    return fileInfo.isSymLink() || fileInfo.exists();
}

bool sameSymlinkEntry(const QFileInfo& first, const QFileInfo& second)
{
    if (!first.isSymLink() || !second.isSymLink()) {
        return false;
    }
    if (first.absoluteFilePath().compare(second.absoluteFilePath(), Qt::CaseInsensitive) != 0) {
        return false;
    }
    if (first.fileName() != second.fileName()) {
        const QStringList entries = first.dir().entryList(
            QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        if (entries.contains(first.fileName()) && entries.contains(second.fileName())) {
            return false;
        }
    }

#ifdef Q_OS_WIN
    const auto openSymlink = [](const QString& path) {
        return CreateFileW(path.toStdWString().c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
            OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    };
    const HANDLE firstHandle = openSymlink(first.absoluteFilePath());
    const HANDLE secondHandle = openSymlink(second.absoluteFilePath());
    if (firstHandle == INVALID_HANDLE_VALUE || secondHandle == INVALID_HANDLE_VALUE) {
        if (firstHandle != INVALID_HANDLE_VALUE) {
            CloseHandle(firstHandle);
        }
        if (secondHandle != INVALID_HANDLE_VALUE) {
            CloseHandle(secondHandle);
        }
        return false;
    }

    BY_HANDLE_FILE_INFORMATION firstInfo{};
    BY_HANDLE_FILE_INFORMATION secondInfo{};
    const bool sameEntry = GetFileInformationByHandle(firstHandle, &firstInfo)
                           && GetFileInformationByHandle(secondHandle, &secondInfo)
                           && firstInfo.dwVolumeSerialNumber == secondInfo.dwVolumeSerialNumber
                           && firstInfo.nFileIndexHigh == secondInfo.nFileIndexHigh
                           && firstInfo.nFileIndexLow == secondInfo.nFileIndexLow
                           && (firstInfo.nFileIndexHigh != 0 || firstInfo.nFileIndexLow != 0);
    CloseHandle(firstHandle);
    CloseHandle(secondHandle);
    return sameEntry;
#else
    const QByteArray firstPath = QFile::encodeName(first.absoluteFilePath());
    const QByteArray secondPath = QFile::encodeName(second.absoluteFilePath());
    struct stat firstInfo{};
    struct stat secondInfo{};
    return ::lstat(firstPath.constData(), &firstInfo) == 0 && ::lstat(secondPath.constData(), &secondInfo) == 0
           && firstInfo.st_ino != 0 && firstInfo.st_dev == secondInfo.st_dev && firstInfo.st_ino == secondInfo.st_ino;
#endif
}

#ifndef Q_OS_WIN
NativeRenameResult renameWithHardLink(const QString& source, const QByteArray& sourcePath, const QByteArray& destinationPath)
{
    const QFileInfo sourceInfo(source);
    if (sourceInfo.isDir() && !sourceInfo.isSymLink()) {
        return NativeRenameResult::Failure;
    }
    if (::link(sourcePath.constData(), destinationPath.constData()) == 0) {
        if (::unlink(sourcePath.constData()) == 0) {
            return NativeRenameResult::Success;
        }
        const int sourceError = errno;
        struct stat sourceStat{};
        struct stat destinationStat{};
        if (::lstat(sourcePath.constData(), &sourceStat) != 0
            || ::lstat(destinationPath.constData(), &destinationStat) != 0
            || sourceStat.st_dev != destinationStat.st_dev || sourceStat.st_ino != destinationStat.st_ino
            || ::unlink(destinationPath.constData()) != 0) {
            qCCritical(generic) << "[Renamer] Failed to roll back destination after source unlink failed:"
                                << QFile::decodeName(destinationPath) << "source error:" << sourceError;
        }
        return NativeRenameResult::Failure;
    }
    return errno == EXDEV ? NativeRenameResult::CrossDevice : NativeRenameResult::Failure;
}
#endif

NativeRenameResult renameWithoutCopy(const QString& source, const QString& destination)
{
#ifdef Q_OS_WIN
    const std::wstring sourcePath = source.toStdWString();
    const std::wstring destinationPath = destination.toStdWString();
    if (MoveFileW(sourcePath.c_str(), destinationPath.c_str())) {
        return NativeRenameResult::Success;
    }
    return GetLastError() == ERROR_NOT_SAME_DEVICE ? NativeRenameResult::CrossDevice : NativeRenameResult::Failure;
#else
    const QByteArray sourcePath = QFile::encodeName(source);
    const QByteArray destinationPath = QFile::encodeName(destination);
    int result = -1;
#ifdef Q_OS_LINUX
#ifndef RENAME_NOREPLACE
#define RENAME_NOREPLACE (1 << 0)
#endif
#ifdef SYS_renameat2
    result = static_cast<int>(
        ::syscall(SYS_renameat2, AT_FDCWD, sourcePath.constData(), AT_FDCWD, destinationPath.constData(), RENAME_NOREPLACE));
#else
    return renameWithHardLink(source, sourcePath, destinationPath);
#endif
#elif defined(Q_OS_MACOS)
    result = renamex_np(sourcePath.constData(), destinationPath.constData(), RENAME_EXCL);
#else
    // POSIX rename() may replace a destination created after an existence check.
    return renameWithHardLink(source, sourcePath, destinationPath);
#endif
    if (result == 0) {
        return NativeRenameResult::Success;
    }
    if (errno == EXDEV) {
        return NativeRenameResult::CrossDevice;
    }
#ifdef Q_OS_LINUX
    if (errno == ENOSYS || errno == EINVAL || errno == EOPNOTSUPP) {
        // Older kernels/filesystems may not implement RENAME_NOREPLACE.
        // The link/unlink fallback cannot handle directories, so fail those safely.
        return renameWithHardLink(source, sourcePath, destinationPath);
    }
#endif
    return NativeRenameResult::Failure;
#endif
}

bool renameFile(const QString& source, const QString& destination)
{
    if (pathEntryExists(QFileInfo(destination))) {
        return false;
    }

    const NativeRenameResult result = renameWithoutCopy(source, destination);
    if (result == NativeRenameResult::Success) {
        return true;
    }
    if (result == NativeRenameResult::CrossDevice) {
        return QFile(source).rename(destination);
    }
    return false;
}

bool renameDirectory(const QString& source, const QString& destination)
{
    return renameWithoutCopy(source, destination) == NativeRenameResult::Success;
}

} // namespace


QString renamerTypeToString(RenameType type)
{
    switch (type) {
    case RenameType::All: return "All";
    case RenameType::Movies: return "Movies";
    case RenameType::Concerts: return "Concerts";
    case RenameType::TvShows: return "TvShows";
    }
    qCWarning(generic) << "Unknown RenamerType";
    MediaElch_Debug_Unreachable();
    return "unknown";
}

/**
 * \brief Renamer base class for renaming files according to given patterns.
 *        Note: Currently RenamerDialog is required as a parameter. This may
 *        change in the future.
 * \param renamerConfig Configuration on pattern, etc. used by this renamer
 * \param dialog RenamerDialog that is notified on failure.
 */
Renamer::Renamer(RenamerConfig renamerConfig, RenamerDialog* dialog) :
    m_config(std::move(renamerConfig)),
    m_dialog{dialog},
    m_extraFiles(Settings::instance()->advanced()->subtitleFilters())
{
}
QString Renamer::replace(QString& text, const QString& search, QString replacement)
{
    text.replace("<" + search + ">", replacement.trimmed());
    return text;
}

void Renamer::replaceDelimiter(QString& text) const
{
    if (m_config.replaceDelimiter) {
        text.replace(" ", m_config.delimiter);
    }
}

bool Renamer::rename(const QString& file, const QString& newName)
{
    const QFileInfo sourceInfo(file);
    const QFileInfo newFileInfo(newName);
    if (!pathEntryExists(sourceInfo)) {
        return false;
    }

    const bool sameFilePath = sourceInfo.absoluteFilePath() == newFileInfo.absoluteFilePath()
                              || sameSymlinkEntry(sourceInfo, newFileInfo)
                              || (!sourceInfo.isSymLink() && !newFileInfo.isSymLink()
                                  && sourceInfo.canonicalFilePath() == newFileInfo.canonicalFilePath());
    if (pathEntryExists(newFileInfo) && !sameFilePath) {
        return false;
    }

    if (pathEntryExists(newFileInfo)) {
        const QString temporaryName = newName + ".tmp";
        if (!renameFile(file, temporaryName)) {
            return false;
        }
        if (renameFile(temporaryName, newName)) {
            return true;
        }
        renameFile(temporaryName, file);
        return false;
    }
    return renameFile(file, newName);
}

bool Renamer::rename(QDir& dir, QString newName)
{
    if (QString::compare(dir.path(), newName, Qt::CaseInsensitive) == 0) {
        const QString temporaryName = dir.path() + "tmp";
        if (!renameDirectory(dir.path(), temporaryName)) {
            return false;
        }
        if (renameDirectory(temporaryName, newName)) {
            return true;
        }
        renameDirectory(temporaryName, dir.path());
        return false;
    }
    return renameDirectory(dir.path(), newName);
}
