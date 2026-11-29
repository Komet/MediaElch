#include "scrapers/image/FanartTv.h"

#include "globals/Manager.h"
#include "log/Log.h"
#include "network/NetworkRequest.h"
#include "scrapers/image/FanartTvConfiguration.h"
#include "scrapers/movie/tmdb/TmdbMovie.h"
#include "scrapers/tv_show/thetvdb/TheTvDb.h"
#include "ui/main/MainWindow.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QVariant>

namespace mediaelch {
namespace scraper {

QString FanartTv::ID = "images.fanarttv";

FanartTv::FanartTv(FanartTvConfiguration& settings, QObject* parent) :
    ImageProvider(parent),
    m_settings{settings},
    m_apiKey("842f7a5d1cc7396f142b8dd47c4ba42b"),
    m_tmdb(new TmdbMovie(*m_tmdbConfig, this))
{
    m_meta.identifier = ID;
    m_meta.name = "Fanart.tv";
    m_meta.description = tr("FanartTV is a community-driven image provider.");
    m_meta.website = "https://fanart.tv";
    m_meta.termsOfService = "https://fanart.tv/terms-and-conditions/";
    m_meta.privacyPolicy = "https://fanart.tv/privacy-policy/";
    m_meta.help = "https://forum.fanart.tv/";
    m_meta.supportedImageTypes = {
        ImageType::MovieBackdrop,
        ImageType::MovieLogo,
        ImageType::MovieClearArt,
        ImageType::MovieCdArt,
        ImageType::MovieBanner,
        ImageType::MovieThumb,
        ImageType::MoviePoster,
        ImageType::TvShowClearArt,
        ImageType::TvShowBackdrop,
        ImageType::TvShowBanner,
        ImageType::TvShowThumb,
        ImageType::TvShowSeasonThumb,
        ImageType::TvShowSeasonPoster,
        ImageType::TvShowLogos,
        ImageType::TvShowCharacterArt,
        ImageType::TvShowPoster,
        ImageType::ConcertBackdrop,
        ImageType::ConcertLogo,
        ImageType::ConcertClearArt,
        ImageType::ConcertCdArt,
    };
    // Multiple languages, but no way to query for it and also no official list of languages.
    m_meta.supportedLanguages = FanartTvConfiguration::supportedLanguages();
    m_meta.defaultLocale = FanartTvConfiguration::defaultLocale();

    m_meta.languagePriority =
        QVector<QString>({settings.language().language(), FanartTvConfiguration::defaultLocale().language()});


    m_tmdbConfig = std::make_unique<mediaelch::scraper::TmdbMovieConfiguration>(*Settings::instance());
}

const ImageProvider::ScraperMeta& FanartTv::meta() const
{
    return m_meta;
}

/**
 * \brief Just returns a pointer to the scrapers network access manager
 * \return Network Access Manager
 */
mediaelch::network::NetworkManager* FanartTv::network()
{
    return &m_network;
}

/**
 * \brief Searches for a movie
 * \param searchStr The Movie name/search string
 * \param limit Number of results, if zero, all results are returned
 * \see FanartTv::onSearchMovieFinished
 */
void FanartTv::searchMovie(QString searchStr, int limit)
{
    m_searchResultLimit = limit;

    mediaelch::scraper::MovieSearchJob::Config config;
    config.query = std::move(searchStr);
    config.locale = m_tmdbConfig->language();
    config.includeAdult = Settings::instance()->showAdultScrapers();

    auto* searchJob = m_tmdb->search(config);
    connect(searchJob, &mediaelch::scraper::MovieSearchJob::searchFinished, this, &FanartTv::onSearchMovieFinished);
    searchJob->start();
}

/**
 * \brief Searches for a concert
 * \param searchStr The Concert name/search string
 * \param limit Number of results, if zero, all results are returned
 * \see FanartTv::searchMovie
 */
void FanartTv::searchConcert(QString searchStr, int limit)
{
    searchMovie(searchStr, limit);
}

/**
 * \brief Called when the search result was downloaded
 *        Emits "sigSearchDone" if there are no more pages in the result set
 */
void FanartTv::onSearchMovieFinished(mediaelch::scraper::MovieSearchJob* searchJob)
{
    auto dls = makeDeleteLaterScope(searchJob);
    QVector<ScraperSearchResult> results;
    if (m_searchResultLimit == 0) {
        results = toOldScraperSearchResult(searchJob->results());
    } else {
        results = toOldScraperSearchResult(searchJob->results().mid(0, m_searchResultLimit));
    }
    emit sigSearchDone(results, searchJob->scraperError());
}

/**
 * \brief Loads given image types
 */
void FanartTv::movieImages(Movie* movie, TmdbId tmdbId, QSet<ImageType> types)
{
    loadMovieData(tmdbId, types, movie);
}

/**
 * \brief Load movie posters
 */
void FanartTv::moviePosters(TmdbId tmdbId)
{
    loadMovieData(tmdbId, ImageType::MoviePoster);
}

/**
 * \brief Load movie backdrops
 */
void FanartTv::movieBackdrops(TmdbId tmdbId)
{
    loadMovieData(tmdbId, ImageType::MovieBackdrop);
}

/**
 * \brief Load movie logos
 * \param tmdbId The Movie DB id
 */
void FanartTv::movieLogos(TmdbId tmdbId)
{
    loadMovieData(tmdbId, ImageType::MovieLogo);
}

void FanartTv::movieBanners(TmdbId tmdbId)
{
    loadMovieData(tmdbId, ImageType::MovieBanner);
}

void FanartTv::movieThumbs(TmdbId tmdbId)
{
    loadMovieData(tmdbId, ImageType::MovieThumb);
}

/**
 * \brief Load movie clear arts
 * \param tmdbId The Movie DB id
 */
void FanartTv::movieClearArts(TmdbId tmdbId)
{
    loadMovieData(tmdbId, ImageType::MovieClearArt);
}

/**
 * \brief Load movie cd arts
 * \param tmdbId The Movie DB id
 */
void FanartTv::movieCdArts(TmdbId tmdbId)
{
    loadMovieData(tmdbId, ImageType::MovieCdArt);
}

/**
 * \brief Loads given image types
 */
void FanartTv::concertImages(Concert* concert, TmdbId tmdbId, QSet<ImageType> types)
{
    loadConcertData(tmdbId, types, concert);
}

/**
 * \brief Would load concert posters (not supported by fanart.tv)
 */
void FanartTv::concertPosters(TmdbId tmdbId)
{
    Q_UNUSED(tmdbId);
}

/**
 * \brief Load concert backdrops
 */
void FanartTv::concertBackdrops(TmdbId tmdbId)
{
    loadMovieData(tmdbId, ImageType::ConcertBackdrop);
}

/**
 * \brief Load concert logos
 * \param tmdbId The Movie DB id
 */
void FanartTv::concertLogos(TmdbId tmdbId)
{
    loadMovieData(tmdbId, ImageType::ConcertLogo);
}

/**
 * \brief Load concert clear arts
 * \param tmdbId The Movie DB id
 */
void FanartTv::concertClearArts(TmdbId tmdbId)
{
    loadMovieData(tmdbId, ImageType::ConcertClearArt);
}

/**
 * \brief Load concert cd arts
 * \param tmdbId The Movie DB id
 */
void FanartTv::concertCdArts(TmdbId tmdbId)
{
    loadMovieData(tmdbId, ImageType::ConcertCdArt);
}

void FanartTv::loadMovieData(TmdbId tmdbId, ImageType type)
{
    QUrl url = QStringLiteral("https://webservice.fanart.tv/v3/movies/%1?%2").arg(tmdbId.toString(), keyParameter());
    QNetworkRequest request = mediaelch::network::jsonRequestWithDefaults(url);

    qCDebug(generic) << "[FanartTv] Load movie data:" << url;

    QNetworkReply* reply = network()->get(request);
    reply->setProperty("infoToLoad", static_cast<int>(type));
    connect(reply, &QNetworkReply::finished, this, &FanartTv::onLoadMovieDataFinished);
}

void FanartTv::loadMovieData(TmdbId tmdbId, QSet<ImageType> types, Movie* movie)
{
    QUrl url = QStringLiteral("https://webservice.fanart.tv/v3/movies/%1?%2").arg(tmdbId.toString(), keyParameter());
    QNetworkRequest request = mediaelch::network::jsonRequestWithDefaults(url);

    qCDebug(generic) << "[FanartTv] Load movie data with image types:"
                     << url.toString(QUrl::RemoveQuery); // query not relevant as it only contains the API key

    QNetworkReply* reply = network()->get(request);
    reply->setProperty("storage", QVariant::fromValue(movie));
    reply->setProperty("infosToLoad", QVariant::fromValue(types));
    connect(reply, &QNetworkReply::finished, this, &FanartTv::onLoadAllMovieDataFinished);
}

void FanartTv::loadConcertData(TmdbId tmdbId, QSet<ImageType> types, Concert* concert)
{
    QUrl url = QStringLiteral("https://webservice.fanart.tv/v3/movies/%1?%2").arg(tmdbId.toString(), keyParameter());
    QNetworkRequest request = mediaelch::network::jsonRequestWithDefaults(url);

    qCDebug(generic) << "[FanartTv] Load concert data with image types:" << url;

    QNetworkReply* reply = network()->get(request);
    reply->setProperty("infosToLoad", QVariant::fromValue(types));
    reply->setProperty("storage", QVariant::fromValue(concert));
    connect(reply, &QNetworkReply::finished, this, &FanartTv::onLoadAllConcertDataFinished);
}

/**
 * \brief Called when the movie images are downloaded
 * \see TmdbImages::parseMovieData
 */
void FanartTv::onLoadMovieDataFinished()
{
    auto* reply = dynamic_cast<QNetworkReply*>(QObject::sender());
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        const bool notFound = (reply->error() == QNetworkReply::ContentNotFoundError);
        if (notFound) {
            emit sigImagesLoaded({}, mediaelch::replyToScraperError(*reply));
        } else {
            emit sigImagesLoaded(
                {}, {ScraperError::Type::NetworkError, tr("Movie not found on Fanart.tv"), reply->errorString()});
        }
        return;
    }

