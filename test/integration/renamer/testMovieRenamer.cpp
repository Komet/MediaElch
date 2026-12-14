#include "test/test_helpers.h"

#include "data/Subtitle.h"
#include "globals/Manager.h"
#include "renamer/MovieRenamer.h"
#include "renamer/RenameResultHandler.h"
#include "settings/Settings.h"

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

struct MovieFixture
{
    QTemporaryDir library;
    Movie movie;
    TestRenameResultHandler resultHandler;
    RenamerConfig config;

    MovieFixture()
    {
        REQUIRE(library.isValid());
        writeFile(path("part1.mkv"), "first video");
        writeFile(path("part10.mkv"), "second video");

        movie.setTitle("Film");
        movie.setFiles({mediaelch::FilePath(path("part1.mkv")), mediaelch::FilePath(path("part10.mkv"))});
        movie.setInSeparateFolder(true);
        mediaelch::MoviePersistence persistence{*Manager::instance()->database()};
        persistence.addMovie(&movie, mediaelch::DirectoryPath(library.path()));
        REQUIRE(movie.databaseId().isValid());

        config.renameFiles = true;
        config.filePattern = "<title>.<extension>";
        config.filePatternMulti = "<title> CD<partNo>.<extension>";
    }

    QString path(const QString& name) const { return library.filePath(name); }

    Subtitle* track(const QStringList& files, const QString& language, bool forced = false)
    {
        auto* subtitle = new Subtitle(&movie);
        subtitle->setLanguage(language);
        subtitle->setForced(forced);
        subtitle->setFiles(files);
        movie.addSubtitle(subtitle, true);

        for (const auto& file : files) {
            writeFile(path(file), file.toUtf8());
        }
        return subtitle;
    }

    Renamer::RenameError rename()
    {
        MovieRenamer renamer(config, resultHandler);
        return renamer.renameMovie(movie);
    }

    void checkVideoPaths(const QStringList& names)
    {
        QStringList expected;
        for (const auto& name : names) {
            expected << path(name);
            CHECK(QFile::exists(path(name)));
        }
        CHECK(movie.files().toStringList() == expected);

        QSqlQuery query(Manager::instance()->database()->db());
        query.prepare("SELECT file FROM movieFiles WHERE idMovie=:id ORDER BY idFile");
        query.bindValue(":id", movie.databaseId().toInt());
        REQUIRE(query.exec());

        QStringList stored;
        while (query.next()) {
            stored << QString::fromUtf8(query.value(0).toByteArray());
        }
        CHECK(stored == expected);
    }

    void checkSubtitle(Subtitle* subtitle, const QStringList& expected, const QStringList& originals)
    {
        REQUIRE(expected.size() == originals.size());
        CHECK(subtitle->files() == expected);
        for (int i = 0; i < expected.size(); ++i) {
            CHECK(readFile(path(expected[i])) == originals[i].toUtf8());
            if (expected[i] != originals[i]) {
                CHECK_FALSE(QFile::exists(path(originals[i])));
            }
        }
    }
};

} // namespace

