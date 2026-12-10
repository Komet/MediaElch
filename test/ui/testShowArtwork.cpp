#include "test/test_helpers.h"

#include "globals/Manager.h"
#include "model/TvShowModel.h"
#include "scrapers/image/FanartTv.h"
#include "scrapers/tv_show/custom/CustomTvScraper.h"
#include "scrapers/tv_show/empty/EmptyTvScraper.h"
#include "scrapers/tv_show/tmdb/TmdbTv.h"
#include "scrapers/tv_show/tmdb/TmdbTvShowSearchJob.h"
#include "ui/small_widgets/ClosableImage.h"
#include "ui/tv_show/TvShowSearchWidget.h"
#include "ui/tv_show/TvShowMultiScrapeDialog.h"
#include "ui/tv_show/TvShowWidgetEpisode.h"
#include "ui/tv_show/search_dialog/TvShowPreviewAdapter.h"
#include "ui/tv_show/TvShowWidgetTvShow.h"

#include <QBuffer>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGroupBox>
#include <QImage>
#include <QLineEdit>
#include <QNetworkProxy>
#include <QProcess>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThreadPool>
#include <QTimer>

namespace {

constexpr const char* worker = "Show artwork in an isolated profile";

void writeFile(const QString& path, const QByteArray& contents)
{
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    REQUIRE(file.write(contents) == contents.size());
}

ELCH_NODISCARD QByteArray readFile(const QString& path)
{
    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    return file.readAll();
}

void configureProfile()
{
    const QString profile = qEnvironmentVariable("MEDIAELCH_UI_PROFILE");
    REQUIRE_FALSE(profile.isEmpty());

    QCoreApplication::setOrganizationName("MediaElch");
    QCoreApplication::setApplicationName("MediaElch Artwork Test");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, profile + "/config");
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, profile + "/system-config");
    REQUIRE_FALSE(QFile::exists(Settings::applicationDir() + "/advancedsettings.xml"));

    Settings* settings = Settings::instance();
    REQUIRE(settings->settings()->fileName().startsWith(profile + '/'));
    REQUIRE(settings->databaseDir().toString().startsWith(profile + '/'));
    settings->loadSettings();
    settings->setAutoLoadStreamDetails(false);
    QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", 1));
}

ELCH_NODISCARD QByteArray artwork(Qt::GlobalColor color)
{
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(color);

    QByteArray bytes;
    QBuffer buffer(&bytes);
    REQUIRE(buffer.open(QIODevice::WriteOnly));
    REQUIRE(image.save(&buffer, "JPG"));
    return bytes;
}

struct ArtworkFixture
{
    QTemporaryDir library;
    TvShow show{mediaelch::DirectoryPath(library.path())};
    TvShowEpisode first;
    TvShowEpisode second;
    MediaCenterInterface* center = Manager::instance()->mediaCenterInterfaceTvShow();
    const QByteArray originalShow = artwork(Qt::red);
    const QByteArray originalFirst = artwork(Qt::green);
    const QByteArray originalSecond = artwork(Qt::blue);
    const QByteArray originalBackdrop = artwork(Qt::yellow);
    const QByteArray replacement = artwork(Qt::magenta);

    ArtworkFixture()
    {
        REQUIRE(library.isValid());
        Settings::instance()->setDataFiles({
            DataFile(DataFileType::TvShowNfo, "tvshow.nfo", 0),
            DataFile(DataFileType::TvShowPoster, "poster.jpg", 0),
            DataFile(DataFileType::TvShowBackdrop, "fanart.jpg", 0),
            DataFile(DataFileType::TvShowSeasonPoster, "season<seasonNumber>-poster.jpg", 0),
        });

        show.setTitle("Artwork Test");
        first.setShow(&show);
        first.setSeason(SeasonNumber(1));
        second.setShow(&show);
        second.setSeason(SeasonNumber(2));
        show.addEpisode(&first);
        show.addEpisode(&second);
        mediaelch::TvShowPersistence persistence{*Manager::instance()->database()};
        persistence.add(&show, show.dir());

        writeFile(path("poster.jpg"), originalShow);
        writeFile(path("season01-poster.jpg"), originalFirst);
        writeFile(path("season02-poster.jpg"), originalSecond);
        writeFile(path("fanart.jpg"), originalBackdrop);
        REQUIRE(show.saveData(center));
    }