    QString msg = QString::fromUtf8(reply->readAll());
    QVector<Poster> posters = parseMovieData(msg, ImageType(reply->property("infoToLoad").toInt()));
    emit sigImagesLoaded(posters, {});
}

/**
 * \brief Called when all movie images are downloaded
 * \see TmdbImages::parseMovieData
 */
void FanartTv::onLoadAllMovieDataFinished()
{
    auto* reply = dynamic_cast<QNetworkReply*>(QObject::sender());
    Movie* movie = reply->property("storage").value<Movie*>();
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        emit sigMovieImagesLoaded(movie, {});
        return;
    }

    QMap<ImageType, QVector<Poster>> posters;
    const QString msg = QString::fromUtf8(reply->readAll());
    const auto types = reply->property("infosToLoad").value<QSet<ImageType>>();
    for (const auto type : types) {
        posters.insert(type, parseMovieData(msg, type));
    }

    emit sigMovieImagesLoaded(movie, posters);
}

/**
 * \brief Called when all concert images are downloaded
 * \see TmdbImages::parseMovieData
 */
void FanartTv::onLoadAllConcertDataFinished()
{
    auto* reply = dynamic_cast<QNetworkReply*>(QObject::sender());
    Concert* concert = reply->property("storage").value<Concert*>();
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        emit sigConcertImagesLoaded(concert, {});
        return;
    }

    QMap<ImageType, QVector<Poster>> posters;
    const QString msg = QString::fromUtf8(reply->readAll());
    const auto types = reply->property("infosToLoad").value<QSet<ImageType>>();
    for (const auto type : types) {
        posters.insert(type, parseMovieData(msg, type));
    }

    emit sigConcertImagesLoaded(concert, posters);
}

