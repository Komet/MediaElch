#include "test/test_helpers.h"

#include "database/Database.h"
#include "data/tv_show/TvShow.h"
#include "data/tv_show/TvShowEpisode.h"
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

TEST_CASE("Episode saves only clear dirty state after all files are persisted", "[tvshow][episode][persistence]")
{
    QTemporaryDir library;
    REQUIRE(library.isValid());
    ArtworkSettings settings;
    settings.setDataFiles({DataFile(DataFileType::TvShowEpisodeNfo, "<baseFileName>.nfo", 0),
        DataFile(DataFileType::TvShowEpisodeThumb, "<baseFileName>-thumb.jpg", 0)});
    mediaelch::KodiXmlSettings kodiSettings{settings};
    kodiSettings.init();
    Database database{QStringLiteral(":memory:")};
    mediaelch::MoviePersistence movies{database};
    mediaelch::TvShowPersistence shows{database};
    mediaelch::ConcertPersistence concerts{database};
    mediaelch::MusicPersistence music{database};
    MovieModel model;
    KodiXml center{kodiSettings, {movies, shows, concerts, music}, model};
    const QString video = library.filePath("episodes.mkv");
    writeFile(video, "video");
    TvShow show;
    TvShowEpisode episode;
    TvShowEpisode sibling;
    for (auto* item : {&episode, &sibling}) {
        item->setShow(&show);
        item->setFiles({mediaelch::FilePath(video)});
        item->setSeason(SeasonNumber(1));
        show.addEpisode(item);
        item->setNfoContent("old nfo");
        item->setSyncNeeded(false);
    }
    episode.setEpisode(EpisodeNumber(1));
    sibling.setEpisode(EpisodeNumber(2));
    shows.add(&show, mediaelch::DirectoryPath(library.path()));
    episode.setThumbnailImage(artwork());
    bool shouldSave = false;
    bool siblingArtwork = false;
    SECTION("unwritable NFO keeps both episodes dirty")
    {
        REQUIRE(QDir(library.path()).mkdir("episodes.nfo"));
    }
    SECTION("unwritable thumbnail keeps both episodes dirty")
    {
        REQUIRE(QDir(library.path()).mkdir("episodes-thumb.jpg"));
    }
    SECTION("successful save resets thumbnail flags before notifying observers")
    {
        shouldSave = true;
    }
    SECTION("sibling artwork is not marked clean without saving it")
    {
        shouldSave = true;
        siblingArtwork = true;
        sibling.setThumbnailImage(artwork());
    }
    SECTION("sibling actor artwork is not marked clean without saving it")
    {
        shouldSave = true;
        siblingArtwork = true;
        Actor actor;
        actor.name = "Sibling Actor";
        actor.image = artwork();
        sibling.addActor(actor);
    }
    episode.setChanged(true);
    sibling.setChanged(true);
    bool staleThumbnailFlag = false;
    QObject::connect(&episode, &TvShowEpisode::sigChanged, &episode, [&]() {
        if (!episode.hasChanged() && episode.thumbnailImageChanged()) {
            staleThumbnailFlag = true;
        }
    });
    CHECK(center.saveTvShowEpisode(&episode) == shouldSave);
    CHECK(episode.hasChanged() == !shouldSave);
    CHECK(sibling.hasChanged() == (!shouldSave || siblingArtwork));
    CHECK(episode.syncNeeded() == shouldSave);
    CHECK(sibling.syncNeeded() == shouldSave);
    CHECK_FALSE(staleThumbnailFlag);
    if (!shouldSave) {
        CHECK(episode.nfoContent() == "old nfo");
        CHECK(sibling.nfoContent() == "old nfo");
        CHECK(episode.thumbnailImageChanged());
        CHECK_FALSE(episode.thumbnailImage().isEmpty());
    }
    if (shouldSave && siblingArtwork && sibling.actors().hasActors()) {
        CHECK(sibling.saveData(&center));
        QFile actorImage(library.filePath(".actors/Sibling_Actor.jpg"));
        REQUIRE(actorImage.open(QIODevice::ReadOnly));
        CHECK(actorImage.readAll() == artwork());
    }
}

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
