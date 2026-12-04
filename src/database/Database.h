#pragma once

#include "data/TmdbId.h"
#include "database/DatabaseId.h"
#include "globals/Globals.h"
#include "media/Path.h"

#include <QSqlDatabase>
#include <QString>
#include <QStringList>
#include <memory>

class Database : public QObject
{
    Q_OBJECT
public:
    explicit Database(QObject* parent = nullptr);
    /// Open a specific database, including SQLite's ":memory:" database for isolated tests.
    explicit Database(const QString& databaseName, QObject* parent = nullptr);
    ~Database() override;

    /// \brief Create a new connection for the calling thread.
    static Database* newConnection(QObject* parent);

    static int schemaVersion();
    QSqlDatabase db();
    QString initializationError() const { return m_initializationError; }

    void addImport(QString fileName, QString type, mediaelch::DirectoryPath path);
    bool guessImport(QString fileName, QString& type, QString& path);

    void setLabel(const mediaelch::FileList& fileNames, ColorLabel color);
    ColorLabel getLabel(const mediaelch::FileList& fileNames);

    /// For testing.
    QString getSchema();

private:
    bool setupDatabase();
    ELCH_NODISCARD bool getSqliteTables(QStringList& tables);
    ELCH_NODISCARD bool checkSettingsTable(int& version);
    ELCH_NODISCARD bool migrateToVersion(int& version, int targetVersion, const QStringList& migrationFiles);
    ELCH_NODISCARD bool applyPragmas();

private:
    mediaelch::DirectoryPath m_dataLocation;
    std::unique_ptr<QSqlDatabase> m_db;
    bool updateDbVersion(int version);
    QString m_initializationError;
};