/**
 * \brief Parses JSON data for movies
 * \param json JSON data
 * \param type Type of image (ImageType)
 * \return List of posters
 */
QVector<Poster> FanartTv::parseMovieData(QString json, ImageType type)
{
    QMap<ImageType, QStringList> map;
    // clang-format off
    map.insert(ImageType::MoviePoster,     QStringList() << "movieposter");
    map.insert(ImageType::MovieBackdrop,   QStringList() << "moviebackground");
    map.insert(ImageType::MovieLogo,       QStringList() << "hdmovielogo" << "movielogo");
    map.insert(ImageType::MovieClearArt,   QStringList() << "hdmovieclearart" << "movieart");
    map.insert(ImageType::MovieCdArt,      QStringList() << "moviedisc");
    map.insert(ImageType::MovieBanner,     QStringList() << "moviebanner");
    map.insert(ImageType::MovieThumb,      QStringList() << "moviethumb");
    map.insert(ImageType::ConcertBackdrop, QStringList() << "moviebackground");
    map.insert(ImageType::ConcertLogo,     QStringList() << "hdmovielogo" << "movielogo");
    map.insert(ImageType::ConcertClearArt, QStringList() << "hdmovieclearart" << "movieart");
    map.insert(ImageType::ConcertCdArt,    QStringList() << "moviedisc");
    // clang-format on

    QVector<Poster> posters;

    QJsonParseError parseError{};
    // The JSON contains one object with all URLs to fanart images
    const auto parsedJson = QJsonDocument::fromJson(json.toUtf8(), &parseError).object();

    if (parseError.error != QJsonParseError::NoError) {
        qCWarning(generic) << "Error parsing fanart movie json " << parseError.errorString();
        return posters;
    }

    for (const auto& section : map.value(type)) {
        const auto jsonPosters = parsedJson.value(section).toArray();

        for (const auto& it : jsonPosters) {
            const auto jsonPoster = it.toObject();
            Poster poster;
            poster.thumbUrl = jsonPoster.value("url").toString().replace("/fanart/", "/preview/");
            poster.originalUrl = jsonPoster.value("url").toString();

            const auto discType = jsonPoster.value("disc_type").toString();
            poster.hint = [&section, &discType] {
                if (section == "hdmovielogo" || section == "hdmovieclearart") {
                    return QStringLiteral("HD");
                }
                if (section == "movielogo" || section == "movieart") {
                    return QStringLiteral("SD");
                }
                if (discType == "bluray") {
                    return QStringLiteral("BluRay");
                }
                if (discType == "dvd") {
                    return QStringLiteral("DVD");
                }
                if (discType == "3d") {
                    return QStringLiteral("3D");
                }
                return QStringLiteral("");
            }();

            poster.language = jsonPoster.value("lang").toString();
            insertPoster(posters, poster, m_meta.languagePriority, m_settings.preferredDiscType());
        }
    }

    return posters;
}

