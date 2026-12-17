#include "test/test_helpers.h"

#include "data/tv_show/TvShow.h"
#include "data/tv_show/TvShowEpisode.h"
#include "scrapers/tv_show/ShowMerger.h"
#include "scrapers/tv_show/empty/EmptyTvScraper.h"
#include "scrapers/tv_show/thetvdb/TheTvDbEpisodeParser.h"
#include "scrapers/tv_show/thetvdb/TheTvDbShowParser.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QSignalSpy>

using namespace mediaelch;
using namespace mediaelch::scraper;

namespace {

class EpisodeJobStub : public EpisodeScrapeJob
{
public:
    EpisodeJobStub(Config config, QJsonObject data, QObject* parent) :
        EpisodeScrapeJob(std::move(config), parent), m_data(std::move(data))
    {
    }

    void doStart() override
    {
        TheTvDbEpisodeParser{episode(), SeasonOrder::Aired}.parseInfos(m_data);
        emitFinished();
    }

private:
    QJsonObject m_data;
};

class EpisodeScraperStub : public EmptyTv
{
public:
    QJsonObject data;

    EpisodeScrapeJob* loadEpisode(EpisodeScrapeJob::Config config) override
    {
        return new EpisodeJobStub(std::move(config), data, this);
    }
};

} // namespace

TEST_CASE("TheTVDB episode parser ignores missing artwork filenames", "[scrapers][thetvdb]")
{
    TvShowEpisode episode;
    TheTvDbEpisodeParser parser{episode, SeasonOrder::Aired};

    parser.parseInfos(QJsonObject{});
    CHECK(episode.thumbnail().isEmpty());

    episode.setThumbnail(QUrl("https://example.com/existing.jpg"));
    parser.parseInfos(QJsonObject{{"filename", "  "}});
    CHECK(episode.thumbnail() == QUrl("https://example.com/existing.jpg"));

    parser.parseInfos(QJsonObject{{"filename", "episodes/42.jpg"}});
    CHECK(episode.thumbnail() == QUrl("https://www.thetvdb.com/banners/episodes/42.jpg"));
}

TEST_CASE("TheTVDB show parser ignores missing actor images", "[scrapers][thetvdb]")
{
    TvShow show;
    TheTvDbShowParser parser{show};
    parser.parseActors(QJsonObject{{"data",
        QJsonArray{QJsonObject{{"name", "Without image"}},
            QJsonObject{{"name", "Blank image"}, {"image", " "}},
            QJsonObject{{"name", "With image"}, {"image", "actors/42.jpg"}}}}});

    const auto actors = show.actors().actors();
    REQUIRE(actors.size() == 3);
    CHECK(actors.at(0)->thumb.isEmpty());
    CHECK(actors.at(1)->thumb.isEmpty());
    CHECK(actors.at(2)->thumb == "https://www.thetvdb.com/banners/actors/42.jpg");
}

TEST_CASE("TheTVDB show parser handles missing artwork paths", "[scrapers][thetvdb]")
{
    TvShow show;
    TheTvDbShowParser parser{show};
    parser.parseImages(QJsonObject{{"data",
        QJsonArray{QJsonObject{{"keyType", "poster"}},
            QJsonObject{{"keyType", "poster"}, {"fileName", " "}},
            QJsonObject{{"keyType", "poster"}, {"fileName", "posters/42.jpg"}},
            QJsonObject{{"keyType", "poster"}, {"fileName", "posters/43.jpg"}, {"thumbnail", "thumbs/43.jpg"}}}}});

    const auto posters = show.posters();
    REQUIRE(posters.size() == 2);
    CHECK(posters.at(0).originalUrl == QUrl("https://www.thetvdb.com/banners/posters/42.jpg"));
    CHECK(posters.at(0).thumbUrl == posters.at(0).originalUrl);
    CHECK(posters.at(1).originalUrl == QUrl("https://www.thetvdb.com/banners/posters/43.jpg"));
    CHECK(posters.at(1).thumbUrl == QUrl("https://www.thetvdb.com/banners/thumbs/43.jpg"));
}

