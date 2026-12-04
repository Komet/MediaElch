#pragma once

#include "scrapers/movie/MovieSearchJob.h"

#include <QJsonObject>
#include <QUrl>

namespace mediaelch {
namespace scraper {

class TmdbApi;

class TmdbMovieSearchJob : public MovieSearchJob
{
    Q_OBJECT

public:
    explicit TmdbMovieSearchJob(TmdbApi& api, MovieSearchJob::Config _config, QObject* parent = nullptr);
    ~TmdbMovieSearchJob() override = default;

    void doStart() override;

private:
    /// \brief Parses the JSON search results
    void parseSearch(const QJsonObject& json);
    void loadPage(const QUrl& url);

private:
    static constexpr int MAX_SEARCH_PAGES = 10;

    TmdbApi& m_api;
    int m_currentSearchPage = 1;
};

} // namespace scraper
} // namespace mediaelch
