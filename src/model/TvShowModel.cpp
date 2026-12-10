#include "model/TvShowModel.h"

#include <QPainter>
#include <QtGui>

#include "globals/Globals.h"
#include "globals/Helper.h"
#include "log/Log.h"
#include "model/MediaStatusColumn.h"
#include "model/tv_show/EpisodeModelItem.h"
#include "model/tv_show/SeasonModelItem.h"
#include "model/tv_show/TvShowModelItem.h"

TvShowModel::TvShowModel(QObject* parent) : QAbstractItemModel(parent)
{
    m_icons.insert(TvShowRoles::HasPoster, {});
    m_icons.insert(TvShowRoles::HasFanart, {});
    m_icons.insert(TvShowRoles::HasExtraFanart, {});
    m_icons.insert(TvShowRoles::HasThumb, {});
    m_icons.insert(TvShowRoles::HasLogo, {});
    m_icons.insert(TvShowRoles::HasClearArt, {});
    m_icons.insert(TvShowRoles::HasCharacterArt, {});
    m_icons.insert(TvShowRoles::HasBanner, {});

    m_icons[TvShowRoles::HasPoster].insert(false, iconWithMediaStatusColor("viewimage", MediaStatusState::RED));
    m_icons[TvShowRoles::HasPoster].insert(true, iconWithMediaStatusColor("viewimage", MediaStatusState::GREEN));

    m_icons[TvShowRoles::HasFanart].insert(false, iconWithMediaStatusColor("tool_imageeffects", MediaStatusState::RED));
    m_icons[TvShowRoles::HasFanart].insert(
        true, iconWithMediaStatusColor("tool_imageeffects", MediaStatusState::GREEN));

    m_icons[TvShowRoles::HasExtraFanart].insert(
        false, iconWithMediaStatusColor("media-album-cover", MediaStatusState::RED));
    m_icons[TvShowRoles::HasExtraFanart].insert(
        true, iconWithMediaStatusColor("media-album-cover", MediaStatusState::GREEN));

    m_icons[TvShowRoles::HasThumb].insert(false, iconWithMediaStatusColor("viewimage", MediaStatusState::RED));
    m_icons[TvShowRoles::HasThumb].insert(true, iconWithMediaStatusColor("viewimage", MediaStatusState::GREEN));

    m_icons[TvShowRoles::HasLogo].insert(false, iconWithMediaStatusColor("filmgrain", MediaStatusState::RED));
    m_icons[TvShowRoles::HasLogo].insert(true, iconWithMediaStatusColor("filmgrain", MediaStatusState::GREEN));

    m_icons[TvShowRoles::HasClearArt].insert(
        false, iconWithMediaStatusColor("tools-media-optical-burn-image", MediaStatusState::RED));
    m_icons[TvShowRoles::HasClearArt].insert(
        true, iconWithMediaStatusColor("tools-media-optical-burn-image", MediaStatusState::GREEN));

    m_icons[TvShowRoles::HasCharacterArt].insert(
        false, iconWithMediaStatusColor("edit-image-face-show", MediaStatusState::RED));
    m_icons[TvShowRoles::HasCharacterArt].insert(
        true, iconWithMediaStatusColor("edit-image-face-show", MediaStatusState::GREEN));

    m_icons[TvShowRoles::HasBanner].insert(false, iconWithMediaStatusColor("insert-image", MediaStatusState::RED));
    m_icons[TvShowRoles::HasBanner].insert(true, iconWithMediaStatusColor("insert-image", MediaStatusState::GREEN));
}

int TvShowModel::columnCount(const QModelIndex& parent) const
{
    Q_UNUSED(parent);
    return qsizetype_to_int(m_icons.size() + 1);
}

