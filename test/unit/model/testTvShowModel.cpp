#include "test/test_helpers.h"

#include "data/tv_show/TvShow.h"
#include "data/tv_show/TvShowEpisode.h"
#include "model/TvShowModel.h"
#include "scrapers/tv_show/empty/EmptyTvScraper.h"

#include <QAbstractItemModelTester>
#include <QImage>
#include <QSignalSpy>
#include <memory>

namespace {

class TitleTestScraper : public mediaelch::scraper::EmptyTv
{
public:
    QString title;
    QString originalTitle;
    bool fail = false;

    mediaelch::scraper::ShowScrapeJob* loadShow(mediaelch::scraper::ShowScrapeJob::Config config) override
    {
        class Job : public mediaelch::scraper::EmptyShowScrapeJob
        {
        public:
            Job(Config config, bool fail, QObject* parent) : EmptyShowScrapeJob(std::move(config), parent)
            {
                if (fail) {
                    setScraperError({mediaelch::ScraperError::Type::NetworkError, "Test failure", {}});
                }
            }
        };
        auto* job = new Job(std::move(config), fail, this);
        job->tvShow().setTitle(title);
        job->tvShow().setOriginalTitle(originalTitle);
        job->tvShow().setOverview("New overview");
        return job;
    }
};

class EpisodeTestScraper : public mediaelch::scraper::EmptyTv
{
public:
    bool fail = false;
    QString title;

    mediaelch::scraper::EpisodeScrapeJob* loadEpisode(mediaelch::scraper::EpisodeScrapeJob::Config config) override
    {
        class Job : public mediaelch::scraper::EmptyEpisodeScrapeJob
        {
        public:
            Job(Config config, bool failed, QObject* parent) : EmptyEpisodeScrapeJob(std::move(config), parent)
            {
                if (failed) {
                    setScraperError({mediaelch::ScraperError::Type::NetworkError, "Test failure", {}});
                }
            }
        };
        auto* job = new Job(std::move(config), fail, this);
        job->episode().setTitle(title);
        return job;
    }
};

} // namespace

TEST_CASE("TvShowModel", "[model][tv_show]")
{
    SECTION("passes Qt model checker with one item")
    {
        auto model = std::make_unique<TvShowModel>();
        auto show = std::make_unique<TvShow>();
        model->appendShow(show.get());
        auto tester = std::make_unique<QAbstractItemModelTester>(
            model.get(), QAbstractItemModelTester::FailureReportingMode::Fatal);
    }

    SECTION("empty model has zero rows")
    {
        TvShowModel model;
        CHECK(model.rowCount() == 0);
    }

    SECTION("rowCount increases after appending a show")
    {
        TvShowModel model;
        TvShow show;
        model.appendShow(&show);
        CHECK(model.rowCount() == 1);
    }

    SECTION("data() returns valid QVariant for first row")
    {
        TvShowModel model;
        TvShow show;
        model.appendShow(&show);
        const QVariant v = model.data(model.index(0, 0), Qt::DisplayRole);
        CHECK(v.isValid());
    }
}

    TEST_CASE("Failed show scraping preserves metadata and completes loading", "[model][tv_show][scrape_failure]")
    {
        TvShow show;
        show.setTitle("Existing title");
        show.setOverview("Existing overview");
        show.setGenres({"Drama"});
        Rating rating;
        rating.source = "imdb";
        rating.rating = 8.0;
        show.ratings().setOrAddRating(rating);
        show.setChanged(false);
        TitleTestScraper scraper;
        scraper.fail = true;
        QSignalSpy loaded(&show, &TvShow::sigLoaded);
        show.scrapeData(&scraper,
            mediaelch::scraper::ShowIdentifier{},
            mediaelch::Locale::English,
            SeasonOrder::Aired,
            TvShowUpdateType::Show,
            {ShowScraperInfo::Title, ShowScraperInfo::Overview, ShowScraperInfo::Genres, ShowScraperInfo::Rating},
            {});
        REQUIRE(loaded.wait(5000));
        CHECK_FALSE(loaded.first().at(3).toBool());
        CHECK(show.title() == "Existing title");
        CHECK(show.overview() == "Existing overview");
        CHECK(show.genres() == QStringList{"Drama"});
        REQUIRE(show.ratings().size() == 1);
        CHECK(show.ratings().first().rating == 8.0);
        CHECK_FALSE(show.hasChanged());
    }