/**
 * \brief Searches for a TV show
 * \param searchStr The TV show name/search string
 * \param limit Number of results, if zero, all results are returned
 * \see FanartTv::onSearchTvShowFinished
 */
void FanartTv::searchTvShow(QString searchStr, mediaelch::Locale locale, int limit)
{
    using namespace mediaelch;
    using namespace mediaelch::scraper;
    m_searchResultLimit = limit;

    auto* tvdb = dynamic_cast<TheTvDb*>(Manager::instance()->scrapers().tvScraper(TheTvDb::ID));
    if (tvdb == nullptr) {
        qFatal("[FanartTv] Cast to TheTvDb* failed!");
    }
    ShowSearchJob::Config config{searchStr, locale, false};
    auto* searchJob = tvdb->search(config);
    connect(searchJob, &ShowSearchJob::searchFinished, this, &FanartTv::onSearchTvShowFinished, Qt::UniqueConnection);
    searchJob->start();
}

void FanartTv::onSearchTvShowFinished(ShowSearchJob* searchJob)
{
    const auto results = toOldScraperSearchResult(searchJob->results());
    const ScraperError error = searchJob->scraperError();
    searchJob->deleteLater();

    if (m_searchResultLimit == 0) {
        emit sigSearchDone(results, error);
    } else {
        emit sigSearchDone(results.mid(0, m_searchResultLimit), error);
    }
}

/**
 * \brief Loads given image types
 */
void FanartTv::tvShowImages(TvShow* show, TvDbId tvdbId, QSet<ImageType> types, const mediaelch::Locale& locale)
{
    Q_UNUSED(locale)
    loadTvShowData(tvdbId, types, show);
}

void FanartTv::loadTvShowData(TvDbId tvdbId, ImageType type, SeasonNumber season)
{
    QUrl url = QStringLiteral("https://webservice.fanart.tv/v3/tv/%1?%2").arg(tvdbId.toString(), keyParameter());
    QNetworkRequest request = mediaelch::network::jsonRequestWithDefaults(url);

    QNetworkReply* reply = network()->get(request);
    reply->setProperty("infoToLoad", static_cast<int>(type));
    reply->setProperty("season", season.toInt());
    connect(reply, &QNetworkReply::finished, this, &FanartTv::onLoadTvShowDataFinished);
}

