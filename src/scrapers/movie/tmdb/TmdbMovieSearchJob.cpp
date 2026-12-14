#include "scrapers/movie/tmdb/TmdbMovieSearchJob.h"

#include "scrapers/ScraperUtils.h"
#include "scrapers/tmdb/TmdbApi.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QUrlQuery>

namespace mediaelch {
namespace scraper {

TmdbMovieSearchJob::TmdbMovieSearchJob(TmdbApi& api, MovieSearchJob::Config _config, QObject* parent) :
    MovieSearchJob(_config, parent), m_api{api}
{
}

void TmdbMovieSearchJob::doStart()
{
    QString searchStr = QString(config().query).replace("-", " ").trimmed();

    if (searchStr.isEmpty() || config().maxResults <= 0) {
        // searching without a query results in a network error
        emitFinished();
        return;
    }

    QString searchTitle;
    QString searchYear;
    QUrl url;
    QString includeAdult = config().includeAdult ? "true" : "false";

    const bool isSearchByImdbId = QRegularExpression("^tt\\d+$").match(searchStr).hasMatch();
    const bool isSearchByTmdbId = isGenericMovieSearchId(searchStr);

    if (isSearchByImdbId) {
        QUrl newUrl(m_api.getMovieUrl(searchStr,
            config().locale,
            TmdbApi::ApiMovieDetails::INFOS,
            TmdbApi::UrlParameterMap{{TmdbApi::ApiUrlParameter::INCLUDE_ADULT, includeAdult}}));
        url.swap(newUrl);

    } else if (isSearchByTmdbId) {
        QUrl newUrl(m_api.getMovieUrl(removeGenericMovieSearchIdPrefix(searchStr),
            config().locale,
            TmdbApi::ApiMovieDetails::INFOS,
            TmdbApi::UrlParameterMap{{TmdbApi::ApiUrlParameter::INCLUDE_ADULT, includeAdult}}));
        url.swap(newUrl);

    } else {
        QUrl newUrl(m_api.getMovieSearchUrl(searchStr, config().locale, config().includeAdult, {}));
        url.swap(newUrl);
        QVector<QRegularExpression> rxYears;
        rxYears << QRegularExpression(R"(^(.*) \((\d{4})\)$)") << QRegularExpression("^(.*) (\\d{4})$")
                << QRegularExpression("^(.*) - (\\d{4})$");
        for (QRegularExpression& rxYear : rxYears) {
            rxYear.setPatternOptions(
                QRegularExpression::InvertedGreedinessOption | QRegularExpression::DotMatchesEverythingOption);

            QRegularExpressionMatch match = rxYear.match(searchStr);
            if (match.hasMatch()) {
                searchTitle = match.captured(1);
                searchYear = match.captured(2);
                QUrl newSearchUrl = m_api.getMovieSearchUrl(searchTitle,
                    config().locale,
                    config().includeAdult,
                    TmdbApi::UrlParameterMap{{TmdbApi::ApiUrlParameter::YEAR, searchYear}});
                url.swap(newSearchUrl);
                break;
            }
        }
    }

    loadPage(url);
}

void TmdbMovieSearchJob::loadPage(const QUrl& url)
{
    m_api.sendGetRequest(config().locale, url, [this, url](QJsonDocument json, ScraperError error) {
        if (error.hasError()) {
            setScraperError(error);
            emitFinished();
            return;
        }

        const auto object = json.object();
        parseSearch(object);

        if (!object.value("results").isArray() || m_results.size() >= config().maxResults
            || m_currentSearchPage >= MAX_SEARCH_PAGES || m_currentSearchPage >= object.value("total_pages").toInt(0)) {
            emitFinished();
            return;
        }

        ++m_currentSearchPage;
        QUrl nextUrl(url);
        QUrlQuery query(nextUrl);
        query.removeAllQueryItems("page");
        query.addQueryItem("page", QString::number(m_currentSearchPage));
        nextUrl.setQuery(query);
        loadPage(nextUrl);
    });
}

void TmdbMovieSearchJob::parseSearch(const QJsonObject& json)
{
    if (json.value("results").isArray()) {
        const auto jsonResults = json.value("results").toArray();
        for (const auto& it : jsonResults) {
            if (m_results.size() >= config().maxResults) {
                break;
            }
            const auto resultObj = it.toObject();
            if (resultObj.value("id").toInt() == 0) {
                continue;
            }
            MovieSearchJob::Result result;
            result.title = resultObj.value("title").toString();
            if (result.title.isEmpty()) {
                result.title = resultObj.value("original_title").toString();
            }
            result.identifier = MovieIdentifier(QString::number(resultObj.value("id").toInt()));
            result.released = QDate::fromString(resultObj.value("release_date").toString(), "yyyy-MM-dd");
            m_results.append(result);
        }

    } else if (json.value("id").toInt() > 0) {
        MovieSearchJob::Result result;
        result.title = json.value("title").toString();
        if (result.title.isEmpty()) {
            result.title = json.value("original_title").toString();
        }
        result.identifier = MovieIdentifier(QString::number(json.value("id").toInt()));
        result.released = QDate::fromString(json.value("release_date").toString(), "yyyy-MM-dd");
        m_results.append(result);
    }
}

} // namespace scraper
} // namespace mediaelch
