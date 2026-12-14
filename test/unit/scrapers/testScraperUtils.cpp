#include "test/test_helpers.h"

#include "data/tv_show/TvShow.h"
#include "data/tv_show/TvShowEpisode.h"
#include "scrapers/ScraperUtils.h"
#include "scrapers/tv_show/ShowMerger.h"
#include "scrapers/omdb/OmdbApi.h"
#include "scrapers/tv_show/omdb/OmdbTvSeasonScrapeJob.h"

#include <QSignalSpy>
#include <QTimer>
#include <QUrlQuery>

using namespace mediaelch;

TEST_CASE("OMDb season scraping loads individual episode artwork", "[scrapers][omdb][season]")
{
    class Api : public scraper::OmdbApi
    {
    public:
        bool failEpisode = false;
        int episodeRequests = 0;
        void sendGetRequest(const QUrl& url, ApiCallback callback) override
        {
            const bool episode = QUrlQuery(url).hasQueryItem("Episode") || !QUrlQuery(url).hasQueryItem("Season");
            if (episode) {
                ++episodeRequests;
            }
            QTimer::singleShot(0, this, [this, episode, callback]() {
                if (episode && failEpisode) {
                    callback({}, {ScraperError::Type::NetworkError, "Episode failed", {}});
                } else {
                    const QByteArray json = episode
                                                ? R"({"Title":"Episode","Season":"1","Episode":"1","Poster":"https://example.test/thumb.jpg","Plot":"Episode plot"})"
                                                : R"({"Episodes":[{"Episode":"1","Title":"Summary","imdbID":"tt1234567"}]})";
                    callback(QJsonDocument::fromJson(json), {});
                }
            });
        }
    } api;
    QSet<EpisodeScraperInfo> details{EpisodeScraperInfo::Title, EpisodeScraperInfo::Thumbnail};
    SECTION("failed details do not expose empty thumbnails to the merger")
    {
        api.failEpisode = true;
    }
    SECTION("summary-only requests do not need extra API calls")
    {
        details = {EpisodeScraperInfo::Title};
    }
    SECTION("thumbnail requests load individual episodes")
    {
    }
    scraper::OmdbTvSeasonScrapeJob job(api,
        {scraper::ShowIdentifier("tt7654321"), Locale::English, {SeasonNumber(1)}, SeasonOrder::Aired, details});
    QSignalSpy finished(&job, &scraper::SeasonScrapeJob::loadFinished);
    job.start();
    REQUIRE(finished.wait(5000));
    if (api.failEpisode) {
        CHECK(job.hasError());
        CHECK(job.episodes().isEmpty());
    } else {
        REQUIRE(job.episodes().size() == 1);
        const auto* episode = job.episodes().first();
        if (details.contains(EpisodeScraperInfo::Thumbnail)) {
            CHECK(episode->thumbnail() == QUrl("https://example.test/thumb.jpg"));
            CHECK(api.episodeRequests == 1);
        } else {
            CHECK(api.episodeRequests == 0);
            CHECK(episode->title() == "Summary");
        }
    }
}

TEST_CASE("HTML normalization", "[scrapers]")
{
    SECTION("HTML entities")
    {
        CHECK(removeHtmlEntities("<p>Fish &amp; chips</p>") == "Fish & chips");
        CHECK(removeHtmlEntities("").isEmpty());
    }

    SECTION("Unicode whitespace")
    {
        QString noSpaces;
        removeUnicodeSpaces(noSpaces);
        CHECK(noSpaces.isEmpty());

        QString spaces = QString::fromUtf8("a\u00a0\u200b  b\t\nc");
        removeUnicodeSpaces(spaces);
        CHECK(spaces == "a b c");
    }

    SECTION("HTML normalization")
    {
        CHECK(normalizeFromHtml("<p>first\n\nsecond</p>") == "first second");
    }
}

TEST_CASE("normalizeFromHtml combines HTML and whitespace normalization", "[scrapers]")
{
    CHECK(normalizeFromHtml("<p>A&nbsp; &amp; B</p>") == "A & B");
    CHECK(normalizeFromHtml("").isEmpty());
}

TEST_CASE("Episode merge preserves missing and empty titles", "[scrapers][tv_show]")
{
    TvShow show;
    TvShowEpisode first;
    first.setSeason(SeasonNumber(1));
    first.setEpisode(EpisodeNumber(1));
    first.setTitle("Existing title");
    first.setOverview("Old overview");
    TvShowEpisode second;
    second.setSeason(SeasonNumber(1));
    second.setEpisode(EpisodeNumber(2));
    second.setTitle("Missing episode title");
    show.addEpisode(&first);
    show.addEpisode(&second);

    TvShowEpisode scraped;
    scraped.setOverview("New overview");
    EpisodeMap episodes;
    episodes.insert({SeasonNumber(1), EpisodeNumber(1)}, &scraped);
    const QSet<EpisodeScraperInfo> details{EpisodeScraperInfo::Title, EpisodeScraperInfo::Overview};
    scraper::copyDetailsToShowEpisodes(show, episodes, false, details);
    CHECK(first.title() == "Existing title");
    CHECK(first.overview() == "New overview");
    CHECK(second.title() == "Missing episode title");

    scraped.setTitle("New title");
    scraper::copyDetailsToShowEpisodes(show, episodes, false, details);
    CHECK(first.title() == "New title");

    EpisodeMap merged;
    TvShowEpisode combined;
    combined.setTitle("Retained title");
    merged.insert({SeasonNumber(1), EpisodeNumber(1)}, &combined);
    scraped.setTitle("");
    scraper::copyDetailsToEpisodeMap(merged, episodes, details, nullptr);
    CHECK(combined.title() == "Retained title");
}

TEST_CASE("Clearing show artwork preserves unselected thumbnails", "[scrapers][tv_show]")
{
    TvShow show;
    show.setImage(ImageType::TvShowThumb, QByteArray("thumb"));
    show.setImage(ImageType::TvShowLogos, QByteArray("logo"));

    show.clear({ShowScraperInfo::ExtraArts});
    CHECK(show.image(ImageType::TvShowThumb) == QByteArray("thumb"));
    CHECK(show.image(ImageType::TvShowLogos).isEmpty());

    show.setImage(ImageType::TvShowLogos, QByteArray("logo"));
    show.clear({ShowScraperInfo::Thumb});
    CHECK(show.image(ImageType::TvShowThumb).isEmpty());
    CHECK(show.image(ImageType::TvShowLogos) == QByteArray("logo"));
}