void FanartTv::loadTvShowData(TvDbId tvdbId, QSet<ImageType> types, TvShow* show)
{
    QUrl url = QStringLiteral("https://webservice.fanart.tv/v3/tv/%1?%2").arg(tvdbId.toString(), keyParameter());
    QNetworkRequest request = mediaelch::network::jsonRequestWithDefaults(url);

    QNetworkReply* reply = network()->get(request);
    reply->setProperty("infosToLoad", QVariant::fromValue(types));
    reply->setProperty("storage", QVariant::fromValue(show));
    connect(reply, &QNetworkReply::finished, this, &FanartTv::onLoadAllTvShowDataFinished);
}

/**
 * \brief Called when the TV show images are downloaded
 * \see TmdbImages::parseTvShowData
 */
void FanartTv::onLoadTvShowDataFinished()
{
    auto* reply = dynamic_cast<QNetworkReply*>(QObject::sender());
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        const bool notFound = (reply->error() == QNetworkReply::ContentNotFoundError);
        if (notFound) {
            emit sigImagesLoaded({}, mediaelch::replyToScraperError(*reply));
        } else {
            emit sigImagesLoaded(
                {}, {ScraperError::Type::NetworkError, tr("TV show not found on Fanart.tv"), reply->errorString()});
        }
        return;
    }

    QString msg = QString::fromUtf8(reply->readAll());
    QVector<Poster> posters = parseTvShowData(
        msg, ImageType(reply->property("infoToLoad").toInt()), SeasonNumber(reply->property("season").toInt()));

    emit sigImagesLoaded(posters, {});
}

/**
 * \brief Called when all TV show images are downloaded
 * \see TmdbImages::parseTvShowData
 */
void FanartTv::onLoadAllTvShowDataFinished()
{
    auto* reply = dynamic_cast<QNetworkReply*>(QObject::sender());
    TvShow* show = reply->property("storage").value<TvShow*>();
    reply->deleteLater();
    QMap<ImageType, QVector<Poster>> posters;
    if (reply->error() == QNetworkReply::NoError) {
        const QString msg = QString::fromUtf8(reply->readAll());
        const auto types = reply->property("infosToLoad").value<QSet<ImageType>>();
        for (const auto type : types) {
            posters.insert(type, parseTvShowData(msg, type));
        }
    } else {
        qCWarning(generic) << "[FanartTv] Failed to load TV show images:" << reply->errorString();
    }
    emit sigTvShowImagesLoaded(show, posters);
}

void FanartTv::tvShowPosters(TvDbId tvdbId, const mediaelch::Locale& locale)
{
    Q_UNUSED(locale)
    loadTvShowData(tvdbId, ImageType::TvShowPoster);
}

void FanartTv::tvShowBackdrops(TvDbId tvdbId, const mediaelch::Locale& locale)
{
    Q_UNUSED(locale)
    loadTvShowData(tvdbId, ImageType::TvShowBackdrop);
}

/**
 * \brief Load TV show logos
 * \param tvdbId The TV DB id
 */
void FanartTv::tvShowLogos(TvDbId tvdbId, const mediaelch::Locale& locale)
{
    Q_UNUSED(locale)
    loadTvShowData(tvdbId, ImageType::TvShowLogos);
}

void FanartTv::tvShowThumbs(TvDbId tvdbId, const mediaelch::Locale& locale)
{
    Q_UNUSED(locale)
    loadTvShowData(tvdbId, ImageType::TvShowThumb);
}

/**
 * \brief Load TV show clear arts
 * \param tvdbId The TV DB id
 */
void FanartTv::tvShowClearArts(TvDbId tvdbId, const mediaelch::Locale& locale)
{
    Q_UNUSED(locale)
    loadTvShowData(tvdbId, ImageType::TvShowClearArt);
}

/**
 * \brief Load TV show character arts
 * \param tvdbId The TV DB id
 */
void FanartTv::tvShowCharacterArts(TvDbId tvdbId, const mediaelch::Locale& locale)
{
    Q_UNUSED(locale)
    loadTvShowData(tvdbId, ImageType::TvShowCharacterArt);
}

/**
 * \brief Load TV show banners
 * \param tvdbId The TV DB id
 */