TEST_CASE("Episode scrape completion preserves failed and empty edits", "[model][tv_show][scrape_failure]")
{
    TvShowEpisode episode;
    episode.setTitle("Original");
    episode.setThumbnail(QUrl("https://example.test/old.jpg"));
    episode.setThumbnailImage("unsaved replacement");
    EpisodeTestScraper scraper;
    QSet<EpisodeScraperInfo> details{EpisodeScraperInfo::Title};
    bool success = true;
    SECTION("failed scraping retains pending thumbnail and reports failure")
    {
        scraper.fail = true;
        success = false;
        details.insert(EpisodeScraperInfo::Thumbnail);
    }
    SECTION("empty title leaves dirty state intact")
    {
    }
    QSignalSpy loaded(&episode, &TvShowEpisode::sigLoaded);
    episode.scrapeData(&scraper,
        mediaelch::Locale::English,
        mediaelch::scraper::ShowIdentifier{},
        SeasonOrder::Aired,
        details);
    REQUIRE(loaded.wait(5000));
    CHECK(loaded.first().at(1).toBool() == success);
    CHECK(episode.hasChanged());
    CHECK(episode.title() == "Original");
    CHECK(episode.thumbnailImage() == "unsaved replacement");
    CHECK(episode.thumbnailImageChanged());
}

    TEST_CASE("Removing replacement episode artwork retains the disk deletion request", "[model][tv_show][artwork]")
    {
        TvShowEpisode episode;
        episode.removeImage(ImageType::TvShowEpisodeThumb);
        episode.setThumbnailImage("replacement");
        CHECK_FALSE(episode.imagesToRemove().contains(ImageType::TvShowEpisodeThumb));
        episode.removeImage(ImageType::TvShowEpisodeThumb);
        CHECK(episode.imagesToRemove().contains(ImageType::TvShowEpisodeThumb));
        CHECK(episode.thumbnailImage().isEmpty());
        CHECK_FALSE(episode.thumbnailImageChanged());
    }

TEST_CASE("Scraping a TV show preserves its title when the scraper returns an empty title", "[model][tv_show]")
{
    TvShow show;
    show.setTitle("Existing title");
    show.setOriginalTitle("Existing original title");
    show.setOverview("Old overview");
    TitleTestScraper scraper;
    QString expectedTitle = "Existing title";
    QString expectedOriginalTitle = "Existing original title";

    SECTION("empty scraper title")
    {
        scraper.originalTitle = "Unused original title";
    }
    SECTION("non-empty scraper title")
    {
        scraper.title = "New title";
        scraper.originalTitle = "New original title";
        expectedTitle = scraper.title;
        expectedOriginalTitle = scraper.originalTitle;
    }

    QSignalSpy loaded(&show, &TvShow::sigLoaded);
    show.scrapeData(&scraper,
        mediaelch::scraper::ShowIdentifier{},
        mediaelch::Locale::English,
        SeasonOrder::Aired,
        TvShowUpdateType::Show,
        {ShowScraperInfo::Title, ShowScraperInfo::Overview},
        {});
    REQUIRE(loaded.wait(5000));
    CHECK(show.title() == expectedTitle);
    CHECK(show.originalTitle() == expectedOriginalTitle);
    CHECK(show.overview() == "New overview");
}

TEST_CASE("TV show artwork status updates for shows, seasons and episodes", "[model][tv_show]")
{
    TvShow show;
    TvShowEpisode episode;
    episode.setSeason(SeasonNumber(1));
    episode.setEpisode(EpisodeNumber(1));
    episode.setShow(&show);
    show.addEpisode(&episode);
    TvShowModel model;
    model.appendShow(&show);
    QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::Fatal);
    QSignalSpy changes(&model, &QAbstractItemModel::dataChanged);

    const QModelIndex showIndex = model.index(0, 0);
    const QModelIndex seasonIndex = model.index(0, 0, showIndex);
    const QModelIndex episodeIndex = model.index(0, 0, seasonIndex);
    show.setImage(ImageType::TvShowPoster, QByteArray("poster"));
    CHECK(showIndex.data(TvShowRoles::HasPoster).toBool());
    REQUIRE_FALSE(changes.isEmpty());
    CHECK(changes.last().at(1).value<QModelIndex>().column() == model.columnCount() - 1);

    show.setSeasonImage(SeasonNumber(1), ImageType::TvShowSeasonPoster, QByteArray("season"));
    CHECK(seasonIndex.data(TvShowRoles::HasPoster).toBool());
    episode.setThumbnailImage(QByteArray("episode"));
    CHECK(episodeIndex.data(TvShowRoles::HasThumb).toBool());
    CHECK(model.index(0, 1, seasonIndex).data(Qt::DecorationRole).isValid() == false);
    CHECK(model.index(0, 4, seasonIndex).data(Qt::DecorationRole).isValid());
}
