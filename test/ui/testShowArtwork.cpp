#include "test/test_helpers.h"

#include "globals/Manager.h"
#include "ui/small_widgets/ClosableImage.h"
#include "ui/tv_show/TvShowWidgetTvShow.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QNetworkProxy>
#include <QProcess>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QThreadPool>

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
