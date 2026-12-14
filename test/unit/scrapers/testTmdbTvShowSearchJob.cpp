#include "test/test_helpers.h"

#include "scrapers/tmdb/TmdbApi.h"
#include "scrapers/tv_show/tmdb/TmdbTvShowSearchJob.h"

#include <QJsonArray>
#include <QSignalSpy>
#include <QUrlQuery>

using namespace mediaelch;
using namespace mediaelch::scraper;

namespace {
class TvSearchApiStub : public TmdbApi
{
public:
    QUrl request;

    void sendGetRequest(const Locale&, const QUrl& url, ApiCallback callback) override
    {
        request = url;
        callback(QJsonDocument(QJsonObject{{"id", 3251}, {"name", "X"}}), {});
    }
};
} // namespace

TEST_CASE("TMDb TV search accepts movie-style ID prefixes", "[TmdbTv][search]")
{
    SECTION("TMDb IDs select the show endpoint")
    {
        const QString query = GENERATE(QString("id3251"), QString("tmdb3251"));
        TvSearchApiStub api;
        TmdbTvShowSearchJob job(api, {query, Locale::English, false});
        QSignalSpy finished(&job, &ShowSearchJob::searchFinished);
        job.doStart();
        CHECK(api.request.path() == "/3/tv/3251");
        REQUIRE(job.results().size() == 1);
        CHECK(job.results().first().identifier.str() == "3251");
        CHECK(finished.count() == 1);
    }

    SECTION("Titles and invalid IDs remain title searches")
    {
        const QString query = GENERATE(QString("1899"), QString("id0"), QString("idtmdb1"), QString("id1abc"),
            QString("identifier something"), QString("identity"));
        TvSearchApiStub api;
        TmdbTvShowSearchJob job(api, {query, Locale::English, false});
        job.doStart();
        CHECK(api.request.path() == "/3/search/tv");
        CHECK(QUrlQuery(api.request).queryItemValue("query") == query);
    }

    SECTION("IMDb IDs retain their external ID lookup")
    {
        TvSearchApiStub api;
        TmdbTvShowSearchJob job(api, {"tt1234567", Locale::English, false});
        job.doStart();
        CHECK(api.request.path() == "/3/find/tt1234567");
        CHECK(QUrlQuery(api.request).queryItemValue("external_source") == "imdb_id");
    }

    SECTION("The API still recognizes TVDb IDs for external lookups")
    {
        TvSearchApiStub api;
        api.searchForShow(Locale::English, "id3251", false, [](QJsonDocument, ScraperError) {});
        CHECK(api.request.path() == "/3/find/id3251");
        CHECK(QUrlQuery(api.request).queryItemValue("external_source") == "tvdb_id");
    }
}
