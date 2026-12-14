#include "test/test_helpers.h"

#include "globals/Manager.h"
#include "renamer/EpisodeRenamer.h"
#include "renamer/RenameResultHandler.h"
#include "settings/Settings.h"

#include <QDir>
#include <QFile>
#include <QSqlQuery>
#include <QTemporaryDir>

namespace {

void writeFile(const QString& path, const QByteArray& contents)
{
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    REQUIRE(file.write(contents) == contents.size());
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    return file.readAll();
}

void checkPaths(const TvShowEpisode& episode, const QStringList& expected)
{
    QStringList actual;
    for (const auto& file : episode.files()) {
        actual << file.toString();
        CHECK(QFile::exists(file.toString()));
    }
    CHECK(actual == expected);

    QSqlQuery query(Manager::instance()->database()->db());
    query.prepare("SELECT file FROM episodeFiles WHERE idEpisode=:id ORDER BY idFile");
    query.bindValue(":id", episode.databaseId().toInt());
    REQUIRE(query.exec());

    QStringList stored;
    while (query.next()) {
        stored << QString::fromUtf8(query.value(0).toByteArray());
    }
    CHECK(stored == expected);
}

class TestRenameResultHandler final : public mediaelch::RenameResultHandler
{
public:
    int addResult(const QString& oldFileName, const QString& newFileName, mediaelch::RenameOperation kind) override
    {
        QString operation;
        switch (kind) {
        case mediaelch::RenameOperation::CreateDir: operation = "Create dir"; break;
        case mediaelch::RenameOperation::Move: operation = "Move"; break;
        case mediaelch::RenameOperation::Rename: operation = "Rename"; break;
        }
        rows.append({operation, oldFileName, newFileName});
        return rows.size() - 1;
    }

    void updateResultStatus(int entry, mediaelch::RenameResult result) override { statuses[entry] = result; }
    void appendMessage(QString text) override { messages.append(text); }

    QVector<QStringList> rows;
    QMap<int, mediaelch::RenameResult> statuses;
    QStringList messages;
};

struct EpisodeFixture
{
    QTemporaryDir library;
    TvShow show{mediaelch::DirectoryPath(library.path())};
    TvShowEpisode episode;
    mediaelch::TvShowPersistence persistence{*Manager::instance()->database()};
    TestRenameResultHandler resultHandler;
    RenamerConfig config;

    EpisodeFixture()
    {
        REQUIRE(library.isValid());
        writeFile(path("original.mkv"), "episode video");

        show.setTitle("Example Show");
        episode.setShow(&show);
        episode.setSeason(SeasonNumber(1));
        episode.setEpisode(EpisodeNumber(2));
        episode.setTitle("Pilot");
        episode.setFiles({mediaelch::FilePath(path("original.mkv"))});
        show.addEpisode(&episode);

        persistence.add(&show, show.dir());
        persistence.add(&episode, show.dir(), show.databaseId());
        REQUIRE(episode.databaseId().isValid());

        config.renameFiles = true;
        config.filePattern = "S<season>E<episode> - <title>.<extension>";
        config.filePatternMulti = "S<season>E<episode> - <title> - Part <partNo>.<extension>";
        config.directoryPattern = "Season <season>";
    }

    QString path(const QString& name) const { return library.filePath(name); }

    Renamer::RenameError rename()
    {
        EpisodeRenamer renamer(config, resultHandler);
        QVector<TvShowEpisode*> renamed;
        return renamer.renameEpisode(episode, renamed);
    }
};

} // namespace

