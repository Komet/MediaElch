#include "test/test_helpers.h"

#include "data/tv_show/TvShow.h"
#include "data/tv_show/TvShowEpisode.h"
#include "scrapers/tv_show/thetvdb/TheTvDbEpisodeParser.h"
#include "scrapers/tv_show/thetvdb/TheTvDbShowParser.h"

#include <QJsonArray>
#include <QJsonObject>

using namespace mediaelch::scraper;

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
