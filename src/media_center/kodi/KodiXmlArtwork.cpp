#include "media_center/kodi/KodiXmlArtwork.h"

#include <QDomElement>
#include <QUrl>

namespace mediaelch {
namespace kodi {

namespace {

QString kindName(ArtworkKind kind)
{
    switch (kind) {
    case ArtworkKind::MoviePoster:
        return "movie-poster";
    case ArtworkKind::MovieBackdrop:
        return "movie-backdrop";
    case ArtworkKind::TvShowPoster:
        return "tvshow-poster";
    case ArtworkKind::TvShowBanner:
        return "tvshow-banner";
    case ArtworkKind::TvShowSeasonPoster:
        return "tvshow-season-poster";
    case ArtworkKind::TvShowSeasonBanner:
        return "tvshow-season-banner";
    case ArtworkKind::TvShowBackdrop:
        return "tvshow-backdrop";
    }
    return {};
}

bool parseKind(const QString& name, ArtworkKind& kind)
{
    if (name == "movie-poster") {
        kind = ArtworkKind::MoviePoster;
    } else if (name == "movie-backdrop") {
        kind = ArtworkKind::MovieBackdrop;
    } else if (name == "tvshow-poster") {
        kind = ArtworkKind::TvShowPoster;
    } else if (name == "tvshow-banner") {
        kind = ArtworkKind::TvShowBanner;
    } else if (name == "tvshow-season-poster") {
        kind = ArtworkKind::TvShowSeasonPoster;
    } else if (name == "tvshow-season-banner") {
        kind = ArtworkKind::TvShowSeasonBanner;
    } else if (name == "tvshow-backdrop") {
        kind = ArtworkKind::TvShowBackdrop;
    } else {
        return false;
    }
    return true;
}

bool kindMatchesMedia(const QString& mediaTag, ArtworkKind kind)
{
    if (mediaTag == "movie") {
        return kind == ArtworkKind::MoviePoster || kind == ArtworkKind::MovieBackdrop;
    }
    if (mediaTag == "tvshow") {
        return kind != ArtworkKind::MoviePoster && kind != ArtworkKind::MovieBackdrop;
    }
    return false;
}

} // namespace

void writeArtworkSupplement(QXmlStreamWriter& xml, const QVector<ArtworkEntry>& artwork)
{
    if (artwork.isEmpty()) {
        return;
    }

    // Keep an untruncated snapshot for MediaElch while Kodi reads only the capped standard tags.
    xml.writeStartElement("mediaelch-artwork");
    xml.writeAttribute("version", "1");
    for (const ArtworkEntry& entry : artwork) {
        const Poster& poster = entry.poster;
        xml.writeStartElement("image");
        xml.writeAttribute("type", kindName(entry.kind));
        if (!poster.language.isEmpty()) {
            xml.writeAttribute("language", poster.language);
        }
        if (!poster.aspect.isEmpty()) {
            xml.writeAttribute("aspect", poster.aspect);
        }
        if (!poster.thumbUrl.isEmpty()) {
            xml.writeAttribute("preview", poster.thumbUrl.toString());
        }
        if (poster.season != SeasonNumber::NoSeason) {
            xml.writeAttribute("season", poster.season.toString());
        }
        if (poster.originalSize.isValid()) {
            xml.writeAttribute("dim",
                QString("%1x%2").arg(poster.originalSize.width()).arg(poster.originalSize.height()));
        }
        xml.writeCharacters(poster.originalUrl.toString());
        xml.writeEndElement();
    }
    xml.writeEndElement();
}

QVector<ArtworkEntry> readArtworkSupplement(const QDomElement& mediaElement)
{
    QVector<ArtworkEntry> artwork;
    const QDomElement supplement = mediaElement.firstChildElement("mediaelch-artwork");
    if (supplement.isNull() || supplement.attribute("version") != "1") {
        return artwork;
    }

    QDomElement image = supplement.firstChildElement("image");
    while (!image.isNull()) {
        ArtworkKind kind;
        if (parseKind(image.attribute("type"), kind) && kindMatchesMedia(mediaElement.tagName(), kind)) {
            Poster poster;
            poster.originalUrl = QUrl(image.text());
            poster.thumbUrl = QUrl(image.attribute("preview"));
            poster.language = image.attribute("language");
            poster.aspect = image.attribute("aspect");

            bool seasonOk = false;
            const int season = image.attribute("season").toInt(&seasonOk);
            if (seasonOk) {
                poster.season = SeasonNumber(season);
            }

            const QStringList dimensions = image.attribute("dim").split('x');
            if (dimensions.size() == 2) {
                bool widthOk = false;
                bool heightOk = false;
                const int width = dimensions.at(0).toInt(&widthOk);
                const int height = dimensions.at(1).toInt(&heightOk);
                if (widthOk && heightOk) {
                    poster.originalSize = QSize(width, height);
                }
            }
            artwork.append({kind, poster});
        }
        image = image.nextSiblingElement("image");
    }
    return artwork;
}

} // namespace kodi
} // namespace mediaelch
