#include "model/tv_show/EpisodeModelItem.h"

#include <QApplication>
#include <QStringList>

#include "data/tv_show/TvShow.h"
#include "data/tv_show/TvShowEpisode.h"
#include "globals/Globals.h"
#include "globals/Manager.h"
#include "media_center/MediaCenterInterface.h"
#include "model/tv_show/SeasonModelItem.h"

EpisodeModelItem::~EpisodeModelItem() = default;

TvShowBaseModelItem* EpisodeModelItem::parent() const
{
    return &m_parentItem;
}

/// \brief Get the item's index in its parent item.
int EpisodeModelItem::indexInParent() const
{
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
    return qsizetype_to_int(m_parentItem.episodes().indexOf(const_cast<EpisodeModelItem*>(this)));
}

TvShow* EpisodeModelItem::tvShow()
{
    if (m_tvShowEpisode == nullptr) {
        return nullptr;
    }
    return m_tvShowEpisode->tvShow();
}

const TvShow* EpisodeModelItem::tvShow() const
{
    if (m_tvShowEpisode == nullptr) {
        return nullptr;
    }
    return m_tvShowEpisode->tvShow();
}
TvShowType EpisodeModelItem::type() const
{
    return TvShowType::Episode;
}

void EpisodeModelItem::setTvShowEpisode(TvShowEpisode* episode)
{
    if (m_tvShowEpisode != nullptr) {
        disconnect(m_tvShowEpisode, nullptr, this, nullptr);
    }
    m_tvShowEpisode = episode;
    refreshArtworkCache();
    if (episode != nullptr) {
        connect(episode, &TvShowEpisode::sigChanged, this, [this]() {
            if (!m_tvShowEpisode->hasChanged()) {
                refreshArtworkCache();
            }
        });
    }
}

void EpisodeModelItem::refreshArtworkCache()
{
    m_hasDiskThumbnail = m_tvShowEpisode != nullptr
                         && !Manager::instance()->mediaCenterInterfaceTvShow()
                                 ->imageFileName(m_tvShowEpisode, ImageType::TvShowEpisodeThumb)
                                 .isEmpty();
}

TvShowEpisode* EpisodeModelItem::tvShowEpisode()
{
    return m_tvShowEpisode;
}

const TvShowEpisode* EpisodeModelItem::tvShowEpisode() const
{
    return m_tvShowEpisode;
}

QVariant EpisodeModelItem::data(int column) const
{
    if (m_tvShowEpisode == nullptr) {
        return QVariant{};
    }

    switch (column) {
    case 4: return m_tvShowEpisode->syncNeeded();
    case 3: return !m_tvShowEpisode->infoLoaded();
    case 2: return m_tvShowEpisode->hasChanged();
    case 106:
        if (m_tvShowEpisode->thumbnailImageChanged()) {
            return !m_tvShowEpisode->thumbnailImage().isEmpty();
        }
        if (m_tvShowEpisode->imagesToRemove().contains(ImageType::TvShowEpisodeThumb)) {
            return false;
        }
        return m_hasDiskThumbnail;
    case 101:
    case 102:
    case 103:
    case 104:
    case 105:
    case 107:
    case 108: return {};
    default: return m_tvShowEpisode->completeEpisodeName();
    }
}