TEST_CASE("Episode rescraping preserves a thumbnail when none is returned", "[scrapers][thetvdb]")
{
    const bool hasNewImage = GENERATE(false, true);
    const bool selectThumbnail = GENERATE(false, true);
    EpisodeScraperStub scraper;
    scraper.data = {{"episodeName", "New title"}};
    if (hasNewImage) {
        scraper.data.insert("filename", "episodes/new.jpg");
    }

    TvShowEpisode episode;
    episode.setThumbnail(QUrl("https://example.com/old.jpg"));
    episode.removeImage(ImageType::TvShowEpisodeThumb);
    QSignalSpy finished(&episode, &TvShowEpisode::sigLoaded);
    QSet<EpisodeScraperInfo> details{EpisodeScraperInfo::Title};
    if (selectThumbnail) {
        details.insert(EpisodeScraperInfo::Thumbnail);
    }
    episode.scrapeData(&scraper, Locale::English, ShowIdentifier("123"), SeasonOrder::Aired, details);
    REQUIRE(finished.wait(5000));
    CHECK(episode.title() == "New title");
    const bool replaceImage = selectThumbnail && hasNewImage;
    CHECK(episode.thumbnail() == (replaceImage ? QUrl("https://www.thetvdb.com/banners/episodes/new.jpg")
                                               : QUrl("https://example.com/old.jpg")));
    CHECK(episode.imagesToRemove().contains(ImageType::TvShowEpisodeThumb) == !replaceImage);
    CHECK(episode.infosToLoad().contains(EpisodeScraperInfo::Thumbnail) == replaceImage);
}

TEST_CASE("Season rescraping retains thumbnails for episodes without new images", "[scrapers][thetvdb]")
{
    TvShow show;
    TvShowEpisode missing({}, &show);
    TvShowEpisode replacement({}, &show);
    TvShowEpisode absent({}, &show);
    TvShowEpisode* episodes[] = {&missing, &replacement, &absent};
    for (int i = 0; i < 3; ++i) {
        episodes[i]->setSeason(SeasonNumber(1));
        episodes[i]->setEpisode(EpisodeNumber(i + 1));
        episodes[i]->setThumbnail(QUrl("https://example.com/old.jpg"));
        episodes[i]->removeImage(ImageType::TvShowEpisodeThumb);
        show.addEpisode(episodes[i]);
    }
    TvShowEpisode scrapedMissing;
    TvShowEpisode scrapedReplacement;
    TheTvDbEpisodeParser{scrapedMissing, SeasonOrder::Aired}.parseInfos(QJsonObject{});
    TheTvDbEpisodeParser{scrapedReplacement, SeasonOrder::Aired}.parseInfos(
        QJsonObject{{"filename", "episodes/new.jpg"}});
    const EpisodeMap source{{{SeasonNumber(1), EpisodeNumber(1)}, &scrapedMissing},
        {{SeasonNumber(1), EpisodeNumber(2)}, &scrapedReplacement}};

    copyDetailsToShowEpisodes(show, source, false, {EpisodeScraperInfo::Thumbnail});
    CHECK(missing.thumbnail() == QUrl("https://example.com/old.jpg"));
    CHECK(missing.imagesToRemove().contains(ImageType::TvShowEpisodeThumb));
    CHECK(replacement.thumbnail() == QUrl("https://www.thetvdb.com/banners/episodes/new.jpg"));
    CHECK_FALSE(replacement.imagesToRemove().contains(ImageType::TvShowEpisodeThumb));
    CHECK(absent.thumbnail() == QUrl("https://example.com/old.jpg"));
    CHECK(absent.imagesToRemove().contains(ImageType::TvShowEpisodeThumb));
    CHECK_FALSE(missing.infosToLoad().contains(EpisodeScraperInfo::Thumbnail));
    CHECK(replacement.infosToLoad().contains(EpisodeScraperInfo::Thumbnail));
    CHECK_FALSE(absent.infosToLoad().contains(EpisodeScraperInfo::Thumbnail));
    CHECK(missing.hasChanged());
    CHECK(absent.hasChanged());
}

TEST_CASE("Missing episode artwork keeps an unsaved thumbnail", "[scrapers][thetvdb]")
{
    EpisodeScraperStub scraper;
    scraper.data = {{"id", 42}, {"imdbId", "tt1234567"}};
    TvShowEpisode episode;
    episode.setThumbnailImage("pending image");
    QSignalSpy finished(&episode, &TvShowEpisode::sigLoaded);
    episode.scrapeData(&scraper, Locale::English, ShowIdentifier("123"), SeasonOrder::Aired,
        {EpisodeScraperInfo::Thumbnail});
    REQUIRE(finished.wait(5000));
    CHECK(episode.hasChanged());
    CHECK(episode.thumbnailImageChanged());
    CHECK(episode.thumbnailImage() == QByteArray("pending image"));
    CHECK_FALSE(episode.infosToLoad().contains(EpisodeScraperInfo::Thumbnail));
    CHECK(episode.tvdbId() == TvDbId(42));
    CHECK(episode.imdbId() == ImdbId("tt1234567"));
}
