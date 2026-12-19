#pragma once

#include "data/Poster.h"

#include <QDomDocument>
#include <QVector>
#include <QXmlStreamWriter>

namespace mediaelch {
namespace kodi {

enum class ArtworkKind
{
    MoviePoster,
    MovieBackdrop,
    TvShowPoster,
    TvShowBanner,
    TvShowSeasonPoster,
    TvShowSeasonBanner,
    TvShowBackdrop
};

struct ArtworkEntry
{
    ArtworkKind kind;
    Poster poster;
};

void writeArtworkSupplement(QXmlStreamWriter& xml, const QVector<ArtworkEntry>& artwork);
QVector<ArtworkEntry> readArtworkSupplement(const QDomElement& mediaElement);

} // namespace kodi
} // namespace mediaelch
