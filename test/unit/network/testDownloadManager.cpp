#include "test/test_helpers.h"

#include "data/concert/Concert.h"
#include "data/movie/Movie.h"
#include "data/music/Album.h"
#include "data/music/Artist.h"
#include "data/tv_show/TvShow.h"
#include "data/tv_show/TvShowEpisode.h"
#include "network/DownloadManager.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>

TEST_CASE("Local download batches emit completion once per media item", "[network][downloads]")
{
    const bool fileUrl = GENERATE(false, true);
    const int mediaType = GENERATE(0, 1, 2, 3, 4);
    CAPTURE(fileUrl, mediaType);

    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString path = directory.filePath("image with spaces.jpg");
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    REQUIRE(file.write("image bytes") == 11);
    file.close();

    Movie movie;
    TvShow show;
    Concert concert;
    Artist artist;
    Album album;
    DownloadManagerElement download;
    download.url = fileUrl ? QUrl::fromLocalFile(path) : QUrl("//" + path);
    switch (mediaType) {
    case 0: download.movie = &movie; break;
    case 1: download.show = &show; break;
    case 2: download.concert = &concert; break;
    case 3: download.artist = &artist; break;
    case 4: download.album = &album; break;
    }

    DownloadManager manager;
    QSignalSpy elements(&manager, &DownloadManager::sigElemDownloaded);
    QSignalSpy images(&manager, &DownloadManager::sigDownloadFinished);
    QSignalSpy finished(&manager, &DownloadManager::allDownloadsFinished);
    QSignalSpy movies(&manager, &DownloadManager::allMovieDownloadsFinished);
    QSignalSpy shows(&manager, &DownloadManager::allTvShowDownloadsFinished);
    QSignalSpy concerts(&manager, &DownloadManager::allConcertDownloadsFinished);
    QSignalSpy artists(&manager, &DownloadManager::allArtistDownloadsFinished);
    QSignalSpy albums(&manager, &DownloadManager::allAlbumDownloadsFinished);
    QStringList events;
    QObject::connect(&manager, &DownloadManager::sigElemDownloaded, &manager, [&events]() { events << "element"; });
    QObject::connect(&manager, &DownloadManager::allDownloadsFinished, &manager, [&events]() { events << "all"; });

    manager.setDownloads({download, download});

    CHECK(elements.size() == 2);
    REQUIRE(images.size() == 2);
    CHECK(images.at(0).at(0).value<DownloadManagerElement>().data == "image bytes");
    CHECK(images.at(1).at(0).value<DownloadManagerElement>().data == "image bytes");
    CHECK(finished.size() == 1);
    CHECK(movies.size() == (mediaType == 0 ? 1 : 0));
    CHECK(shows.size() == (mediaType == 1 ? 1 : 0));
    CHECK(concerts.size() == (mediaType == 2 ? 1 : 0));
    CHECK(artists.size() == (mediaType == 3 ? 1 : 0));
    CHECK(albums.size() == (mediaType == 4 ? 1 : 0));
    CHECK(events == QStringList{"element", "element", "all"});
    CHECK_FALSE(manager.isDownloading());
}

TEST_CASE("Missing local actor images still complete their batch", "[network][downloads]")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    Actor actor;
    actor.image = "old image";
    DownloadManagerElement download;
    download.url = QUrl::fromLocalFile(directory.filePath("missing.jpg"));
    download.imageType = ImageType::Actor;
    download.actor = &actor;
    download.data = "stale download";

    DownloadManager manager;
    QSignalSpy elements(&manager, &DownloadManager::sigElemDownloaded);
    QSignalSpy images(&manager, &DownloadManager::sigDownloadFinished);
    QSignalSpy finished(&manager, &DownloadManager::allDownloadsFinished);

    manager.setDownloads({download});

    CHECK(actor.image.isEmpty());
    CHECK(elements.size() == 1);
    CHECK(images.isEmpty());
    CHECK(finished.size() == 1);
    CHECK_FALSE(manager.isDownloading());
}

TEST_CASE("Mixed downloads wait for the pending network reply before completing", "[network][downloads]")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString path = directory.filePath("image.jpg");
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    REQUIRE(file.write("local") == 5);
    file.close();

    Movie movie;
    DownloadManagerElement remote;
    remote.movie = &movie;
    // QNetworkAccessManager handles data URLs asynchronously without network access.
    remote.url = QUrl("data:text/plain,remote");
    DownloadManagerElement local;
    local.movie = &movie;
    local.url = QUrl::fromLocalFile(path);
    DownloadManager manager;
    QSignalSpy elements(&manager, &DownloadManager::sigElemDownloaded);
    QSignalSpy movies(&manager, &DownloadManager::allMovieDownloadsFinished);
    QSignalSpy finished(&manager, &DownloadManager::allDownloadsFinished);

    manager.setDownloads({remote, local});

    CHECK(elements.size() == 1);
    CHECK(movies.isEmpty());
    CHECK(finished.isEmpty());
    CHECK(manager.isDownloading());

    REQUIRE(finished.wait(5000));

    CHECK(elements.size() == 2);
    CHECK(elements.at(0).at(0).value<DownloadManagerElement>().data == "local");
    CHECK(elements.at(1).at(0).value<DownloadManagerElement>().data == "remote");
    CHECK(movies.size() == 1);
    CHECK(finished.size() == 1);
    CHECK_FALSE(manager.isDownloading());
}

TEST_CASE("Local episode thumbnails complete after storing their bytes", "[network][downloads]")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString path = directory.filePath("thumb.jpg");
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    REQUIRE(file.write("thumbnail") == 9);
    file.close();

    TvShow show;
    TvShowEpisode episode;
    episode.setShow(&show);
    DownloadManagerElement download;
    download.url = QUrl::fromLocalFile(path);
    download.imageType = ImageType::TvShowEpisodeThumb;
    download.episode = &episode;
    download.show = &show;
    DownloadManager manager;
    QSignalSpy images(&manager, &DownloadManager::sigDownloadFinished);
    QSignalSpy elements(&manager, &DownloadManager::sigElemDownloaded);
    QSignalSpy shows(&manager, &DownloadManager::allTvShowDownloadsFinished);
    QByteArray storedAtCompletion;
    QObject::connect(&manager, &DownloadManager::allTvShowDownloadsFinished, &manager, [&]() {
        storedAtCompletion = episode.thumbnailImage();
    });

    manager.setDownloads({download});

    CHECK(storedAtCompletion == "thumbnail");
    CHECK(images.isEmpty());
    CHECK(elements.size() == 1);
    CHECK(shows.size() == 1);
}

TEST_CASE("Large local download batches complete without recursive queue processing", "[network][downloads]")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString path = directory.filePath("image.jpg");
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    REQUIRE(file.write("local") == 5);
    file.close();

    Movie movie;
    DownloadManagerElement download;
    download.movie = &movie;
    download.url = QUrl::fromLocalFile(path);
    constexpr int batchSize = 2000;
    QVector<DownloadManagerElement> batch(batchSize, download);
    DownloadManager manager;
    int completed = 0;
    QObject::connect(&manager, &DownloadManager::sigElemDownloaded, &manager, [&]() { ++completed; });
    QSignalSpy movies(&manager, &DownloadManager::allMovieDownloadsFinished);
    QSignalSpy finished(&manager, &DownloadManager::allDownloadsFinished);

    manager.setDownloads(batch);

    CHECK(completed == batchSize);
    CHECK(movies.size() == 1);
    CHECK(finished.size() == 1);
    CHECK_FALSE(manager.isDownloading());
}
