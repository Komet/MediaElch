#pragma once

#include "data/Poster.h"
#include "data/tv_show/EpisodeNumber.h"
#include "data/tv_show/SeasonNumber.h"
#include "globals/Globals.h"
#include "network/NetworkManager.h"
#include "scrapers/ScraperResult.h"
#include "scrapers/image/ImageProvider.h"
#include "settings/Settings.h"

#include <QDialog>
#include <QLabel>
#include <QNetworkReply>
#include <QResizeEvent>
#include <QTableWidgetItem>
#include <QUrl>
#include <QWidget>

namespace Ui {
class ImageDialog;
}

class Album;
class Artist;
class Concert;
class ImageLabel;
class Movie;
class TvShow;
class TvShowEpisode;

class ImageDialogConfiguration
{
public:
    explicit ImageDialogConfiguration(Settings& settings);

    void init();

    ELCH_NODISCARD QSize dialogSize();
    void setDialogSize(QSize size);

    ELCH_NODISCARD QPoint dialogPosition();
    void setDialogPosition(QPoint position);

    ELCH_NODISCARD int previewSize(ImageType type);
    void setPreviewSize(ImageType type, int size);

private:
    Settings& m_settings;
};

/// Displays a set of images
class ImageDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ImageDialog(Settings& settings, QWidget* parent = nullptr);
    ~ImageDialog() override;

public:
    void setDefaultDownloads(QVector<Poster> downloads);
    /// \brief Return the URL of the last clicked image
    QUrl imageUrl();
    /// \brief Return the URLs of the selected images
    QVector<QUrl> imageUrls();
    void setItemType(ItemType type);
    void setMultiSelection(const bool& enable);
    void setMovie(Movie* movie);
    void setConcert(Concert* concert);
    void setTvShow(TvShow* show);
    void setSeason(SeasonNumber season);
    void setTvShowEpisode(TvShowEpisode* episode);
    void setArtist(Artist* artist);
    void setAlbum(Album* album);
    /// \brief Cancels the current download and clears the download queue
    void cancelDownloads();

public slots:
    void accept() override;
    void reject() override;
    int execWithType(ImageType type);

protected:
    void resizeEvent(QResizeEvent* event) override;

private slots:
    /// \brief Called when a download has finished
    /// \details Renders the table and displays the downloaded image and starts the next download
    void downloadFinished();
    void startNextDownload();
    void imageClicked(int row, int col);
    void chooseLocalImage();
    void onImageDropped(QUrl url);
    void onPreviewSizeChange(int value);
    void onZoomIn();
    void onZoomOut();
    /// \brief Tells the current provider to search
    /// \param onlyFirstResult If true, the results are limited to one.
    void onSearch(bool onlyFirstResult = false);
    /// \brief Alias for onSearch(false). Used for signal/slot connection
    void onSearchWithAllResults();
    void onProviderChanged(int index);
    void onLanguageChanged(int index);
    void onSearchFinished(QVector<ScraperSearchResult> results, mediaelch::ScraperError error);
    void onResultClicked(QTableWidgetItem* item);
    void onProviderImagesLoaded(QVector<Poster> images, mediaelch::ScraperError error);
    void onImageClosed(const QString& url);
    void updateSourceLink();

private:
    Ui::ImageDialog* ui;
    Settings& m_settings;
    ImageDialogConfiguration m_config;

    struct DownloadElement
    {
        QUrl thumbUrl;
        QUrl originalUrl;
        QPixmap pixmap;
        QPixmap scaledPixmap;
        bool downloaded = false;
        ImageLabel* cellWidget = nullptr;
        QSize resolution;
        QString hint;
    };

    struct DataRole
    {
        constexpr static int providerPointer = Qt::UserRole;
        constexpr static int isDefaultProvider = Qt::UserRole + 1;
    };

    mediaelch::network::NetworkManager m_network;
    int m_currentDownloadIndex = 0;
    QNetworkReply* m_currentDownloadReply{nullptr};
    QVector<DownloadElement> m_elements;
    QUrl m_imageUrl;
    QVector<QUrl> m_imageUrls;
    QString m_initialSearchTerm;
    ImageType m_type{ImageType::None};
    QVector<mediaelch::scraper::ImageProvider*> m_providers;
    Concert* m_concert{nullptr};
    Movie* m_movie{nullptr};
    TvShow* m_tvShow{nullptr};
    TvShowEpisode* m_tvShowEpisode{nullptr};
    ItemType m_itemType = ItemType::Movie;
    QVector<Poster> m_defaultElements;
    mediaelch::scraper::ImageProvider* m_currentProvider{nullptr};
    SeasonNumber m_season;
    EpisodeNumber m_episode;
    bool m_multiSelection{false};
    Artist* m_artist{nullptr};
    Album* m_album{nullptr};

private:
    void setAndStartDownloads(const QVector<Poster>& downloads);

    mediaelch::network::NetworkManager* network();
    void setupProviderCombo();
    void resizeAndReposition();
    void renderTable();
    int calcColumnCount();
    int getColumnWidth();
    /// \brief Triggers loading of images from the current provider
    void loadImagesFromProvider(QString id);
    /// \brief Clears the dialogs contents and cancels outstanding downloads
    void clearSearch();
    QString formatSearchText(const QString& text);

    void showError(const QString& message);
    void showSuccess(const QString& message);

    bool hasDefaultImages() const { return !m_defaultElements.isEmpty(); }
    bool hasImageProvider() const { return !m_providers.isEmpty(); }
};
