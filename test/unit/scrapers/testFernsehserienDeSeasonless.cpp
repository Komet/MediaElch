#include "test/test_helpers.h"

#include "data/tv_show/TvShowEpisode.h"
#include "scrapers/tv_show/fernsehserien_de/FernsehserienDe.h"
#include "test/helpers/scraper_helpers.h"

using namespace mediaelch;
using namespace mediaelch::scraper;

TEST_CASE("FernsehserienDe handles episodes without a season number", "[scraper][fernsehserien]")
{
    FernsehserienDeApi api;
    const ShowIdentifier show("example");
    const QString firstId = "example/folgen/01-first-123";
    const QString secondId = "example/folgen/02-second-456";
    auto& cache = api.network().cache();
    cache.addElement(QNetworkRequest(api.episodeUrl(firstId)), R"(<span itemprop="name">First</span>)");
    cache.addElement(QNetworkRequest(api.episodeUrl(secondId)), R"(<span itemprop="name">Second</span>)");
    const QString first = R"(<a data-event-category="liste-episoden" href="/example/folgen/01-first-123" title="First">)";
    const QString second = R"(<a data-event-category="liste-episoden" href="/example/folgen/02-second-456" title="Second">)";
    const auto setGuide = [&](const QString& html) {
        cache.addElement(QNetworkRequest(api.seasonsOverviewUrl(show)), html);
    };

    SECTION("Season one loads unnumbered episodes")
    {
        setGuide(first + second);
        SeasonScrapeJob::Config config{show, Locale("de-DE"), {SeasonNumber(1)}, SeasonOrder::Aired,
            {EpisodeScraperInfo::Title}};
        FernsehserienDeSeasonScrapeJob job(api, config);
        test::scrapeSeasonSync(&job);
        REQUIRE(job.episodes().size() == 2);
        REQUIRE(job.episodes().contains(qMakePair(SeasonNumber(1), EpisodeNumber(1))));
        CHECK(job.episodes().value(qMakePair(SeasonNumber(1), EpisodeNumber(1)))->title() == "First");
    }

    SECTION("Episode one loads from a seasonless guide")
    {
        setGuide(first + second);
        EpisodeIdentifier id("example", SeasonNumber(1), EpisodeNumber(1), SeasonOrder::Aired);
        FernsehserienDeEpisodeScrapeJob job(api, {id, Locale("de-DE"), {EpisodeScraperInfo::Title}});
        test::scrapeEpisodeSync(&job);
        CHECK(job.episode().title() == "First");
    }

    SECTION("Ambiguous unnumbered episodes are rejected")
    {
        setGuide(first + R"(<a data-event-category="liste-episoden" href="/example/folgen/01-other-789" title="Other">)");
        EpisodeIdentifier id("example", SeasonNumber(1), EpisodeNumber(1), SeasonOrder::Aired);
        FernsehserienDeEpisodeScrapeJob job(api, {id, Locale("de-DE"), {EpisodeScraperInfo::Title}});
        test::scrapeEpisodeSync(&job, true);
        CHECK(job.hasError());
    }

    SECTION("Season fallback skips duplicate or missing episode numbers")
    {
        const QString invalidEntry = GENERATE(
            QString(R"(<a data-event-category="liste-episoden" href="/example/folgen/01-other-789" title="Other">)"),
            QString(R"(<a data-event-category="liste-episoden" href="/example/folgen/no-number-789" title="Other">)"));
        setGuide(first + second + invalidEntry);
        SeasonScrapeJob::Config config{show, Locale("de-DE"), {SeasonNumber(1)}, SeasonOrder::Aired,
            {EpisodeScraperInfo::Title}};
        FernsehserienDeSeasonScrapeJob job(api, config);
        test::scrapeSeasonSync(&job);
        CHECK_FALSE(job.hasError());
        REQUIRE(job.episodes().contains(qMakePair(SeasonNumber(1), EpisodeNumber(2))));
        CHECK(job.episodes().value(qMakePair(SeasonNumber(1), EpisodeNumber(2)))->title() == "Second");
        if (invalidEntry.contains("01-other")) {
            CHECK(job.episodes().size() == 1);
            CHECK_FALSE(job.episodes().contains(qMakePair(SeasonNumber(1), EpisodeNumber(1))));
        } else {
            CHECK(job.episodes().size() == 2);
            CHECK(job.episodes().contains(qMakePair(SeasonNumber(1), EpisodeNumber(1))));
        }
    }

    SECTION("An episode without a number cannot be mapped to season one")
    {
        setGuide(R"(<a data-event-category="liste-episoden" href="/example/folgen/no-number-789" title="Other">)");
        EpisodeIdentifier id("example", SeasonNumber(1), EpisodeNumber::NoEpisode, SeasonOrder::Aired);
        FernsehserienDeEpisodeScrapeJob job(api, {id, Locale("de-DE"), {EpisodeScraperInfo::Title}});
        test::scrapeEpisodeSync(&job, true);
        CHECK(job.hasError());
    }

    SECTION("An unnumbered special is not relabeled in a mixed guide")
    {
        const QString numberedId = "example/folgen/1x01-numbered-999";
        cache.addElement(QNetworkRequest(api.episodeUrl(numberedId)), R"(<span itemprop="name">Numbered</span>)");
        setGuide(first + R"(<a data-event-category="liste-episoden" href="/example/folgen/1x01-numbered-999" title="Numbered">)");
        SeasonScrapeJob::Config config{show, Locale("de-DE"), {SeasonNumber::NoSeason, SeasonNumber(1)},
            SeasonOrder::Aired, {EpisodeScraperInfo::Title}};
        FernsehserienDeSeasonScrapeJob job(api, config);
        test::scrapeSeasonSync(&job);
        CHECK(job.episodes().contains(qMakePair(SeasonNumber::NoSeason, EpisodeNumber(1))));
        REQUIRE(job.episodes().contains(qMakePair(SeasonNumber(1), EpisodeNumber(1))));
        CHECK(job.episodes().value(qMakePair(SeasonNumber(1), EpisodeNumber(1)))->title() == "Numbered");
    }
}
