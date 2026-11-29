#include "test/test_helpers.h"

#include "data/tv_show/TvShow.h"
#include "model/TvShowModel.h"
#include "scrapers/tv_show/empty/EmptyTvScraper.h"

#include <QAbstractItemModelTester>
#include <QSignalSpy>
#include <memory>

namespace {

class TitleTestScraper : public mediaelch::scraper::EmptyTv
{
public:
    QString title;
    QString originalTitle;

    mediaelch::scraper::ShowScrapeJob* loadShow(mediaelch::scraper::ShowScrapeJob::Config config) override
    {
        auto* job = new mediaelch::scraper::EmptyShowScrapeJob(std::move(config), this);
        job->tvShow().setTitle(title);
        job->tvShow().setOriginalTitle(originalTitle);
        job->tvShow().setOverview("New overview");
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