QVariant TvShowModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid()) {
        // root element: no data
        return {};
    }

    const TvShowBaseModelItem& item = getItem(index);

    if (index.column() != 0) { // column 0 => text
        if (role == Qt::DecorationRole) {
            int detail = 0;
            int iconRole = 0;
            switch (index.column()) {
            case 1: detail = 102; iconRole = TvShowRoles::HasPoster; break;
            case 2: detail = 104; iconRole = TvShowRoles::HasFanart; break;
            case 3: detail = 103; iconRole = TvShowRoles::HasExtraFanart; break;
            case 4: detail = 106; iconRole = TvShowRoles::HasThumb; break;
            case 5: detail = 105; iconRole = TvShowRoles::HasLogo; break;
            case 6: detail = 107; iconRole = TvShowRoles::HasClearArt; break;
            case 7: detail = 108; iconRole = TvShowRoles::HasCharacterArt; break;
            case 8: detail = 101; iconRole = TvShowRoles::HasBanner; break;
            }
            const QVariant value = item.data(detail);
            if (value.isValid()) {
                return m_icons.value(iconRole).value(value.toBool());
            }
        } else if (role == Qt::ToolTipRole) {
            switch (index.column()) {
            case 1: return tr("Poster");
            case 2: return tr("Fanart");
            case 3: return tr("Extra Fanarts");
            case 4: return tr("Thumb");
            case 5: return tr("Logo");
            case 6: return tr("Clear Art");
            case 7: return tr("Character Art");
            case 8: return tr("Banner");
            }
        }
        return {};
    }

    // column => 0

    if (role == Qt::DisplayRole) {
        return helper::appendArticle(item.data(0).toString());
    }
    if (role == Qt::SizeHintRole) {
        return QSize(0, (item.type() == TvShowType::TvShow) ? 44 : (item.type() == TvShowType::Season) ? 26 : 22);
    }
    if (role == TvShowRoles::EpisodeCount && item.type() == TvShowType::TvShow) {
        return item.data(1);
    }

    if (role == TvShowRoles::SortTitleRole && item.type() == TvShowType::TvShow) {
        // Sort title or the "normalized" title if the former does not exist.
        QString sortTitle = item.data(static_cast<int>(TvShowModelItem::Columns::SortTitle)).toString();
        if (sortTitle.isEmpty()) {
            const QString title = item.data(static_cast<int>(TvShowModelItem::Columns::Title)).toString();
            return helper::appendArticle(title);
        }
        return sortTitle;
    }

    switch (role) {
    // TODO: Use TvShowModelItem::Columns instead of magic numbers.
    case TvShowRoles::Type: return static_cast<int>(item.type());
    case TvShowRoles::HasChanged: return item.data(2);
    case TvShowRoles::IsNew: return item.data(3);
    case TvShowRoles::SyncNeeded: return item.data(4);
    case TvShowRoles::HasBanner: return item.data(101);
    case TvShowRoles::HasPoster: return item.data(102);
    case TvShowRoles::HasExtraFanart: return item.data(103);
    case TvShowRoles::HasFanart: return item.data(104);
    case TvShowRoles::HasLogo: return item.data(105);
    case TvShowRoles::HasThumb: return item.data(106);
    case TvShowRoles::HasClearArt: return item.data(107);
    case TvShowRoles::HasCharacterArt: return item.data(108);
    case TvShowRoles::MissingEpisodes: return item.data(109);
    case TvShowRoles::LogoPath: return item.data(110);
    case TvShowRoles::FilePath:
        if (item.type() == TvShowType::Episode) {
            const auto* episode = dynamic_cast<const EpisodeModelItem*>(&item);
            if (episode != nullptr && !episode->tvShowEpisode()->files().isEmpty()) {
                return episode->tvShowEpisode()->files().first().toString();
            }
        }
        if (item.type() == TvShowType::TvShow) {
            return item.tvShow()->dir().toString();
        }
        break;
    case TvShowRoles::HasDummyEpisodes:
        if (item.type() == TvShowType::Season) {
            const auto* season = dynamic_cast<const SeasonModelItem*>(&item);
            if (season != nullptr && item.tvShow()->hasDummyEpisodes(season->seasonNumber())) {
                return true;
            }
        }
        break;
    }
    return {};
}

const TvShowBaseModelItem& TvShowModel::getItem(const QModelIndex& index) const
{
    if (index.isValid() && index.internalPointer() != nullptr) {
        return *static_cast<TvShowBaseModelItem*>(index.internalPointer());
    }
    return m_rootItem;
}

TvShowBaseModelItem& TvShowModel::getItem(const QModelIndex& index)
{
    if (index.isValid()) {
        auto* item = static_cast<TvShowBaseModelItem*>(index.internalPointer());
        if (item != nullptr) {
            return *item;
        }
    }
    return m_rootItem;
}

QModelIndex TvShowModel::index(int row, int column, const QModelIndex& parent) const
{
    const int c = columnCount(parent);
    if (row < 0 || column < 0 || column >= c) {
        return {};
    }

    if (parent.isValid() && parent.column() != 0) {
        // non-root item. Only the first column should have children
        return {};
    }

    TvShowBaseModelItem* childItem = getItem(parent).child(row);
    if (childItem != nullptr) {
        return createIndex(row, column, childItem);
    }
    return {};
}

