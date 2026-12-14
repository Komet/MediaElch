#include "test/test_helpers.h"

#include "data/movie/MovieController.h"
#include "database/Database.h"
#include "media_center/KodiXml.h"
#include "model/MovieModel.h"
#include "settings/Settings.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QTemporaryDir>

namespace {

class ArtworkSettings : public Settings
{
public:
    ArtworkSettings() : Settings(nullptr) {}
};

void writeFile(const QString& path, const QByteArray& contents)
{
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    REQUIRE(file.write(contents) == contents.size());
}

ELCH_NODISCARD QByteArray artwork()
{
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::red);

    QByteArray bytes;
    QBuffer buffer(&bytes);
    REQUIRE(buffer.open(QIODevice::WriteOnly));
    REQUIRE(image.save(&buffer, "JPG"));
    return bytes;
}

} // namespace

TEST_CASE("Movie saves cache artwork files that exist on disk", "[movie][artwork][persistence]")
{
    QTemporaryDir library;
    REQUIRE(library.isValid());

    ArtworkSettings settings;
    settings.setDataFiles({DataFile(DataFileType::MovieNfo, "movie.nfo", 0),
        DataFile(DataFileType::MoviePoster, "poster.jpg", 0),
        DataFile(DataFileType::MovieBackdrop, "fanart.jpg", 0)});
    mediaelch::KodiXmlSettings kodiSettings{settings};
    kodiSettings.init();

    Database database{QStringLiteral(":memory:")};
    mediaelch::MoviePersistence movies{database};
    mediaelch::TvShowPersistence shows{database};
    mediaelch::ConcertPersistence concerts{database};
    mediaelch::MusicPersistence music{database};
    MovieModel model;
    KodiXml center{kodiSettings, {movies, shows, concerts, music}, model};

    const mediaelch::DirectoryPath directory(library.path());
    const QString video = library.filePath("movie.mkv");
    const QString poster = library.filePath("poster.jpg");
    const QString backdrop = library.filePath("fanart.jpg");
    const QByteArray image = artwork();
    writeFile(video, "video");
    writeFile(backdrop, image);

    Movie movie{QStringList{video}};
    movie.setInSeparateFolder(true);
    movie.setTitle("Artwork cache test");
    movies.addMovie(&movie, directory);

    bool expectPoster = false;
    bool expectExtraFanarts = false;

    SECTION("Saving a new poster refreshes its cached flag")
    {
        movie.images().setImage(ImageType::MoviePoster, image);
        movie.images().setHasImage(ImageType::MoviePoster, false);
        expectPoster = true;
    }

    SECTION("Removing an existing poster clears its cached flag")
    {
        writeFile(poster, image);
        movie.images().setHasImage(ImageType::MoviePoster, true);
        movies.update(&movie);

        movie.images().removeImage(ImageType::MoviePoster);
    }

    SECTION("A failed artwork write does not cache a missing poster as present")
    {
        REQUIRE(QDir(library.path()).mkdir("poster.jpg"));

        movie.images().setImage(ImageType::MoviePoster, image);
    }

    SECTION("Adding extra fanart sets its cached flag")
    {
        movie.images().addExtraFanart(image);
        expectExtraFanarts = true;
    }

    SECTION("Removing the last extra fanart clears its cached flag")
    {
        REQUIRE(QDir(library.path()).mkdir("extrafanart"));
        const QString extraFanart = library.filePath("extrafanart/fanart1.jpg");
        writeFile(extraFanart, image);
        movie.images().setHasExtraFanarts(true);
        movies.update(&movie);

        movie.images().removeExtraFanart(extraFanart);
    }

    REQUIRE(center.saveMovie(&movie));

    CHECK(QFileInfo(poster).isFile() == expectPoster);
    CHECK(QFileInfo(backdrop).isFile());
    CHECK(center.extraFanartNames(&movie).isEmpty() == !expectExtraFanarts);
    CHECK(movie.hasImage(ImageType::MoviePoster) == expectPoster);
    CHECK(movie.hasImage(ImageType::MovieBackdrop));
    CHECK(movie.images().hasExtraFanarts() == expectExtraFanarts);

    QObject owner;
    const auto reloaded = movies.moviesInDirectory(directory, &owner);
    REQUIRE(reloaded.size() == 1);

    CHECK(reloaded.first()->hasImage(ImageType::MoviePoster) == expectPoster);
    CHECK(reloaded.first()->hasImage(ImageType::MovieBackdrop));
    CHECK_FALSE(reloaded.first()->hasImage(ImageType::MovieLogo));
    CHECK(reloaded.first()->images().hasExtraFanarts() == expectExtraFanarts);
}

TEST_CASE("Movie save reports failure if any configured NFO cannot be written", "[movie][persistence]")
{
    QTemporaryDir library;
    REQUIRE(library.isValid());
    const QString video = library.filePath("movie.mkv");
    writeFile(video, "video");

    ArtworkSettings settings;
    bool expectSuccess = false;
    SECTION("The first NFO target fails")
    {
        REQUIRE(QDir(library.path()).mkdir("blocked.nfo"));
        settings.setDataFiles({DataFile(DataFileType::MovieNfo, "blocked.nfo", 0),
            DataFile(DataFileType::MovieNfo, "valid.nfo", 1)});
    }
    SECTION("The last NFO target fails")
    {
        REQUIRE(QDir(library.path()).mkdir("blocked.nfo"));
        settings.setDataFiles({DataFile(DataFileType::MovieNfo, "valid.nfo", 0),
            DataFile(DataFileType::MovieNfo, "blocked.nfo", 1)});
    }
    SECTION("All NFO targets succeed")
    {
        settings.setDataFiles({DataFile(DataFileType::MovieNfo, "valid.nfo", 0),
            DataFile(DataFileType::MovieNfo, "other.nfo", 1)});
        expectSuccess = true;
    }

    mediaelch::KodiXmlSettings kodiSettings{settings};
    kodiSettings.init();
    Database database{QStringLiteral(":memory:")};
    mediaelch::MoviePersistence movies{database};
    mediaelch::TvShowPersistence shows{database};
    mediaelch::ConcertPersistence concerts{database};
    mediaelch::MusicPersistence music{database};
    MovieModel model;
    KodiXml center{kodiSettings, {movies, shows, concerts, music}, model};

    Movie movie{QStringList{video}};
    movie.setTitle("Edited title");
    movies.addMovie(&movie, mediaelch::DirectoryPath(library.path()));
    movie.setNfoContent("previous NFO");
    movie.setChanged(true);
    CHECK(movie.controller()->saveData(&center) == expectSuccess);
    CHECK(QFileInfo(library.filePath("valid.nfo")).isFile());
    CHECK(movie.hasChanged() == !expectSuccess);
    if (expectSuccess) {
        CHECK(movie.nfoContent().contains("Edited title"));
        CHECK(QFileInfo(library.filePath("other.nfo")).isFile());
    } else {
        CHECK(movie.nfoContent() == "previous NFO");
    }
}
