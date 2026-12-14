#pragma once

#include "media/FileFilter.h"
#include "renamer/RenameResultHandler.h"

#include <QDir>
#include <QString>
#include <QStringList>
#include <QVector>

class Movie;


enum class RenameType : int8_t
{
    Movies,
    TvShows,
    Concerts,
    All
};

QString renamerTypeToString(RenameType type);

struct RenamerConfig
{
    QString filePattern;
    QString filePatternMulti;
    QString directoryPattern;
    QString delimiter;
    bool renameFiles = false;
    bool renameDirectories = false;
    bool replaceDelimiter = false;
    bool dryRun = false;
};

class Renamer
{
public:
    using RenameResult = mediaelch::RenameResult;
    using RenameOperation = mediaelch::RenameOperation;
    enum class RenameError : int8_t
    {
        None, // Todo: Be more specific about what error occurred
        Error
    };

    Renamer(RenamerConfig config, mediaelch::RenameResultHandler& resultHandler);

    static QString replace(QString& text, const QString& search, QString replacement);

    static bool rename(QDir& dir, QString newName);
    static bool rename(const QString& file, const QString& newName);

protected:
    void replaceDelimiter(QString& text) const;

protected:
    RenamerConfig m_config;
    mediaelch::RenameResultHandler& m_resultHandler;
    const mediaelch::FileFilter& m_extraFiles;
};