TEST_CASE("Episode renaming preserves files and persistent paths", "[renamer][episode]")
{
    Settings::instance()->loadSettings();
    EpisodeFixture fixture;
    const auto renamedVideo = fixture.path("S01E02 - Pilot.mkv");

    SECTION("preview matches execution")
    {
        writeFile(fixture.path("original.eng.srt"), "subtitle");
        writeFile(fixture.path("original.nfo"), "episode metadata");
        writeFile(fixture.path("original-thumb.jpg"), "thumbnail");
        fixture.config.renameDirectories = true;
        fixture.config.dryRun = true;

        REQUIRE(fixture.rename() == Renamer::RenameError::None);
        const auto preview = fixture.resultHandler.rows;
        REQUIRE(preview.size() == 9);
        CHECK(preview.contains({"Rename", "original.mkv", "S01E02 - Pilot.mkv"}));
        CHECK(preview.contains({"Move", "S01E02 - Pilot.eng.srt", "Season 01"}));

        checkPaths(fixture.episode, {fixture.path("original.mkv")});
        CHECK(readFile(fixture.path("original.eng.srt")) == "subtitle");
        CHECK(readFile(fixture.path("original.nfo")) == "episode metadata");
        CHECK(readFile(fixture.path("original-thumb.jpg")) == "thumbnail");
        CHECK_FALSE(QFile::exists(renamedVideo));
        CHECK_FALSE(QDir(fixture.path("Season 01")).exists());

        fixture.resultHandler.rows.clear();
        fixture.config.dryRun = false;

        REQUIRE(fixture.rename() == Renamer::RenameError::None);
        CHECK(fixture.resultHandler.rows == preview);
        checkPaths(fixture.episode, {fixture.path("Season 01/S01E02 - Pilot.mkv")});
        CHECK(readFile(fixture.path("Season 01/S01E02 - Pilot.mkv")) == "episode video");
    }

    SECTION("destination collision")
    {
        writeFile(renamedVideo, "existing video");
        writeFile(fixture.path("original.eng.srt"), "subtitle");
        writeFile(fixture.path("original.nfo"), "episode metadata");
        writeFile(fixture.path("original-thumb.jpg"), "thumbnail");

        CHECK(fixture.rename() == Renamer::RenameError::Error);

        checkPaths(fixture.episode, {fixture.path("original.mkv")});
        CHECK(readFile(fixture.path("original.mkv")) == "episode video");
        CHECK(readFile(renamedVideo) == "existing video");
        CHECK(readFile(fixture.path("original.eng.srt")) == "subtitle");
        CHECK(readFile(fixture.path("original.nfo")) == "episode metadata");
        CHECK(readFile(fixture.path("original-thumb.jpg")) == "thumbnail");
    }

    SECTION("partial multipart failure")
    {
        writeFile(fixture.path("part2.mkv"), "second part");
        writeFile(fixture.path("S01E02 - Pilot - Part 2.mkv"), "existing video");
        fixture.episode.setFiles(
            {mediaelch::FilePath(fixture.path("original.mkv")), mediaelch::FilePath(fixture.path("part2.mkv"))});
        fixture.persistence.update(&fixture.episode);

        CHECK(fixture.rename() == Renamer::RenameError::Error);

        checkPaths(fixture.episode, {fixture.path("S01E02 - Pilot - Part 1.mkv"), fixture.path("part2.mkv")});
        CHECK_FALSE(QFile::exists(fixture.path("original.mkv")));
        CHECK(readFile(fixture.path("S01E02 - Pilot - Part 1.mkv")) == "episode video");
        CHECK(readFile(fixture.path("part2.mkv")) == "second part");
        CHECK(readFile(fixture.path("S01E02 - Pilot - Part 2.mkv")) == "existing video");
    }

    SECTION("season move collision")
    {
        REQUIRE(QDir(fixture.library.path()).mkdir("Season 01"));
        writeFile(fixture.path("Season 01/original.mkv"), "existing video");
        fixture.config.renameFiles = false;
        fixture.config.renameDirectories = true;

        CHECK(fixture.rename() == Renamer::RenameError::Error);

        checkPaths(fixture.episode, {fixture.path("original.mkv")});
        CHECK(readFile(fixture.path("original.mkv")) == "episode video");
        CHECK(readFile(fixture.path("Season 01/original.mkv")) == "existing video");
    }

    SECTION("sidecars follow season moves")
    {
        writeFile(fixture.path("original.eng.srt"), "English subtitles");
        writeFile(fixture.path("original.deu.forced.srt"), "German subtitles");
        writeFile(fixture.path("original.nfo"), "episode metadata");
        writeFile(fixture.path("original-thumb.jpg"), "thumbnail");
        writeFile(fixture.path("other.eng.srt"), "unrelated subtitles");
        fixture.config.renameDirectories = true;

        REQUIRE(fixture.rename() == Renamer::RenameError::None);

        checkPaths(fixture.episode, {fixture.path("Season 01/S01E02 - Pilot.mkv")});
        CHECK(readFile(fixture.path("Season 01/S01E02 - Pilot.eng.srt")) == "English subtitles");
        CHECK(readFile(fixture.path("Season 01/S01E02 - Pilot.deu.forced.srt")) == "German subtitles");
        CHECK(readFile(fixture.path("Season 01/S01E02 - Pilot.nfo")) == "episode metadata");
        CHECK(readFile(fixture.path("Season 01/S01E02 - Pilot-thumb.jpg")) == "thumbnail");
        CHECK(readFile(fixture.path("other.eng.srt")) == "unrelated subtitles");

        for (const auto* name :
            {"original.mkv", "original.eng.srt", "original.deu.forced.srt", "original.nfo", "original-thumb.jpg"}) {
            CAPTURE(name);
            CHECK_FALSE(QFile::exists(fixture.path(name)));
        }
    }

    SECTION("multi-episode files")
    {
        TvShowEpisode second;
        second.setShow(&fixture.show);
        second.setSeason(SeasonNumber(1));
        second.setEpisode(EpisodeNumber(10));
        second.setTitle("Pilot");
        second.setFiles(fixture.episode.files());
        fixture.show.addEpisode(&second);
        fixture.persistence.add(&second, fixture.show.dir(), fixture.show.databaseId());

        // Deliberately start with episode 10: the filename should still sort episode numbers.
        EpisodeRenamer renamer(fixture.config, fixture.resultHandler);
        QVector<TvShowEpisode*> renamed;

        REQUIRE(renamer.renameEpisode(second, renamed) == Renamer::RenameError::None);

        REQUIRE(renamed.size() == 2);
        CHECK(renamed.contains(&fixture.episode));
        CHECK(renamed.contains(&second));
        const auto expected = fixture.path("S01E02-10 - Pilot.mkv");
        checkPaths(fixture.episode, {expected});
        checkPaths(second, {expected});
        CHECK(readFile(expected) == "episode video");
    }

    SECTION("sidecar collision")
    {
        const auto suffix = GENERATE(".nfo", "-thumb.jpg", ".eng.srt");
        CAPTURE(suffix);
        const auto original = fixture.path(QString("original") + suffix);
        const auto destination = fixture.path(QString("S01E02 - Pilot") + suffix);
        writeFile(original, "original sidecar");
        writeFile(destination, "existing sidecar");

        CHECK(fixture.rename() == Renamer::RenameError::Error);

        checkPaths(fixture.episode, {renamedVideo});
        CHECK(readFile(original) == "original sidecar");
        CHECK(readFile(destination) == "existing sidecar");
    }

    SECTION("season moves without renaming")
    {
        writeFile(fixture.path("original.eng.srt"), "subtitle");
        writeFile(fixture.path("original.nfo"), "episode metadata");
        writeFile(fixture.path("original-thumb.jpg"), "thumbnail");
        fixture.config.renameFiles = false;
        fixture.config.renameDirectories = true;

        REQUIRE(fixture.rename() == Renamer::RenameError::None);

        checkPaths(fixture.episode, {fixture.path("Season 01/original.mkv")});
        CHECK(readFile(fixture.path("Season 01/original.eng.srt")) == "subtitle");
        CHECK(readFile(fixture.path("Season 01/original.nfo")) == "episode metadata");
        CHECK(readFile(fixture.path("Season 01/original-thumb.jpg")) == "thumbnail");
    }

    SECTION("season directory creation failure")
    {
        writeFile(fixture.path("Season 01"), "blocking file");
        fixture.config.renameFiles = false;
        fixture.config.renameDirectories = true;

        CHECK(fixture.rename() == Renamer::RenameError::Error);

        checkPaths(fixture.episode, {fixture.path("original.mkv")});
        CHECK(readFile(fixture.path("original.mkv")) == "episode video");
        CHECK(readFile(fixture.path("Season 01")) == "blocking file");
    }

    SECTION("unchanged filename")
    {
        fixture.config.filePattern = "original.<extension>";

        CHECK(fixture.rename() == Renamer::RenameError::None);

        checkPaths(fixture.episode, {fixture.path("original.mkv")});
        CHECK(readFile(fixture.path("original.mkv")) == "episode video");
        CHECK(fixture.resultHandler.rows.isEmpty());
    }
}
