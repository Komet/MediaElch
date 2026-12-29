#pragma once

#include "data/Actor.h"
#include "media_center/KodiVersion.h"
#include "utils/Meta.h"

#include <QByteArray>
#include <QVector>
#include <QXmlStreamWriter>

class Ratings;
struct Poster;

namespace mediaelch {
namespace kodi {

class KodiXmlWriter
{
public:
    KodiXmlWriter(KodiVersion version) : m_version{std::move(version)} {};
    virtual ~KodiXmlWriter() = default;

    const KodiVersion& version() const { return m_version; }
    void addMediaelchGeneratorTag(QXmlStreamWriter& xml);

    void writeActors(QXmlStreamWriter& xml, const Actors& actors) const;

    bool writeThumbUrlsToNfo() const;
    void setWriteThumbUrlsToNfo(bool writeThumbUrlsToNfo);

protected:
    bool canWriteThumb(const Poster& poster, elch_ssize_t& bytesWritten) const;

private:
    KodiVersion m_version;
    bool m_writeThumbUrlsToNfo = true;
};

void writeRatings(QXmlStreamWriter& xml, const Ratings& ratings);

} // namespace kodi
} // namespace mediaelch
