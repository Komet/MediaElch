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

#ifndef Q_OS_WIN
NativeRenameResult renameWithHardLink(const QString& source, const QByteArray& sourcePath, const QByteArray& destinationPath)
{
    const QFileInfo sourceInfo(source);
    if (sourceInfo.isDir() && !sourceInfo.isSymLink()) {
        return NativeRenameResult::Failure;
    }
    if (::link(sourcePath.constData(), destinationPath.constData()) == 0) {
        return ::unlink(sourcePath.constData()) == 0 ? NativeRenameResult::Success : NativeRenameResult::Failure;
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
    if (QFileInfo::exists(destination)) {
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
    QFile f(file);
    if (!f.exists()) {
        return false;
    }

    const QFileInfo sourceInfo(file);
    const QFileInfo newFileInfo(newName);
    const bool sameFilePath = sourceInfo.absoluteFilePath() == newFileInfo.absoluteFilePath()
                              || (!sourceInfo.isSymLink() && !newFileInfo.isSymLink()
                                  && sourceInfo.canonicalFilePath() == newFileInfo.canonicalFilePath());
    if (newFileInfo.exists() && !sameFilePath) {
        return false;
    }

    if (newFileInfo.exists()) {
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
