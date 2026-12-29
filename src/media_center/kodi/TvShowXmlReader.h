#pragma once

#include "data/Poster.h"
#include "utils/Meta.h"

#include <QDomDocument>
#include <QString>

class TvShow;

namespace mediaelch {
namespace kodi {

class TvShowXmlReader
{
public:
    explicit TvShowXmlReader(TvShow& tvShow);
    ELCH_NODISCARD bool parseNfoDom(QDomDocument domDoc);

private:
    void showThumb(const QDomElement& element);
    void addShowThumb(Poster poster);
    void showFanartThumb(const QDomElement& element, QString thumbUrl);

    TvShow& m_show;
};

} // namespace kodi
} // namespace mediaelch