    ELCH_NODISCARD QString path(const QString& name) const { return library.filePath(name); }

    void block(const QString& name)
    {
        REQUIRE(QFile::rename(path(name), path(name + ".original")));
        REQUIRE(QDir(library.path()).mkdir(name));
    }

    void unblock(const QString& name)
    {
        REQUIRE(QDir(library.path()).rmdir(name));
        REQUIRE(QFile::rename(path(name + ".original"), path(name)));
    }

    void checkOtherArtwork()
    {
        CHECK(readFile(path("season02-poster.jpg")) == originalSecond);
        CHECK(readFile(path("fanart.jpg")) == originalBackdrop);
    }
};

} // namespace

TEST_CASE("Show and season artwork saves preserve unrelated images and failed edits", "[ui][artwork][tvshow]")
{
    const char* section = GENERATE("save one season poster",
        "failed show scraping does not start image downloads",
        "partial season scraping preserves absent episodes",
        "season artwork cache refreshes before model change notifications",
        "episode artwork status uses cached disk state",
        "cancelled fanart preview releases its jobs",
        "saved short TMDB IDs are searched as IDs",
        "skipped batch entries do not autosave",
        "episode download keeps its target after selection changes",
        "failed artwork downloads restore previews and save action",
        "save show poster",
        "repeat save preserves disk changes",
        "failed artwork write can be retried",
        "failed NFO write continues artwork saves",
        "deletion is not replayed",
        "editor preserves artwork after failed save",
        "replacement cancels pending deletion",
        "replacement removed before saving",
        "failed deletion can be retried",
        "removing artwork after a failed save",
        "image callbacks after clearing are ignored",
        "image replacement keeps the latest request");
    CAPTURE(section);

    QTemporaryDir profile;
    REQUIRE(profile.isValid());

    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert("MEDIAELCH_UI_PROFILE", profile.path());
    environment.insert("XDG_CONFIG_HOME", profile.filePath("config"));
    environment.insert("XDG_CONFIG_DIRS", profile.filePath("system-config"));
    environment.insert("XDG_DATA_HOME", profile.filePath("data"));
    environment.insert("XDG_CACHE_HOME", profile.filePath("cache"));

    QProcess process;
    process.setProcessEnvironment(environment);
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(QCoreApplication::applicationFilePath(), {worker, "--section", section, "--warn", "NoTests"});
    REQUIRE(process.waitForStarted(5000));

    const bool finished = process.waitForFinished(30000);
    if (!finished) {
        process.kill();
        process.waitForFinished();
    }

    INFO(process.readAll().toStdString());
    REQUIRE(finished);
    REQUIRE(process.exitStatus() == QProcess::NormalExit);
    REQUIRE(process.exitCode() == 0);
}

