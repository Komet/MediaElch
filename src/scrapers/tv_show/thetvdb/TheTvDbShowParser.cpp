#include "TheTvDbShowParser.h"

#include "data/tv_show/TvShow.h"
#include "data/tv_show/TvShowEpisode.h"
#include "scrapers/tv_show/thetvdb/TheTvDbApi.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

#include <chrono>

namespace mediaelch {
namespace scraper {

void TheTvDbShowParser::parseInfos(const QJsonObject& json)
{
    const auto showData = json.value("data").toObject();

    m_show.setTvdbId(TvDbId(showData.value("id").toInt()));
    m_show.setImdbId(ImdbId(showData.value("imdbId").toString()));

    m_show.setCertification(Certification(showData.value("rating").toString()));

    // TheTVDb month and day don't have a leading zero
    m_show.setFirstAired(QDate::fromString(showData.value("firstAired").toString(), "yyyy-M-d"));
    m_show.addNetwork(showData.value("network").toString());
    m_show.setOverview(showData.value("overview").toString());

    {
        Rating rating;
        rating.rating = showData.value("siteRating").toDouble();
        rating.voteCount = showData.value("siteRatingCount").toInt();
        rating.source = "tvdb";
        rating.minRating = 0;
        rating.maxRating = 10;
        m_show.ratings().setOrAddRating(rating);
    }

    m_show.setTitle(showData.value("seriesName").toString().trimmed());


    const auto runtime = std::chrono::minutes(showData.value("runtime").toString().toInt());
    m_show.setRuntime(runtime);

    m_show.setStatus(showData.value("status").toString());

    QStringList genres;
    const auto jsonGenres = showData.value("genre").toArray();
    for (const auto& jsonGenre : jsonGenres) {
        const QString genre = jsonGenre.toString();
        if (!genre.isEmpty()) {
            genres << genre;
        }
    }
    m_show.setGenres(genres);
}

void TheTvDbShowParser::parseActors(const QJsonObject& json)
{
    const auto actors = json.value("data").toArray();

    for (const auto& actorValue : actors) {
        const auto actorObj = actorValue.toObject();

        Actor actor;
        actor.id = QString::number(actorObj.value("id").toInt());
        actor.name = actorObj.value("name").toString();
        actor.role = actorObj.value("role").toString();
        const QString image = actorObj.value("image").toString().trimmed();
        if (!image.isEmpty()) {
            actor.thumb = TheTvDbApi::makeFullAssetUrl("/banners/" + image).toString();
        }

        m_show.addActor(actor);
    }
}

void TheTvDbShowParser::parseImages(const QJsonObject& json)
{
    const auto images = json.value("data").toArray();

    for (const auto& imageValue : images) {
        const auto imageObj = imageValue.toObject();
        const QString keyType = imageObj.value("keyType").toString();
        const QString fileName = imageObj.value("fileName").toString().trimmed();
        if (fileName.isEmpty()) {
            continue;
        }

        Poster p;
        p.id = QString::number(imageObj.value("id").toInt());
        p.originalUrl = TheTvDbApi::makeFullAssetUrl("/banners/" + fileName);
        const QString thumbnail = imageObj.value("thumbnail").toString().trimmed();
        p.thumbUrl = thumbnail.isEmpty() ? p.originalUrl : TheTvDbApi::makeFullAssetUrl("/banners/" + thumbnail);

        const QStringList resolution = imageObj.value("resolution").toString().split('x');
        if (resolution.length() == 2) {
            p.originalSize.setWidth(resolution[0].toInt());
            p.originalSize.setHeight(resolution[1].toInt());
        }

        if (keyType == "fanart") {
            m_show.addBackdrop(p);

        } else if (keyType == "poster") {
            m_show.addPoster(p);

        } else if (keyType == "season") {
            const auto season = SeasonNumber(imageObj.value("subKey").toString().toInt());
            m_show.addSeasonPoster(season, p);

        } else if (keyType == "seasonwide") {
            const auto season = SeasonNumber(imageObj.value("subKey").toString().toInt());
            m_show.addSeasonBanner(season, p);

        } else if (keyType == "series") {
            m_show.addBanner(p);
        }
    }
}

} // namespace scraper
} // namespace mediaelch