TEST_CASE("Movie subtitles remain associated with their video part", "[renamer][movie][subtitle]")
{
    Settings::instance()->loadSettings();
    MovieFixture fixture;

    SECTION("tracked subtitles")
    {
        auto* first = fixture.track({"part1.en.srt"}, "en");
        auto* second = fixture.track({"part10.de.forced.srt"}, "de", true);
        auto* unrelated = fixture.track({"unrelated.fr.srt"}, "fr");

        REQUIRE(fixture.rename() == Renamer::RenameError::None);

        fixture.checkVideoPaths({"Film CD1.mkv", "Film CD2.mkv"});
        fixture.checkSubtitle(first, {"Film CD1.en.srt"}, {"part1.en.srt"});
        fixture.checkSubtitle(second, {"Film CD2.de.forced.srt"}, {"part10.de.forced.srt"});
        fixture.checkSubtitle(unrelated, {"unrelated.fr.srt"}, {"unrelated.fr.srt"});
        CHECK(first->language() == "en");
        CHECK(second->language() == "de");
        CHECK(second->forced());
        CHECK(fixture.movie.subtitles().size() == 3);
    }

    SECTION("dotted video prefixes")
    {
        const bool tracked = GENERATE(false, true);
        writeFile(fixture.path("part1.part2.mkv"), "second video");
        fixture.movie.setFiles(
            {mediaelch::FilePath(fixture.path("part1.mkv")), mediaelch::FilePath(fixture.path("part1.part2.mkv"))});
        Subtitle* second = nullptr;
        if (tracked) {
            second = fixture.track({"part1.part2.en.srt"}, "en");
        } else {
            writeFile(fixture.path("part1.part2.en.srt"), "second subtitles");
        }

        REQUIRE(fixture.rename() == Renamer::RenameError::None);

        CHECK(readFile(fixture.path("Film CD2.en.srt"))
              == (tracked ? QByteArray("part1.part2.en.srt") : QByteArray("second subtitles")));
        CHECK_FALSE(QFile::exists(fixture.path("Film CD1.part2.en.srt")));
        if (second) {
            CHECK(second->files() == QStringList{"Film CD2.en.srt"});
        }
    }

    SECTION("paired subtitle files")
    {
        auto* first = fixture.track({"part1.en.idx", "part1.en.sub"}, "en");
        auto* second = fixture.track({"part10.en.idx", "part10.en.sub"}, "en");

        REQUIRE(fixture.rename() == Renamer::RenameError::None);

        fixture.checkSubtitle(first, {"Film CD1.en.idx", "Film CD1.en.sub"}, {"part1.en.idx", "part1.en.sub"});
        fixture.checkSubtitle(second, {"Film CD2.en.idx", "Film CD2.en.sub"}, {"part10.en.idx", "part10.en.sub"});
        CHECK(fixture.movie.subtitles().size() == 2);
    }

    SECTION("untracked subtitles")
    {
        writeFile(fixture.path("part1.en.srt"), "first subtitles");
        writeFile(fixture.path("part10.de.forced.srt"), "second subtitles");

        REQUIRE(fixture.rename() == Renamer::RenameError::None);

        CHECK(readFile(fixture.path("Film CD1.en.srt")) == "first subtitles");
        CHECK(readFile(fixture.path("Film CD2.de.forced.srt")) == "second subtitles");
        REQUIRE(fixture.movie.subtitles().size() == 2);
        QStringList files;
        for (const auto* subtitle : fixture.movie.subtitles()) {
            files << subtitle->files();
            for (const auto& file : subtitle->files()) {
                CHECK(QFile::exists(fixture.path(file)));
            }
        }
        files.sort();
        CHECK(files == QStringList{"Film CD1.en.srt", "Film CD2.de.forced.srt"});
    }

    SECTION("subtitle destination collision")
    {
        auto* first = fixture.track({"part1.en.srt"}, "en");
        auto* second = fixture.track({"part10.en.srt"}, "en");
        writeFile(fixture.path("Film CD1.en.srt"), "existing subtitles");

        CHECK(fixture.rename() == Renamer::RenameError::Error);

        fixture.checkVideoPaths({"Film CD1.mkv", "Film CD2.mkv"});
        fixture.checkSubtitle(first, {"part1.en.srt"}, {"part1.en.srt"});
        fixture.checkSubtitle(second, {"Film CD2.en.srt"}, {"part10.en.srt"});
        CHECK(readFile(fixture.path("Film CD1.en.srt")) == "existing subtitles");
    }

    SECTION("partial video failure")
    {
        auto* first = fixture.track({"part1.en.srt"}, "en");
        auto* second = fixture.track({"part10.en.srt"}, "en");
        writeFile(fixture.path("Film CD2.mkv"), "existing video");

        CHECK(fixture.rename() == Renamer::RenameError::Error);

        fixture.checkVideoPaths({"Film CD1.mkv", "part10.mkv"});
        fixture.checkSubtitle(first, {"Film CD1.en.srt"}, {"part1.en.srt"});
        fixture.checkSubtitle(second, {"part10.en.srt"}, {"part10.en.srt"});
        CHECK(readFile(fixture.path("Film CD2.mkv")) == "existing video");
    }

    SECTION("preview leaves subtitles unchanged")
    {
        auto* first = fixture.track({"part1.en.srt"}, "en");
        auto* second = fixture.track({"part10.de.forced.srt"}, "de", true);
        fixture.config.dryRun = true;

        REQUIRE(fixture.rename() == Renamer::RenameError::None);

        fixture.checkVideoPaths({"part1.mkv", "part10.mkv"});
        fixture.checkSubtitle(first, {"part1.en.srt"}, {"part1.en.srt"});
        fixture.checkSubtitle(second, {"part10.de.forced.srt"}, {"part10.de.forced.srt"});
        CHECK(fixture.movie.subtitles().size() == 2);
        CHECK_FALSE(QFile::exists(fixture.path("Film CD1.mkv")));
        CHECK_FALSE(QFile::exists(fixture.path("Film CD2.mkv")));
        CHECK_FALSE(QFile::exists(fixture.path("Film CD1.en.srt")));
        CHECK_FALSE(QFile::exists(fixture.path("Film CD2.de.forced.srt")));
    }

    SECTION("paired subtitle partial failure")
    {
        auto* first = fixture.track({"part1.en.idx", "part1.en.sub"}, "en");
        writeFile(fixture.path("Film CD1.en.idx"), "existing index");

        CHECK(fixture.rename() == Renamer::RenameError::Error);

        fixture.checkVideoPaths({"Film CD1.mkv", "Film CD2.mkv"});
        fixture.checkSubtitle(first, {"part1.en.idx", "Film CD1.en.sub"}, {"part1.en.idx", "part1.en.sub"});
        CHECK(readFile(fixture.path("Film CD1.en.idx")) == "existing index");
    }

    SECTION("single-file custom subtitle names")
    {
        fixture.movie.setFiles({mediaelch::FilePath(fixture.path("part1.mkv"))});
        auto* subtitle = fixture.track({"custom-captions.srt"}, "en");

        REQUIRE(fixture.rename() == Renamer::RenameError::None);

        fixture.checkVideoPaths({"Film.mkv"});
        fixture.checkSubtitle(subtitle, {"Film.en.srt"}, {"custom-captions.srt"});
    }

    SECTION("partly matching subtitle pair")
    {
        fixture.movie.setFiles({mediaelch::FilePath(fixture.path("part1.mkv"))});
        auto* subtitle = fixture.track({"Film.en.idx", "custom-captions.sub"}, "en");

        REQUIRE(fixture.rename() == Renamer::RenameError::None);

        fixture.checkVideoPaths({"Film.mkv"});
        fixture.checkSubtitle(subtitle, {"Film.en.idx", "Film.en.sub"}, {"Film.en.idx", "custom-captions.sub"});
    }
}
