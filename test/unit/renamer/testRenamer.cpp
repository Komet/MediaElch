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
#include <QTemporaryDir>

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
