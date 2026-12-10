#include "test/test_helpers.h"

#include "data/concert/Concert.h"
#include "data/movie/Movie.h"
#include "data/tv_show/TvShow.h"
#include "renamer/ConcertRenamer.h"
#include "renamer/EpisodeRenamer.h"
#include "renamer/MovieRenamer.h"
#include "renamer/Renamer.h"
#include "renamer/RenamerUtils.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QCoreApplication>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryDir>
#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

#ifdef Q_OS_LINUX
TEST_CASE("Renamer rolls back a failed hard-link move", "[renamer][files]")
{
    if (qEnvironmentVariableIsSet("MEDIAELCH_RENAME_FAULT_TEST")) {
        QTemporaryDir tmp;
        REQUIRE(tmp.isValid());
        const QString source = tmp.filePath("source.mkv");
        const QString destination = tmp.filePath("destination.mkv");
        QFile file(source);
        REQUIRE(file.open(QIODevice::WriteOnly));
        REQUIRE(file.write("original") == 8);
        file.close();
        CHECK_FALSE(Renamer::rename(source, destination));
        CHECK(QFileInfo::exists(source));
        CHECK_FALSE(QFileInfo::exists(destination));
        REQUIRE(file.open(QIODevice::ReadOnly));
        CHECK(file.readAll() == "original");
        return;
    }

    const QString strace = QStandardPaths::findExecutable("strace");
    if (strace.isEmpty()) {
        WARN("strace is unavailable; hard-link fault injection skipped");
        return;
    }
    QProcess probe;
    probe.start(strace, {"-e", "trace=none", "true"});
    REQUIRE(probe.waitForFinished(5000));
    if (probe.exitCode() != 0) {
        WARN("strace is not permitted; hard-link fault injection skipped");
        return;
    }
    QProcess child;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert("MEDIAELCH_RENAME_FAULT_TEST", "1");
    child.setProcessEnvironment(environment);
    child.setProcessChannelMode(QProcess::MergedChannels);
    child.start(strace, {"-e", "inject=renameat2:error=ENOSYS", "-e", "inject=unlink:error=EACCES:when=1",
        QCoreApplication::applicationFilePath(), "Renamer rolls back a failed hard-link move", "-r", "compact"});
    REQUIRE(child.waitForFinished(30000));
    INFO(child.readAll().toStdString());
    CHECK(child.exitStatus() == QProcess::NormalExit);
    CHECK(child.exitCode() == 0);
}
#endif

/// Ensure that we can access all data/conditions that are provided as placeholders.
/// This should catch cases where we access nullptr, etc.
void loadDataForAllPlaceholders(mediaelch::RenamerPlaceholders& placeholderProvider, mediaelch::RenamerData& data)
{
    for (const auto& placeholder : placeholderProvider.placeholders()) {
        const bool val = data.passesCondition(placeholder.name);
        Q_UNUSED(val);
        CHECK(true);
    }
}

TEST_CASE("TvShow Renamer works", "[renamer][tv_show]")
{
    mediaelch::TvShowRenamerPlaceholders placeholders;

    SECTION("Handles empty tv shows")
    {
        TvShow show;
        mediaelch::TvShowRenamerData data{show};
        loadDataForAllPlaceholders(placeholders, data);
    }
}

TEST_CASE("Episode Renamer works", "[renamer][episode]")
{
    mediaelch::EpisodeRenamerPlaceholders placeholders;

    SECTION("Handles empty episodes")
    {
        TvShowEpisode episode;
        mediaelch::EpisodeRenamerData data{episode};
        loadDataForAllPlaceholders(placeholders, data);
    }
}

TEST_CASE("Movie Renamer works", "[renamer][movie]")
{
    mediaelch::MovieRenamerPlaceholders placeholders;

    SECTION("Handles empty movies")
    {
        Movie movie;
        mediaelch::MovieRenamerData data{movie};
        loadDataForAllPlaceholders(placeholders, data);
    }
}

