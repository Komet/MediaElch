#include "test/test_helpers.h"

#include "scrapers/movie/tmdb/TmdbMovieSearchJob.h"
#include "scrapers/tmdb/TmdbApi.h"

#include <QJsonArray>
#include <QSignalSpy>
#include <QUrlQuery>

using namespace mediaelch;
using namespace mediaelch::scraper;

namespace {
class SearchApiStub : public TmdbApi
{
public:
    QVector<QUrl> requests;
    int totalPages = 5;
    int failOnPage = -1;
    bool details = false;
    bool emptyResults = false;

    void sendGetRequest(const Locale&, const QUrl& url, ApiCallback callback) override
    {
        requests.append(url);
        const int page = QUrlQuery(url).queryItemValue("page").toInt();
        if (page == failOnPage) {
            ScraperError error;
            error.error = ScraperError::Type::NetworkError;
            callback({}, error);
            return;
        }
        if (details) {
            callback(QJsonDocument(QJsonObject{{"id", 123}, {"title", "Movie"}}), {});
            return;
        }
        QJsonArray results;
        for (int i = 1; !emptyResults && totalPages > 0 && i <= 20; ++i) {
            results.append(QJsonObject{{"id", (page - 1) * 20 + i}, {"title", "Movie"}});
        }
        callback(QJsonDocument(QJsonObject{{"page", page}, {"total_pages", totalPages}, {"results", results}}), {});
    }
};
} // namespace

TEST_CASE("TMDb movie search", "[TmdbMovieSearchJob]")
{
    SECTION("TMDb movie search respects result limits")
    {
        const int limit = GENERATE(-1, 0, 1, 20, 21, 50, 81, 200);
        SearchApiStub api;
        MovieSearchJob::Config config;
        config.query = "Movie (2020)";
        config.locale = Locale("de-DE");
        config.includeAdult = true;
        config.maxResults = limit;
        TmdbMovieSearchJob job(api, config);
        QSignalSpy finished(&job, &MovieSearchJob::searchFinished);

        job.doStart();

        const int expected = qBound(0, limit, 100);
        REQUIRE(job.results().size() == expected);
        REQUIRE(api.requests.size() == (expected + 19) / 20);
        CHECK(finished.count() == 1);
        CHECK_FALSE(job.hasError());
        for (int i = 0; i < api.requests.size(); ++i) {
            const QUrlQuery query(api.requests[i]);
            CHECK(query.allQueryItemValues("page").size() == 1);
            CHECK(query.queryItemValue("page").toInt() == i + 1);
            CHECK(query.queryItemValue("query") == "Movie");
            CHECK(query.queryItemValue("year") == "2020");
            CHECK(query.queryItemValue("language") == "de-DE");
            CHECK(query.queryItemValue("include_adult") == "true");
        }
        for (int i = 0; i < expected; ++i) {
            CHECK(job.results()[i].identifier.str() == QString::number(i + 1));
        }
    }

    SECTION("TMDb movie search finishes after its last page")
    {
        SearchApiStub api;
        api.totalPages = GENERATE(0, 1, 2);
        MovieSearchJob::Config config;
        config.query = "Movie";
        TmdbMovieSearchJob job(api, config);
        QSignalSpy finished(&job, &MovieSearchJob::searchFinished);

        job.doStart();

        CHECK(api.requests.size() == qMax(1, api.totalPages));
        CHECK(finished.count() == 1);
    }

    SECTION("TMDb movie search loads at most ten pages")
    {
        SearchApiStub api;
        api.totalPages = 1000000;
        api.emptyResults = GENERATE(false, true);

        MovieSearchJob::Config config;
        config.query = "Movie";
        config.maxResults = 1000;
        TmdbMovieSearchJob job(api, config);
        QSignalSpy finished(&job, &MovieSearchJob::searchFinished);


        job.doStart();

        REQUIRE(api.requests.size() == 10);
        CHECK(QUrlQuery(api.requests.last()).queryItemValue("page") == "10");
        CHECK(job.results().size() == (api.emptyResults ? 0 : 200));
        CHECK(finished.count() == 1);
        CHECK_FALSE(job.hasError());
    }

    SECTION("TMDb movie search keeps earlier results on a later error")
    {
        SearchApiStub api;
        api.failOnPage = 2;
        MovieSearchJob::Config config;
        config.query = "Movie";
        TmdbMovieSearchJob job(api, config);
        QSignalSpy finished(&job, &MovieSearchJob::searchFinished);

        job.doStart();

        CHECK(api.requests.size() == 2);
        CHECK(job.results().size() == 20);
        CHECK(job.hasError());
        CHECK(finished.count() == 1);
    }

    SECTION("TMDb movie ID lookups make a single request")
    {
        SearchApiStub api;
        api.details = true;
        MovieSearchJob::Config config;
        config.query = GENERATE(QString("id123"), QString("tt1234567"));
        TmdbMovieSearchJob job(api, config);
        QSignalSpy finished(&job, &MovieSearchJob::searchFinished);

        job.doStart();

        REQUIRE(api.requests.size() == 1);
        REQUIRE(job.results().size() == 1);
        CHECK(job.results()[0].identifier.str() == "123");
        CHECK(finished.count() == 1);
    }
}
