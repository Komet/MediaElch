#include "scrapers/tv_show/tmdb/TmdbTvShowSearchJob.h"

#include "scrapers/ScraperUtils.h"
#include "scrapers/tmdb/TmdbApi.h"

#include <QJsonArray>

namespace mediaelch {
namespace scraper {

TmdbTvShowSearchJob::TmdbTvShowSearchJob(TmdbApi& api, ShowSearchJob::Config _config, QObject* parent) :
    ShowSearchJob(_config, parent), m_api{api}
{
}

void TmdbTvShowSearchJob::doStart()
{
    if (config().query.isEmpty()) {
        // TODO: Set a config error
        // searching without a query results in a network error
        emitFinished();
        return;
    }

    QString title = ShowSearchJob::extractTitleAndYear(config().query).first;
    // Keep short numeric titles such as "1899" as title searches.
    if (isGenericMovieSearchId(title) && TmdbId::isValidFormat(removeGenericMovieSearchIdPrefix(title))) {
        title = "tmdb" + removeGenericMovieSearchIdPrefix(title);
    } else if (!TmdbId::isValidPrefixedFormat(title) && TmdbId::isValidFormat(title) && title.size() >= 5) {
        title = "tmdb" + title;
    }

    // TODO: TMDB supports search by year. We could add it as well.
    const auto finishSearch = [this](QJsonDocument json, ScraperError error) {
        if (!error.hasError()) {
            m_results = parseSearch(json);
        } else {
            setScraperError(error);
        }
        emitFinished();
    };

    QString fallbackTitle = title;
    fallbackTitle.remove('*');
    const bool canRetryWithoutAsterisk = fallbackTitle != title && !fallbackTitle.trimmed().isEmpty();
    const auto retryWithoutAsterisk = [this, fallbackTitle, finishSearch]() {
        m_api.searchForShow(config().locale, fallbackTitle, config().includeAdult, finishSearch);
    };

    m_api.searchForShow(config().locale,
        title,
        config().includeAdult,
        [this, finishSearch, canRetryWithoutAsterisk, retryWithoutAsterisk](QJsonDocument json, ScraperError error) {
            if (error.hasError()) {
                if (canRetryWithoutAsterisk) {
                    retryWithoutAsterisk();
                    return;
                }
                finishSearch(json, error);
                return;
            }

            m_results = parseSearch(json);
            if (!m_results.isEmpty() || !canRetryWithoutAsterisk) {
                emitFinished();
                return;
            }

            retryWithoutAsterisk();
        });
}

QVector<ShowSearchJob::Result> TmdbTvShowSearchJob::parseSearch(const QJsonDocument& json)
{
    QVector<ShowSearchJob::Result> results;

    QJsonObject searchObj = json.object();

    QJsonArray resultArray;
    if (searchObj.contains("results")) {
        // TV search array
        resultArray = searchObj["results"].toArray();

    } else if (searchObj.contains("tv_results")) {
        // The /find/ results array
        resultArray = searchObj["tv_results"].toArray();
    }

    for (const auto& val : asConst(resultArray)) {
        auto searchResult = parseSingleSearchObject(val.toObject());
        if (!searchResult.identifier.str().isEmpty()) {
            results << searchResult;
        }
    }

    // It is possible that the returned JSON document is a specific show's page.
    if (results.isEmpty() && searchObj.contains("name")) {
        auto searchResult = parseSingleSearchObject(searchObj);
        if (!searchResult.identifier.str().isEmpty()) {
            results << searchResult;
        }
    }

    return results;
}

ShowSearchJob::Result TmdbTvShowSearchJob::parseSingleSearchObject(const QJsonObject& json)
{
    ShowSearchJob::Result result;
    result.title = json["name"].toString();
    result.identifier = ShowIdentifier(QString::number(json["id"].toInt()));
    result.released = QDate::fromString(json["first_air_date"].toString(), "yyyy-MM-dd");
    return result;
}


} // namespace scraper
} // namespace mediaelch