void TvShowModel::appendShow(TvShow* show)
{
    const int size = qsizetype_to_int(m_rootItem.shows().size());

    beginInsertRows(QModelIndex{}, size, size);
    {
        TvShowModelItem* showItem = m_rootItem.appendShow(show);

        connect(showItem, &TvShowModelItem::sigChanged, this, &TvShowModel::onSigChanged);
        connect(show, &TvShow::sigChanged, this, &TvShowModel::onShowChanged);

        QMap<SeasonNumber, SeasonModelItem*> seasonItems;
        for (TvShowEpisode* episode : show->episodes()) {
            if (!seasonItems.contains(episode->seasonNumber())) {
                seasonItems.insert(episode->seasonNumber(),
                    showItem->appendSeason(episode->seasonNumber(), episode->seasonString(), show));
            }
            seasonItems.value(episode->seasonNumber())->appendEpisode(episode);
        }
    }
    endInsertRows();
}

bool TvShowModel::removeShow(TvShow* show)
{
    TvShowModelItem* showModel = findModelForShow(show);
    if (showModel == nullptr) {
        return false;
    }

    return removeRow(showModel->indexInParent(), QModelIndex{});
}

bool TvShowModel::updateShow(TvShow* show)
{
    TvShowModelItem* showModel = findModelForShow(show);
    if (showModel == nullptr) {
        return false;
    }

    /// \todo Only remove seasons and re-add them. Or better: in-depth merge.
    removeRow(showModel->indexInParent(), QModelIndex{});
    appendShow(show);
    return true;
}

QModelIndex TvShowModel::parent(const QModelIndex& index) const
{
    if (!index.isValid()) {
        return {};
    }

    TvShowBaseModelItem* parentItem = getItem(index).parent();
    if (parentItem == nullptr || parentItem == &m_rootItem) {
        return {};
    }

    return createIndex(parentItem->indexInParent(), 0, parentItem);
}

bool TvShowModel::removeRows(int row, int count, const QModelIndex& parent)
{
    beginRemoveRows(parent, row, row + count - 1);
    const bool success = getItem(parent).removeChildren(row, count);
    endRemoveRows();

    return success;
}

int TvShowModel::rowCount(const QModelIndex& parent) const
{
    if (!parent.isValid()) {
        return m_rootItem.childCount();
    }
    if (parent.column() == 0) {
        // only the first column has children
        return getItem(parent).childCount();
    }
    return 0;
}

/// \brief Removes all children
void TvShowModel::clear()
{
    const int size = qsizetype_to_int(m_rootItem.shows().size());
    if (size > 0) {
        beginRemoveRows(QModelIndex(), 0, size - 1);
        m_rootItem.removeChildren(0, size);
        endRemoveRows();
    }
}

void TvShowModel::onSigChanged(TvShowModelItem* showItem, SeasonModelItem* seasonItem, EpisodeModelItem* episodeItem)
{
    const QModelIndex showIndex = index(showItem->indexInParent(), 0);
    const QModelIndex seasonIndex = index(seasonItem->indexInParent(), 0, showIndex);
    const QModelIndex modelIndex = index(episodeItem->indexInParent(), 0, seasonIndex);
    emit dataChanged(modelIndex, index(modelIndex.row(), columnCount(seasonIndex) - 1, seasonIndex));
}

void TvShowModel::onShowChanged(TvShow* show)
{
    if (!show->hasChanged()) {
        for (SeasonModelItem* season : show->modelItem()->seasons()) {
            season->invalidateArtworkCache();
        }
    }
    const QModelIndex modelIndex = index(show->modelItem()->indexInParent(), 0);

    // Season names may have changed
    const int count = rowCount(modelIndex);
    if (count > 0) {
        emit dataChanged(index(0, 0, modelIndex), index(count - 1, columnCount(modelIndex) - 1, modelIndex));
    }

    // Show itself may have changed
    emit dataChanged(modelIndex, index(modelIndex.row(), columnCount() - 1));
}

QVector<TvShow*> TvShowModel::tvShows()
{
    QVector<TvShow*> shows;
    for (auto* modelShow : m_rootItem.shows()) {
        shows.push_back(modelShow->tvShow());
    }
    return shows;
}

/// \brief Checks if there are new shows or episodes (shows or episodes where infoLoaded is false).
/// \return Number of new episodes and TV shows.
int TvShowModel::hasNewShowOrEpisode()
{
    int newShows = 0;
    for (TvShow* show : tvShows()) {
        if (!show->infoLoaded()) {
            ++newShows;
        }
        for (TvShowEpisode* episode : show->episodes()) {
            if (!episode->infoLoaded()) {
                ++newShows;
            }
        }
    }
    return newShows;
}

TvShowModelItem* TvShowModel::findModelForShow(TvShow* show)
{
    const auto found = std::find_if(m_rootItem.shows().cbegin(),
        m_rootItem.shows().cend(),
        [show](const TvShowModelItem* item) { return (item->tvShow() == show); });

    if (found == m_rootItem.shows().cend()) {
        return nullptr;
    }
    return *found;
}
