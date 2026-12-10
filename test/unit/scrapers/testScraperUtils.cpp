#include "test/test_helpers.h"

#include "data/tv_show/TvShow.h"
#include "data/tv_show/TvShowEpisode.h"
#include "scrapers/ScraperUtils.h"
#include "scrapers/tv_show/ShowMerger.h"
#include "scrapers/tv_show/empty/EmptyTvScraper.h"
#include "scrapers/omdb/OmdbApi.h"
#include "scrapers/tv_show/omdb/OmdbTvSeasonScrapeJob.h"
#include "ui/small_widgets/MyCheckBox.h"
#include "ui/tv_show/TvShowCommonWidgets.h"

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

TEST_CASE("Fanart.tv show artwork follows independent selections", "[scrapers][tv_show]")
{
    using Info = ShowScraperInfo;
    using Type = ImageType;
    CHECK(TvShowCommonWidgets::fanartImageTypes({}).isEmpty());
    CHECK((TvShowCommonWidgets::fanartImageTypes({Info::ExtraArts})
           == QSet<Type>{Type::TvShowClearArt, Type::TvShowLogos, Type::TvShowCharacterArt}));
    CHECK(TvShowCommonWidgets::fanartImageTypes({Info::Thumb}) == QSet<Type>{Type::TvShowThumb});
    CHECK(TvShowCommonWidgets::fanartImageTypes({Info::SeasonThumb}) == QSet<Type>{Type::TvShowSeasonThumb});
    CHECK(TvShowCommonWidgets::fanartImageTypes({Info::Banner}) == QSet<Type>{Type::TvShowBanner});
    CHECK(TvShowCommonWidgets::fanartImageTypes({Info::Poster}) == QSet<Type>{Type::TvShowPoster});
    CHECK(TvShowCommonWidgets::fanartImageTypes({Info::SeasonPoster}) == QSet<Type>{Type::TvShowSeasonPoster});
    CHECK((TvShowCommonWidgets::fanartImageTypes({Info::Thumb, Info::SeasonThumb})
           == QSet<Type>{Type::TvShowThumb, Type::TvShowSeasonThumb}));
}

TEST_CASE("Fanart poster selection honors priority and season", "[scrapers][tv_show]")
{
    Poster tmdb;
    tmdb.originalUrl = QUrl("https://example.com/tmdb.jpg");
    Poster fanart;
    fanart.originalUrl = QUrl("https://example.com/fanart.jpg");
    fanart.season = SeasonNumber(2);
    CHECK(TvShowCommonWidgets::preferredImage({tmdb}, {fanart}, true) == fanart.originalUrl);
    CHECK(TvShowCommonWidgets::preferredImage({tmdb}, {fanart}, false) == tmdb.originalUrl);
    CHECK(TvShowCommonWidgets::preferredImage({tmdb}, {}, true) == tmdb.originalUrl);
    CHECK(TvShowCommonWidgets::preferredImage({}, {fanart}, false) == fanart.originalUrl);
    CHECK(TvShowCommonWidgets::preferredImage({tmdb}, {fanart}, true, SeasonNumber(1)) == tmdb.originalUrl);
    CHECK(TvShowCommonWidgets::preferredImage({tmdb}, {fanart}, true, SeasonNumber(2)) == fanart.originalUrl);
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

TEST_CASE("Fanart.tv artwork is selectable independently of the show scraper", "[scrapers][tv_show]")
{
    mediaelch::scraper::EmptyTv scraper;
    QGroupBox showGroup;
    QGroupBox episodeGroup;
    MyCheckBox extraArt(&showGroup);
    MyCheckBox thumb(&showGroup);
    MyCheckBox seasonThumb(&showGroup);
    MyCheckBox banner(&showGroup);
    MyCheckBox overview(&showGroup);
    extraArt.setMyData(static_cast<int>(ShowScraperInfo::ExtraArts));
    thumb.setMyData(static_cast<int>(ShowScraperInfo::Thumb));
    seasonThumb.setMyData(static_cast<int>(ShowScraperInfo::SeasonThumb));
    banner.setMyData(static_cast<int>(ShowScraperInfo::Banner));
    overview.setMyData(static_cast<int>(ShowScraperInfo::Overview));

    TvShowCommonWidgets::toggleInfoBoxesForScraper(scraper, TvShowUpdateType::Show, &showGroup, &episodeGroup);
    CHECK(extraArt.isEnabled());
    CHECK(thumb.isEnabled());
    CHECK(seasonThumb.isEnabled());
    CHECK(banner.isEnabled());
    CHECK_FALSE(overview.isEnabled());

    TvShowCommonWidgets::toggleInfoBoxesForScraper(scraper, TvShowUpdateType::AllEpisodes, &showGroup, &episodeGroup);
    CHECK_FALSE(extraArt.isEnabled());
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
