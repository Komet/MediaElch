#include "model/tv_show/SeasonModelItem.h"

#include "data/tv_show/TvShow.h"
#include "data/tv_show/TvShowEpisode.h"
#include "globals/Globals.h"
#include "globals/Manager.h"
#include "media_center/MediaCenterInterface.h"
#include "model/tv_show/EpisodeModelItem.h"
#include "model/tv_show/TvShowModelItem.h"

#include <QApplication>
#include <QStringList>

SeasonModelItem::~SeasonModelItem()
{
    qDeleteAll(m_children);
}

TvShowBaseModelItem* SeasonModelItem::child(int number) const
{
    return episodeAtIndex(number);
}

int SeasonModelItem::childCount() const
{
    return qsizetype_to_int(m_children.size());
}

/// \brief Returns a child or nullptr
/// \param number Child index
EpisodeModelItem* SeasonModelItem::episodeAtIndex(int number) const
{
    if (number < 0 || number >= m_children.size()) {
        return nullptr;
    }
    return m_children.at(number);
}

const QList<EpisodeModelItem*>& SeasonModelItem::episodes() const
{
    return m_children;
}

/// \brief Get the item's index in its parent item.
int SeasonModelItem::indexInParent() const
{
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
    return qsizetype_to_int(m_parentItem.seasons().indexOf(const_cast<SeasonModelItem*>(this)));
}

/// \brief Appends an episode to this model.
/// \return Constructed child item
EpisodeModelItem* SeasonModelItem::appendEpisode(TvShowEpisode* episode)
{
    auto* item = new EpisodeModelItem(*this);
    item->setTvShowEpisode(episode);
    episode->setModelItem(item);
    m_children.append(item);
    connect(episode, &TvShowEpisode::sigChanged, this, &SeasonModelItem::onTvShowEpisodeChanged, Qt::UniqueConnection);
    return item;
}


TvShowBaseModelItem* SeasonModelItem::parent() const
{
    return &m_parentItem;
}

bool SeasonModelItem::removeChildren(int position, int count)
{
    if (position < 0 || position + count > m_children.size()) {
        return false;
    }

    for (int row = 0; row < count; ++row) {
        m_children.takeAt(position)->deleteLater();
    }

    return true;
}

void SeasonModelItem::setTvShow(TvShow* show)
{
    m_tvShow = show;
    invalidateArtworkCache();
}

void SeasonModelItem::setSeason(QString season)
{
    m_season = std::move(season);
}

void SeasonModelItem::setSeasonNumber(SeasonNumber seasonNumber)
{
    m_seasonNumber = seasonNumber;
    m_diskArtwork.clear();
}

void SeasonModelItem::invalidateArtworkCache()
{
    m_diskArtwork.clear();
    if (m_tvShow == nullptr || m_seasonNumber == SeasonNumber::NoSeason) {
        return;
    }
    const QHash<int, ImageType> types{{101, ImageType::TvShowSeasonBanner},
        {102, ImageType::TvShowSeasonPoster}, {104, ImageType::TvShowSeasonBackdrop}, {106, ImageType::TvShowSeasonThumb}};
    for (auto it = types.cbegin(); it != types.cend(); ++it) {
        m_diskArtwork.insert(it.key(),
            !Manager::instance()->mediaCenterInterfaceTvShow()->imageFileName(m_tvShow, it.value(), m_seasonNumber).isEmpty());
    }
}

TvShow* SeasonModelItem::tvShow()
{
    return m_tvShow;
}

const TvShow* SeasonModelItem::tvShow() const
{
    return m_tvShow;
}

QString SeasonModelItem::season() const
{
    return m_season;
}

SeasonNumber SeasonModelItem::seasonNumber() const
{
    return m_seasonNumber;
}

TvShowType SeasonModelItem::type() const
{
    return TvShowType::Season;
}

void SeasonModelItem::onTvShowEpisodeChanged(TvShowEpisode* episode)
{
    emit sigEpisodeChanged(this, episode->modelItem());
}

QVariant SeasonModelItem::data(int column) const
{
    // todo: magic numbers (columns)
    if (m_tvShow == nullptr || m_seasonNumber == SeasonNumber::NoSeason) {
        return QVariant{};
    }

    switch (column) {
    case 0: {
        if (m_tvShow->seasonNameMappings().contains(m_seasonNumber)) {
            return tr("Season %1 - %2").arg(m_season, m_tvShow->seasonNameMappings().value(m_seasonNumber));
        }
        return tr("Season %1").arg(m_season);
    }
    case 1: return m_tvShow->episodeCount();
    case 2: return m_tvShow->hasChanged();
    case 3: {
        bool conversionOk = false;
        SeasonNumber season = SeasonNumber(m_season.toInt(&conversionOk));
        return conversionOk && m_tvShow->hasNewEpisodesInSeason(season);
    }
    case 4: return m_tvShow->syncNeeded();
    case 101:
    case 102:
    case 104:
    case 106: {
        const ImageType type = column == 101 ? ImageType::TvShowSeasonBanner
                               : column == 102 ? ImageType::TvShowSeasonPoster
                               : column == 104 ? ImageType::TvShowSeasonBackdrop
                                               : ImageType::TvShowSeasonThumb;
        if (m_tvShow->seasonImageHasChanged(m_seasonNumber, type)) {
            return !m_tvShow->seasonImage(m_seasonNumber, type).isEmpty();
        }
        if (m_tvShow->imagesToRemove().value(type).contains(m_seasonNumber)) {
            return false;
        }
        return m_diskArtwork.value(column);
    }
    }

    return {};
}