TEST_CASE("Show artwork in an isolated profile", "[.show-artwork-worker]")
{
    configureProfile();
    ArtworkFixture fixture;

    SECTION("failed show scraping does not start image downloads")
    {
        class FailingScraper : public mediaelch::scraper::EmptyTv
        {
        public:
            mediaelch::scraper::ShowScrapeJob* loadShow(mediaelch::scraper::ShowScrapeJob::Config config) override
            {
                class Job : public mediaelch::scraper::EmptyShowScrapeJob
                {
                public:
                    Job(Config config, QObject* parent) : EmptyShowScrapeJob(std::move(config), parent)
                    {
                        setScraperError({mediaelch::ScraperError::Type::NetworkError, "Test failure", {}});
                    }
                };
                return new Job(std::move(config), this);
            }
        } scraper;
        TvShowWidgetTvShow editor;
        editor.setTvShow(&fixture.show);
        Poster oldPoster;
        oldPoster.originalUrl = QUrl("https://example.test/old.jpg");
        fixture.show.setPosters({oldPoster});
        fixture.show.setImage(ImageType::TvShowPoster, fixture.replacement);
        editor.onSetEnabled(false);
        auto* group = editor.findChild<QGroupBox*>("tvShowGroupBox");
        REQUIRE(group != nullptr);
        REQUIRE_FALSE(group->isEnabled());
        QSignalSpy downloads(&editor, &TvShowWidgetTvShow::sigDownloadsStarted);
        QSignalSpy loaded(&fixture.show, &TvShow::sigLoaded);
        QObject::connect(&fixture.show, &TvShow::sigLoaded, &editor,
            [&editor](TvShow* show, QSet<ShowScraperInfo> details, mediaelch::Locale locale, bool success) {
                REQUIRE(QMetaObject::invokeMethod(&editor, "onInfoLoadDone", Qt::DirectConnection,
                    Q_ARG(TvShow*, show), Q_ARG(QSet<ShowScraperInfo>, details),
                    Q_ARG(mediaelch::Locale, locale), Q_ARG(bool, success)));
            });
        fixture.show.scrapeData(&scraper, mediaelch::scraper::ShowIdentifier{}, mediaelch::Locale::English,
            SeasonOrder::Aired, TvShowUpdateType::Show, {ShowScraperInfo::Poster}, {});
        REQUIRE(loaded.wait(5000));
        CHECK(downloads.isEmpty());
        CHECK(fixture.show.image(ImageType::TvShowPoster) == fixture.replacement);
        CHECK(fixture.show.hasChanged());
        CHECK(group->isEnabled());
    }

    SECTION("partial season scraping preserves absent episodes")
    {
        class PartialScraper : public mediaelch::scraper::EmptyTv
        {
        public:
            QUrl thumbnail;
            bool fail = false;
            mediaelch::scraper::SeasonScrapeJob* loadSeasons(mediaelch::scraper::SeasonScrapeJob::Config config) override
            {
                class Job : public mediaelch::scraper::EmptySeasonScrapeJob
                {
                public:
                    Job(Config config, const QUrl& thumbnail, bool fail, QObject* parent) :
                        EmptySeasonScrapeJob(std::move(config), parent)
                    {
                        auto* episode = new TvShowEpisode({}, this);
                        episode->setTitle("Fresh title");
                        episode->setThumbnail(thumbnail);
                        m_episodes.insert({SeasonNumber(1), EpisodeNumber(1)}, episode);
                        if (fail) {
                            setScraperError({mediaelch::ScraperError::Type::NetworkError, "Partial failure", {}});
                        }
                    }
                };
                return new Job(std::move(config), thumbnail, fail, this);
            }
        } scraper;
        const bool fail = GENERATE(false, true);
        scraper.fail = fail;
        const QString freshPath = fixture.path("fresh.jpg");
        writeFile(freshPath, fixture.originalFirst);
        scraper.thumbnail = QUrl::fromLocalFile(freshPath);
        TvShowWidgetTvShow editor;
        editor.setTvShow(&fixture.show);
        Poster stalePoster;
        stalePoster.originalUrl = QUrl::fromLocalFile(freshPath);
        fixture.show.setPosters({stalePoster});
        fixture.show.setImage(ImageType::TvShowPoster, fixture.replacement);
        QSignalSpy downloads(&editor, &TvShowWidgetTvShow::sigDownloadsStarted);
        QSignalSpy finished(&editor, &TvShowWidgetTvShow::sigDownloadsFinished);
        QObject::connect(&fixture.show, &TvShow::sigLoaded, &editor,
            [&editor](TvShow* show, QSet<ShowScraperInfo> details, mediaelch::Locale locale, bool success) {
                REQUIRE(QMetaObject::invokeMethod(&editor, "onInfoLoadDone", Qt::DirectConnection,
                    Q_ARG(TvShow*, show), Q_ARG(QSet<ShowScraperInfo>, details),
                    Q_ARG(mediaelch::Locale, locale), Q_ARG(bool, success)));
            });
        fixture.first.setEpisode(EpisodeNumber(1));
        fixture.first.setTitle("Existing title");
        fixture.first.setOverview("Existing overview");
        fixture.first.setThumbnailImage(fixture.replacement);
        fixture.second.setEpisode(EpisodeNumber(1));
        fixture.second.setTitle("Pending edit");
        fixture.second.setThumbnail(QUrl("https://example.test/stale.jpg"));
        fixture.second.setThumbnailImage(fixture.replacement);
        QSignalSpy loaded(&fixture.show, &TvShow::sigLoaded);
        fixture.show.scrapeData(&scraper, mediaelch::scraper::ShowIdentifier{}, mediaelch::Locale::English,
            SeasonOrder::Aired, TvShowUpdateType::AllEpisodes, {ShowScraperInfo::Poster},
            {EpisodeScraperInfo::Title, EpisodeScraperInfo::Overview, EpisodeScraperInfo::Thumbnail});
        REQUIRE(loaded.wait(5000));
        if (fail) {
            CHECK(downloads.isEmpty());
            CHECK_FALSE(loaded.first().at(3).toBool());
            CHECK(fixture.first.title() == "Existing title");
            CHECK(fixture.first.overview() == "Existing overview");
            CHECK(fixture.first.thumbnailImage() == fixture.replacement);
        } else {
            REQUIRE(downloads.count() == 1);
            if (finished.isEmpty()) {
                REQUIRE(finished.wait(5000));
            }
            CHECK(loaded.first().at(3).toBool());
            CHECK(fixture.first.title() == "Fresh title");
            CHECK(fixture.first.thumbnailImage() == fixture.originalFirst);
            CHECK(fixture.show.scrapedEpisodes().contains(&fixture.first));
        }
        CHECK(fixture.show.image(ImageType::TvShowPoster) == fixture.replacement);
        CHECK_FALSE(fixture.show.scrapedEpisodes().contains(&fixture.second));
        CHECK(fixture.second.title() == "Pending edit");
        CHECK(fixture.second.thumbnailImage() == fixture.replacement);
        CHECK(fixture.second.hasChanged());
    }

    SECTION("season artwork cache refreshes before model change notifications")
    {
        TvShowModel model;
        model.appendShow(&fixture.show);
        const QModelIndex season = model.index(0, 0, model.index(0, 0));
        REQUIRE(QFile::remove(fixture.path("season01-poster.jpg")));
        // The first role query uses the state loaded with the model, not the filesystem.
        CHECK(season.data(TvShowRoles::HasPoster).toBool());
        fixture.show.setChanged(true);
        CHECK(season.data(TvShowRoles::HasPoster).toBool());
        bool observedMissing = false;
        QObject::connect(&model, &QAbstractItemModel::dataChanged, &model,
            [&](const QModelIndex&, const QModelIndex&) {
                observedMissing = !season.data(TvShowRoles::HasPoster).toBool();
            });
        fixture.show.setChanged(false);
        CHECK(observedMissing);
        CHECK_FALSE(season.data(TvShowRoles::HasPoster).toBool());
    }

    SECTION("episode artwork status uses cached disk state")
    {
        Settings::instance()->setDataFiles({
            DataFile(DataFileType::TvShowEpisodeThumb, "<baseFileName>-thumb.jpg", 0),
        });
        const QString video = fixture.path("episode.mkv");
        const QString thumbnail = fixture.path("episode-thumb.jpg");
        writeFile(video, "video");
        writeFile(thumbnail, fixture.originalFirst);
        fixture.first.setFiles({mediaelch::FilePath(video)});
        TvShowModel model;
        model.appendShow(&fixture.show);
        const QModelIndex season = model.index(0, 0, model.index(0, 0));
        const QModelIndex episode = model.index(0, 0, season);
        REQUIRE(QFile::remove(thumbnail));
        CHECK(episode.data(TvShowRoles::HasThumb).toBool());
        fixture.first.setChanged(true);
        CHECK(episode.data(TvShowRoles::HasThumb).toBool());
        fixture.first.setChanged(false);
        CHECK_FALSE(episode.data(TvShowRoles::HasThumb).toBool());
    }

    SECTION("cancelled fanart preview releases its jobs")
    {
        Settings::instance()->setCustomTvScraperShow({{ShowScraperInfo::Poster, mediaelch::scraper::FanartTv::ID}});
        auto* scraper = Manager::instance()->scrapers().tvScraper("custom_tv_scraper");
        REQUIRE(scraper != nullptr);
        auto adapter = mediaelch::TvShowPreviewAdapter::createFor(
            scraper, mediaelch::scraper::ShowIdentifier{}, mediaelch::Locale::English);
        QPointer<mediaelch::worker::Job> preview = adapter->scrapeJob();
        QPointer<mediaelch::scraper::ShowScrapeJob> showJob =
            preview->findChild<mediaelch::scraper::ShowScrapeJob*>();
        REQUIRE(showJob != nullptr);
        preview->start();
        REQUIRE(preview->kill());
        adapter.reset();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        CHECK(preview == nullptr);
        CHECK(showJob == nullptr);
    }

    SECTION("saved short TMDB IDs are searched as IDs")
    {
        Settings::instance()->setCurrentTvShowScraper(mediaelch::scraper::TmdbTv::ID);
        TvShowSearchWidget search;
        search.search("1899", TmdbId(456));
        REQUIRE(QMetaObject::invokeMethod(&search, "startSearch", Qt::DirectConnection));
        auto* scraper = Manager::instance()->scrapers().tvScraper(mediaelch::scraper::TmdbTv::ID);
        REQUIRE(scraper != nullptr);
        auto jobs = scraper->findChildren<mediaelch::scraper::TmdbTvShowSearchJob*>();
        REQUIRE_FALSE(jobs.isEmpty());
        CHECK(jobs.last()->config().query == "id456");

        auto* input = search.findChild<QLineEdit*>("searchString");
        REQUIRE(input != nullptr);
        input->setEnabled(true);
        input->selectAll();
        QTest::keyClicks(input, "1899");
        REQUIRE(QMetaObject::invokeMethod(&search, "startSearch", Qt::DirectConnection));
        jobs = scraper->findChildren<mediaelch::scraper::TmdbTvShowSearchJob*>();
        REQUIRE_FALSE(jobs.isEmpty());
        CHECK(jobs.last()->config().query == "1899");
    }

    SECTION("skipped batch entries do not autosave")
    {
        fixture.show.setImage(ImageType::TvShowPoster, fixture.replacement);
        TvShowMultiScrapeDialog dialog({&fixture.show}, {});
        auto* autoSave = dialog.findChild<QCheckBox*>("chkAutoSave");
        auto* onlyId = dialog.findChild<QCheckBox*>("chkOnlyId");
        REQUIRE(autoSave != nullptr);
        REQUIRE(onlyId != nullptr);
        QTimer::singleShot(0, &dialog, [&]() {
            autoSave->setChecked(true);
            onlyId->setChecked(true);
            REQUIRE(QMetaObject::invokeMethod(&dialog, "onStartScraping", Qt::DirectConnection));
            dialog.accept();
        });
        dialog.exec();
        CHECK(fixture.show.hasChanged());
        CHECK(fixture.show.image(ImageType::TvShowPoster) == fixture.replacement);
        CHECK(readFile(fixture.path("poster.jpg")) == fixture.originalShow);
    }

    SECTION("episode download keeps its target after selection changes")
    {
        const QString path = fixture.path("episode-download.jpg");
        writeFile(path, fixture.originalFirst);
        fixture.first.setThumbnail(QUrl::fromLocalFile(path));
        fixture.second.setThumbnailImage(fixture.replacement);
        TvShowWidgetEpisode editor;
        editor.setEpisode(&fixture.second);
        const QSet<EpisodeScraperInfo> details{EpisodeScraperInfo::Thumbnail};
        REQUIRE(QMetaObject::invokeMethod(&editor, "onLoadDone", Qt::DirectConnection,
            Q_ARG(TvShowEpisode*, &fixture.first), Q_ARG(QSet<EpisodeScraperInfo>, details)));
        QElapsedTimer timer;
        timer.start();
        while (fixture.first.thumbnailImage().isEmpty() && timer.elapsed() < 5000) {
            QTest::qWait(10);
        }
        CHECK(fixture.first.thumbnailImage() == fixture.originalFirst);
        CHECK(fixture.second.thumbnailImage() == fixture.replacement);
    }

    SECTION("failed artwork downloads restore previews and save action")
    {
        const QUrl missing = QUrl::fromLocalFile(fixture.path("missing.jpg"));
        TvShowWidgetTvShow showEditor;
        showEditor.setTvShow(&fixture.show);
        fixture.show.setImage(ImageType::TvShowPoster, fixture.replacement);
        auto* poster = showEditor.findChild<ClosableImage*>("poster");
        REQUIRE(poster != nullptr);
        QSignalSpy save(&showEditor, &TvShowWidgetTvShow::sigSetActionSaveEnabled);
        emit poster->sigImageDropped(ImageType::TvShowPoster, missing);
        QCoreApplication::processEvents();
        CHECK(poster->movie() == nullptr);
        CHECK(poster->image() == fixture.replacement);
        CHECK(fixture.show.image(ImageType::TvShowPoster) == fixture.replacement);
        REQUIRE_FALSE(save.isEmpty());
        CHECK(save.last().at(0).toBool());

        TvShowWidgetEpisode episodeEditor;
        fixture.first.setThumbnailImage(fixture.replacement);
        episodeEditor.setEpisode(&fixture.first);
        auto* thumbnail = episodeEditor.findChild<ClosableImage*>("thumbnail");
        REQUIRE(thumbnail != nullptr);
        emit thumbnail->sigImageDropped(ImageType::TvShowEpisodeThumb, missing);
        QCoreApplication::processEvents();
        CHECK(thumbnail->movie() == nullptr);
        CHECK(thumbnail->image() == fixture.replacement);
        CHECK(fixture.first.thumbnailImage() == fixture.replacement);
    }

    SECTION("image callbacks after clearing are ignored")
    {
        ClosableImage image;
        image.setImageFromPath(mediaelch::FilePath(fixture.path("poster.jpg")));
        REQUIRE(QMetaObject::invokeMethod(&image, "onAsyncImageLoaded", Qt::QueuedConnection));

        image.clear();
        QCoreApplication::sendPostedEvents(&image);

        CHECK(image.movie() == nullptr);
        CHECK(image.image().isEmpty());
        REQUIRE(QThreadPool::globalInstance()->waitForDone(5000));
    }

    SECTION("image replacement keeps the latest request")
    {
        QImage wide(64, 16, QImage::Format_RGB32);
        wide.fill(Qt::red);
        QImage tall(16, 64, QImage::Format_RGB32);
        tall.fill(Qt::blue);
        REQUIRE(wide.save(fixture.path("wide.png")));
        REQUIRE(tall.save(fixture.path("tall.png")));
        ClosableImage image;
        image.setImageFromPath(mediaelch::FilePath(fixture.path("wide.png")));
        REQUIRE(QMetaObject::invokeMethod(&image, "onAsyncImageLoaded", Qt::QueuedConnection));

        image.setImageFromPath(mediaelch::FilePath(fixture.path("tall.png")));
        QCoreApplication::sendPostedEvents(&image);

        CHECK(image.movie() != nullptr);
        QElapsedTimer timer;
        timer.start();
        while (image.movie() != nullptr && timer.elapsed() < 5000) {
            QTest::qWait(10);
        }

        REQUIRE(image.movie() == nullptr);
        CHECK(image.height() > image.width());

        QByteArray bytes;
        QBuffer buffer(&bytes);
        REQUIRE(buffer.open(QIODevice::WriteOnly));
        REQUIRE(wide.save(&buffer, "PNG"));
        image.setImageFromPath(mediaelch::FilePath(fixture.path("tall.png")));

        image.setImage(bytes);
        REQUIRE(QThreadPool::globalInstance()->waitForDone(5000));
        QCoreApplication::processEvents();

        CHECK(image.movie() == nullptr);
        CHECK(image.image() == bytes);
        CHECK(image.height() < image.width());
    }

    SECTION("save one season poster")
    {
        const int season = GENERATE(1, 2);
        const QString target = QString("season%1-poster.jpg").arg(season, 2, 10, QChar('0'));
        const QString other = season == 1 ? "season02-poster.jpg" : "season01-poster.jpg";
        const QByteArray originalOther = readFile(fixture.path(other));
        fixture.show.setSeasonImage(SeasonNumber(season), ImageType::TvShowSeasonPoster, fixture.replacement);

        REQUIRE(fixture.show.saveData(fixture.center));

        CHECK(readFile(fixture.path(target)) == fixture.replacement);
        CHECK(readFile(fixture.path(other)) == originalOther);
        CHECK(readFile(fixture.path("poster.jpg")) == fixture.originalShow);
        CHECK(readFile(fixture.path("fanart.jpg")) == fixture.originalBackdrop);
        CHECK_FALSE(fixture.show.hasChanged());
        CHECK_FALSE(fixture.show.seasonImageHasChanged(SeasonNumber(season), ImageType::TvShowSeasonPoster));
        CHECK(fixture.show.seasonImage(SeasonNumber(season), ImageType::TvShowSeasonPoster).isEmpty());
    }

    SECTION("save show poster")
    {
        fixture.show.setImage(ImageType::TvShowPoster, fixture.replacement);

        REQUIRE(fixture.show.saveData(fixture.center));

        CHECK(readFile(fixture.path("poster.jpg")) == fixture.replacement);
        CHECK(readFile(fixture.path("season01-poster.jpg")) == fixture.originalFirst);
        fixture.checkOtherArtwork();
        CHECK_FALSE(fixture.show.imageHasChanged(ImageType::TvShowPoster));
        CHECK(fixture.show.image(ImageType::TvShowPoster).isEmpty());
    }

    SECTION("repeat save preserves disk changes")
    {
        fixture.show.setSeasonImage(SeasonNumber(1), ImageType::TvShowSeasonPoster, fixture.replacement);
        REQUIRE(fixture.show.saveData(fixture.center));
        writeFile(fixture.path("season01-poster.jpg"), fixture.originalShow);
        fixture.show.setImage(ImageType::TvShowPoster, fixture.replacement);

        REQUIRE(fixture.show.saveData(fixture.center));

        CHECK(readFile(fixture.path("season01-poster.jpg")) == fixture.originalShow);
        CHECK(readFile(fixture.path("poster.jpg")) == fixture.replacement);
        fixture.checkOtherArtwork();
    }

    SECTION("failed artwork write can be retried")
    {
        const bool season = GENERATE(false, true);
        const QString name = season ? "season01-poster.jpg" : "poster.jpg";
        const QByteArray original = readFile(fixture.path(name));
        fixture.block(name);

        if (season) {
            fixture.show.setSeasonImage(SeasonNumber(1), ImageType::TvShowSeasonPoster, fixture.replacement);
        } else {
            fixture.show.setImage(ImageType::TvShowPoster, fixture.replacement);
        }

        CHECK_FALSE(fixture.show.saveData(fixture.center));

        CHECK(fixture.show.hasChanged());
        if (season) {
            CHECK(fixture.show.seasonImageHasChanged(SeasonNumber(1), ImageType::TvShowSeasonPoster));
            CHECK(fixture.show.seasonImage(SeasonNumber(1), ImageType::TvShowSeasonPoster) == fixture.replacement);
        } else {
            CHECK(fixture.show.imageHasChanged(ImageType::TvShowPoster));
            CHECK(fixture.show.image(ImageType::TvShowPoster) == fixture.replacement);
        }
        CHECK(readFile(fixture.path(name + ".original")) == original);
        fixture.checkOtherArtwork();

        fixture.unblock(name);

        REQUIRE(fixture.show.saveData(fixture.center));

        CHECK(readFile(fixture.path(name)) == fixture.replacement);
        CHECK_FALSE(fixture.show.hasChanged());
    }

    SECTION("failed NFO write continues artwork saves")
    {
        fixture.block("tvshow.nfo");
        fixture.show.setImage(ImageType::TvShowPoster, fixture.replacement);
        fixture.show.setSeasonImage(SeasonNumber(1), ImageType::TvShowSeasonPoster, fixture.replacement);

        CHECK_FALSE(fixture.show.saveData(fixture.center));

        CHECK(fixture.show.hasChanged());
        CHECK(fixture.show.image(ImageType::TvShowPoster) == fixture.replacement);
        CHECK(fixture.show.seasonImage(SeasonNumber(1), ImageType::TvShowSeasonPoster) == fixture.replacement);
        CHECK(readFile(fixture.path("poster.jpg")) == fixture.replacement);
        CHECK(readFile(fixture.path("season01-poster.jpg")) == fixture.replacement);
        fixture.checkOtherArtwork();

        fixture.unblock("tvshow.nfo");

        REQUIRE(fixture.show.saveData(fixture.center));

        CHECK(readFile(fixture.path("poster.jpg")) == fixture.replacement);
        CHECK(readFile(fixture.path("season01-poster.jpg")) == fixture.replacement);
    }

    SECTION("deletion is not replayed")
    {
        const bool season = GENERATE(false, true);
        const QString name = season ? "season01-poster.jpg" : "poster.jpg";
        fixture.show.removeImage(season ? ImageType::TvShowSeasonPoster : ImageType::TvShowPoster,
            season ? SeasonNumber(1) : SeasonNumber::NoSeason);

        REQUIRE(fixture.show.saveData(fixture.center));
        CHECK_FALSE(QFile::exists(fixture.path(name)));

        writeFile(fixture.path(name), fixture.replacement);
        fixture.show.setTitle("Updated metadata");

        REQUIRE(fixture.show.saveData(fixture.center));

        CHECK(readFile(fixture.path(name)) == fixture.replacement);
        fixture.checkOtherArtwork();
    }

    SECTION("editor preserves artwork after failed save")
    {
        TvShowWidgetTvShow editor;
        editor.setTvShow(&fixture.show);
        fixture.block("poster.jpg");
        fixture.show.setImage(ImageType::TvShowPoster, fixture.replacement);

        editor.onSaveInformation();

        CHECK(fixture.show.hasChanged());
        CHECK(fixture.show.imageHasChanged(ImageType::TvShowPoster));
        CHECK(fixture.show.image(ImageType::TvShowPoster) == fixture.replacement);
        CHECK(readFile(fixture.path("poster.jpg.original")) == fixture.originalShow);
        fixture.checkOtherArtwork();

        fixture.unblock("poster.jpg");
        editor.onSaveInformation();

        CHECK(readFile(fixture.path("poster.jpg")) == fixture.replacement);
        CHECK_FALSE(fixture.show.hasChanged());
    }

    SECTION("replacement cancels pending deletion")
    {
        const bool season = GENERATE(false, true);
        const QString name = season ? "season01-poster.jpg" : "poster.jpg";
        fixture.show.removeImage(season ? ImageType::TvShowSeasonPoster : ImageType::TvShowPoster,
            season ? SeasonNumber(1) : SeasonNumber::NoSeason);

        if (season) {
            fixture.show.setSeasonImage(SeasonNumber(1), ImageType::TvShowSeasonPoster, fixture.replacement);
        } else {
            fixture.show.setImage(ImageType::TvShowPoster, fixture.replacement);
        }

        REQUIRE(fixture.show.saveData(fixture.center));

        CHECK(readFile(fixture.path(name)) == fixture.replacement);
        fixture.checkOtherArtwork();
    }

    SECTION("replacement removed before saving")
    {
        const bool season = GENERATE(false, true);
        const ImageType type = season ? ImageType::TvShowSeasonPoster : ImageType::TvShowPoster;
        const SeasonNumber number = season ? SeasonNumber(1) : SeasonNumber::NoSeason;
        fixture.show.removeImage(type, number);
        if (season) {
            fixture.show.setSeasonImage(number, type, fixture.replacement);
        } else {
            fixture.show.setImage(type, fixture.replacement);
        }
        fixture.show.removeImage(type, number);
        REQUIRE(fixture.show.saveData(fixture.center));
        CHECK_FALSE(QFile::exists(fixture.path(season ? "season01-poster.jpg" : "poster.jpg")));
        fixture.checkOtherArtwork();
    }

    SECTION("removing artwork after a failed save")
    {
        const bool season = GENERATE(false, true);
        const ImageType type = season ? ImageType::TvShowSeasonPoster : ImageType::TvShowPoster;
        const QString name = season ? "season01-poster.jpg" : "poster.jpg";
        if (season) {
            fixture.show.setSeasonImage(SeasonNumber(1), type, fixture.replacement);
        } else {
            fixture.show.setImage(type, fixture.replacement);
        }
        fixture.block("tvshow.nfo");
        REQUIRE_FALSE(fixture.show.saveData(fixture.center));

        fixture.show.removeImage(type, season ? SeasonNumber(1) : SeasonNumber::NoSeason);
        fixture.unblock("tvshow.nfo");

        REQUIRE(fixture.show.saveData(fixture.center));

        CHECK_FALSE(QFile::exists(fixture.path(name)));
        fixture.checkOtherArtwork();
    }

    SECTION("failed deletion can be retried")
    {
        const bool season = GENERATE(false, true);
        const ImageType type = season ? ImageType::TvShowSeasonPoster : ImageType::TvShowPoster;
        const QString name = season ? "season01-poster.jpg" : "poster.jpg";
        const QByteArray original = readFile(fixture.path(name));
        fixture.block(name);
        fixture.show.removeImage(type, season ? SeasonNumber(1) : SeasonNumber::NoSeason);

        CHECK_FALSE(fixture.show.saveData(fixture.center));

        CHECK(fixture.show.hasChanged());
        CHECK(fixture.show.imagesToRemove().contains(type));
        CHECK(readFile(fixture.path(QString(name) + ".original")) == original);
        fixture.checkOtherArtwork();

        fixture.unblock(name);

        REQUIRE(fixture.show.saveData(fixture.center));
        CHECK_FALSE(QFile::exists(fixture.path(name)));
        CHECK_FALSE(fixture.show.hasChanged());
        CHECK(fixture.show.imagesToRemove().isEmpty());
    }
}