TEST_CASE("Concert Renamer works", "[renamer][concert]")
{
    mediaelch::ConcertRenamerPlaceholders placeholders;

    SECTION("Handles empty concerts")
    {
        Concert concert;
        mediaelch::ConcertRenamerData data{concert};
        loadDataForAllPlaceholders(placeholders, data);
    }
}

TEST_CASE("uniqueDirectoryName avoids existing directories", "[renamer][utils]")
{
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    QDir dir(tmp.path());

    SECTION("returns the desired name when it is free")
    {
        CHECK(mediaelch::uniqueDirectoryName(dir, "Movie (2024)") == "Movie (2024)");
    }

    SECTION("appends a counter to the desired name, never to an already-suffixed result")
    {
        REQUIRE(dir.mkdir("Movie"));
        CHECK(mediaelch::uniqueDirectoryName(dir, "Movie") == "Movie 1");

        REQUIRE(dir.mkdir("Movie 1"));
        CHECK(mediaelch::uniqueDirectoryName(dir, "Movie") == "Movie 2");

        REQUIRE(dir.mkdir("Movie 2"));
        CHECK(mediaelch::uniqueDirectoryName(dir, "Movie") == "Movie 3");
    }
}

TEST_CASE("fileNameMatchesBaseName rejects partial filename prefixes", "[renamer][utils]")
{
    CHECK(mediaelch::fileNameMatchesBaseName("Movie Part 1.en.srt", "Movie Part 1"));
    CHECK(mediaelch::fileNameMatchesBaseName("movie part 1.mkv", "Movie Part 1"));
    CHECK_FALSE(mediaelch::fileNameMatchesBaseName("Movie Part 10.en.srt", "Movie Part 1"));
    CHECK_FALSE(mediaelch::fileNameMatchesBaseName("Movie Part 1Extended.en.srt", "Movie Part 1"));
}

TEST_CASE("Renamer does not overwrite a temporary destination", "[renamer][files]")
{
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());

    const QString filePath = tmp.filePath("movie.mkv");
    const QString tempPath = filePath + ".tmp";
    QFile file(filePath);
    REQUIRE(file.open(QIODevice::WriteOnly));
    REQUIRE(file.write(QByteArray("original")) == 8);
    file.close();

    QFile existingTemp(tempPath);
    REQUIRE(existingTemp.open(QIODevice::WriteOnly));
    REQUIRE(existingTemp.write(QByteArray("keep")) == 4);
    existingTemp.close();

    CHECK_FALSE(Renamer::rename(filePath, filePath));
    CHECK(QFile::exists(filePath));
    CHECK(QFile::exists(tempPath));

    REQUIRE(existingTemp.open(QIODevice::ReadOnly));
    CHECK(existingTemp.readAll() == "keep");
}

TEST_CASE("Renamer preserves a source when the destination already exists", "[renamer][files]")
{
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());

    const QString sourcePath = tmp.filePath("source.mkv");
    const QString destinationPath = tmp.filePath("destination.mkv");
    QFile source(sourcePath);
    REQUIRE(source.open(QIODevice::WriteOnly));
    REQUIRE(source.write(QByteArray("source")) == 6);
    source.close();

    QFile destination(destinationPath);
    REQUIRE(destination.open(QIODevice::WriteOnly));
    REQUIRE(destination.write(QByteArray("keep")) == 4);
    destination.close();

    CHECK_FALSE(Renamer::rename(sourcePath, destinationPath));
    CHECK(QFile::exists(sourcePath));
    REQUIRE(destination.open(QIODevice::ReadOnly));
    CHECK(destination.readAll() == "keep");
}