void FanartTv::tvShowBanners(TvDbId tvdbId, const mediaelch::Locale& locale)
{
    Q_UNUSED(locale)
    loadTvShowData(tvdbId, ImageType::TvShowBanner);
}

/**
 * \brief Load TV show thumbs
 * \param tvdbId The TV DB id
 * \param season Season number
 * \param episode Episode number
 */
void FanartTv::tvShowEpisodeThumb(TvDbId tvdbId,
    SeasonNumber season,
    EpisodeNumber episode,
    const mediaelch::Locale& locale)
{
    Q_UNUSED(tvdbId);
    Q_UNUSED(season);
    Q_UNUSED(episode);
    Q_UNUSED(locale)
}

/**
 * \brief Load TV show season
 * \param tvdbId The TV DB id
 * \param season Season number
 */
void FanartTv::tvShowSeason(TvDbId tvdbId, SeasonNumber season, const mediaelch::Locale& locale)
{
    Q_UNUSED(locale);
    loadTvShowData(tvdbId, ImageType::TvShowSeasonPoster, season);
}

void FanartTv::tvShowSeasonBanners(TvDbId tvdbId, SeasonNumber season, const mediaelch::Locale& locale)
{
    Q_UNUSED(tvdbId);
    Q_UNUSED(season);
    Q_UNUSED(locale);
}

void FanartTv::tvShowSeasonBackdrops(TvDbId tvdbId, SeasonNumber season, const mediaelch::Locale& locale)
{
    Q_UNUSED(tvdbId);
    Q_UNUSED(season);
    Q_UNUSED(locale);
}

void FanartTv::tvShowSeasonThumbs(TvDbId tvdbId, SeasonNumber season, const mediaelch::Locale& locale)
{
    Q_UNUSED(locale);
    loadTvShowData(tvdbId, ImageType::TvShowSeasonThumb, season);
}

/**
 * \brief Parses JSON data for TV shows
 * \param json JSON data
 * \param type Type of image (ImageType)
 * \return List of posters
 */
QVector<Poster> FanartTv::parseTvShowData(QString json, ImageType type, SeasonNumber season)
{
    QMap<ImageType, QStringList> map;

    // clang-format off
    map.insert(ImageType::TvShowBackdrop,     QStringList() << "showbackground");
    map.insert(ImageType::TvShowLogos,        QStringList() << "hdtvlogo" << "clearlogo");
    map.insert(ImageType::TvShowClearArt,     QStringList() << "hdclearart" << "clearart");
    map.insert(ImageType::TvShowBanner,       QStringList() << "tvbanner");
    map.insert(ImageType::TvShowCharacterArt, QStringList() << "characterart");
    map.insert(ImageType::TvShowThumb,        QStringList() << "tvthumb");
    map.insert(ImageType::TvShowSeasonThumb,  QStringList() << "seasonthumb");
    map.insert(ImageType::TvShowSeasonPoster, QStringList() << "seasonposter");
    map.insert(ImageType::TvShowPoster,       QStringList() << "tvposter");
    // clang-format on

    QVector<Poster> posters;

    QJsonParseError parseError{};
    // The JSON contains one object with all URLs to fanart images
    const auto parsedJson = QJsonDocument::fromJson(json.toUtf8(), &parseError).object();

    if (parseError.error != QJsonParseError::NoError) {
        qCWarning(generic) << "Error parsing fanart TV show json " << parseError.errorString();
        return posters;
    }

    for (const QString& section : map.value(type)) {
        const auto jsonPosters = parsedJson.value(section).toArray();

        for (const auto& it : jsonPosters) {
            const auto jsonPoster = it.toObject();

            if (jsonPoster.value("url").toString().isEmpty()) {
                continue;
            }

            if ((type == ImageType::TvShowSeasonThumb || type == ImageType::TvShowSeasonPoster)
                && season != SeasonNumber::NoSeason && !jsonPoster.value("season").toString().isEmpty()
                && jsonPoster.value("season").toString().toInt() != season.toInt()) {
                continue;
            }

            Poster poster;
            poster.thumbUrl = jsonPoster.value("url").toString().replace("/fanart/", "/preview/");
            poster.originalUrl = jsonPoster.value("url").toString();
            poster.season = SeasonNumber(jsonPoster.value("season").toString().toInt());

            const auto discType = jsonPoster.value("disc_type").toString();

            poster.hint = [&section, &discType] {
                if (section == "hdtvlogo" || section == "hdclearart") {
                    return QStringLiteral("HD");
                }
                if (section == "clearlogo" || section == "clearart") {
                    return QStringLiteral("SD");
                }
                if (discType == "bluray") {
                    return QStringLiteral("BluRay");
                }
                if (discType == "dvd") {
                    return QStringLiteral("DVD");
                }
                if (discType == "3d") {
                    return QStringLiteral("3D");
                }
                return QStringLiteral("");
            }();

            poster.language = jsonPoster.value("lang").toString();
            insertPoster(posters, poster, m_meta.languagePriority, m_settings.preferredDiscType());
        }
    }

    return posters;
}