#ifdef Q_OS_UNIX
TEST_CASE("Renamer can case-rename a symlink without following its target", "[renamer][files]")
{
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());

    const QString missingTargetPath = tmp.filePath("missing-target.mkv");
    const QString sourcePath = tmp.filePath("source.mkv");
    const QString destinationPath = tmp.filePath("Source.mkv");
    REQUIRE(QFile::link(missingTargetPath, sourcePath));

    CHECK(Renamer::rename(sourcePath, destinationPath));
    CHECK(QFileInfo(destinationPath).isSymLink());
    CHECK_FALSE(QFileInfo(destinationPath).exists());
    const QStringList entries = QDir(tmp.path()).entryList(QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot);
    CHECK(entries.contains("Source.mkv"));
    CHECK_FALSE(entries.contains("source.mkv"));
}

TEST_CASE("Renamer does not treat a distinct symlink to the same target as its source", "[renamer][files]")
{
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());

    const QString targetPath = tmp.filePath("target.mkv");
    const QString sourcePath = tmp.filePath("source.mkv");
    const QString destinationPath = tmp.filePath("destination.mkv");
    QFile target(targetPath);
    REQUIRE(target.open(QIODevice::WriteOnly));
    REQUIRE(target.write(QByteArray("target")) == 6);
    target.close();
    REQUIRE(QFile::link(targetPath, sourcePath));
    REQUIRE(QFile::link(targetPath, destinationPath));

    CHECK_FALSE(Renamer::rename(sourcePath, destinationPath));
    CHECK(QFileInfo(sourcePath).isSymLink());
    CHECK(QFileInfo(destinationPath).isSymLink());
    REQUIRE(target.open(QIODevice::ReadOnly));
    CHECK(target.readAll() == "target");
}

TEST_CASE("Renamer preserves distinct hard-linked symlinks", "[renamer][files]")
{
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString sourcePath = tmp.filePath("link.mkv");
    const QString destinationPath = tmp.filePath("Link.mkv");
    REQUIRE(QFile::link(tmp.filePath("missing.mkv"), sourcePath));
    if (QFileInfo(destinationPath).isSymLink()) {
        return;
    }
    REQUIRE(::link(QFile::encodeName(sourcePath).constData(), QFile::encodeName(destinationPath).constData()) == 0);
    CHECK_FALSE(Renamer::rename(sourcePath, destinationPath));
    CHECK(QFileInfo(sourcePath).isSymLink());
    CHECK(QFileInfo(destinationPath).isSymLink());
}

TEST_CASE("Renamer does not treat a symlink as its target when checking collisions", "[renamer][files]")
{
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());

    const QString targetPath = tmp.filePath("target.mkv");
    const QString symlinkPath = tmp.filePath("source.mkv");
    QFile target(targetPath);
    REQUIRE(target.open(QIODevice::WriteOnly));
    REQUIRE(target.write(QByteArray("target")) == 6);
    target.close();
    REQUIRE(QFile::link(targetPath, symlinkPath));

    CHECK_FALSE(Renamer::rename(symlinkPath, targetPath));
    CHECK(QFileInfo(symlinkPath).isSymLink());
    CHECK(QFile::exists(targetPath));
    CHECK_FALSE(QFile::exists(symlinkPath + ".tmp"));

    REQUIRE(target.open(QIODevice::ReadOnly));
    CHECK(target.readAll() == "target");
}
#endif

TEST_CASE("Renamer does not replace an existing directory", "[renamer][directories]")
{
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());

    const QString sourcePath = tmp.filePath("source");
    const QString destinationPath = tmp.filePath("destination");
    REQUIRE(QDir().mkdir(sourcePath));
    REQUIRE(QDir().mkdir(destinationPath));

    QFile marker(tmp.filePath("destination/keep.txt"));
    REQUIRE(marker.open(QIODevice::WriteOnly));
    REQUIRE(marker.write(QByteArray("keep")) == 4);
    marker.close();

    QDir sourceDir(sourcePath);
    CHECK_FALSE(Renamer::rename(sourceDir, destinationPath));
    CHECK(QDir(sourcePath).exists());
    REQUIRE(marker.open(QIODevice::ReadOnly));
    CHECK(marker.readAll() == "keep");
}