int FanartTv::findInsertPos(const Poster& poster,
    const QVector<Poster>& posters,
    const QVector<QString>& languagePriority,
    const QString& preferredDiscType)
{
    for (int i = 0; i < posters.size(); ++i) {
        if (posterLessThan(poster, posters[i], languagePriority, preferredDiscType)) {
            return i;
        }
    }

    return -1;
}

void FanartTv::insertPoster(QVector<Poster>& posters,
    const Poster& poster,
    const QVector<QString>& languagePriority,
    const QString& preferredDiscType)
{
    int pos = findInsertPos(poster, posters, languagePriority, preferredDiscType);

    if (pos >= 0) {
        posters.insert(pos, poster);
    } else {
        posters.append(poster);
    }
}

int FanartTv::languageRank(const QString& lang, const QVector<QString>& languagePriority)
{
    int idx = languagePriority.indexOf(lang);

    if (idx >= 0) {
        return idx;
    }

    if (lang.isEmpty()) {
        return languagePriority.size();
    }

    return languagePriority.size() + 1;
}

int FanartTv::hdRank(const Poster& p, const QString& preferredDiscType)
{
    if (p.hint == "HD" || p.hint == preferredDiscType) {
        return 0;
    }

    return 1;
}

bool FanartTv::posterLessThan(const Poster& a,
    const Poster& b,
    const QVector<QString>& languagePriority,
    const QString& preferredDiscType)
{
    const int langA = languageRank(a.language, languagePriority);
    const int langB = languageRank(b.language, languagePriority);

    if (langA != langB) {
        return langA < langB;
    }

    const int hdA = hdRank(a, preferredDiscType);
    const int hdB = hdRank(b, preferredDiscType);

    if (hdA != hdB) {
        return hdA < hdB;
    }

    return false;
}

QString FanartTv::keyParameter()
{
    QString personalKey = m_settings.personalApiKey();
    return (!personalKey.isEmpty()) ? QString("api_key=%1&client_key=%2").arg(m_apiKey).arg(personalKey)
                                    : QString("api_key=%1").arg(m_apiKey);
}

void FanartTv::searchAlbum(QString artistName, QString searchStr, int limit)
{
    Q_UNUSED(artistName);
    Q_UNUSED(searchStr);
    Q_UNUSED(limit);
}

void FanartTv::searchArtist(QString searchStr, int limit)
{
    Q_UNUSED(searchStr);
    Q_UNUSED(limit);
}

void FanartTv::artistFanarts(MusicBrainzId mbId)
{
    Q_UNUSED(mbId);
}

void FanartTv::artistLogos(MusicBrainzId mbId)
{
    Q_UNUSED(mbId);
}

void FanartTv::artistThumbs(MusicBrainzId mbId)
{
    Q_UNUSED(mbId);
}

void FanartTv::albumCdArts(MusicBrainzId mbId)
{
    Q_UNUSED(mbId);
}

void FanartTv::albumThumbs(MusicBrainzId mbId)
{
    Q_UNUSED(mbId);
}

void FanartTv::artistImages(Artist* artist, MusicBrainzId mbId, QSet<ImageType> types)
{
    Q_UNUSED(artist);
    Q_UNUSED(mbId);
    Q_UNUSED(types);
}

void FanartTv::albumImages(Album* album, MusicBrainzId mbId, QSet<ImageType> types)
{
    Q_UNUSED(album);
    Q_UNUSED(mbId);
    Q_UNUSED(types);
}

void FanartTv::albumBooklets(MusicBrainzId mbId)
{
    Q_UNUSED(mbId);
}

} // namespace scraper
} // namespace mediaelch
