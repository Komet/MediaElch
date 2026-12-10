#pragma once

#include "data/tv_show/TvShow.h"
#include "network/DownloadManager.h"

#include <QLabel>
#include <QMovie>
#include <QPointer>
#include <QTableWidgetItem>
#include <QWidget>

namespace Ui {
class TvShowWidgetTvShow;
}

class TvShowWidgetTvShow : public QWidget
{
    Q_OBJECT

public:
    explicit TvShowWidgetTvShow(QWidget* parent = nullptr);
    ~TvShowWidgetTvShow() override;
    void setTvShow(TvShow* show);
    void updateTvShowInfo();

public slots:
    void onSetEnabled(bool enabled);
    void onClear();
    void onSaveInformation();
    void onStartScraperSearch();
    void setBigWindow(bool bigWindow);

signals:
    void sigSetActionSearchEnabled(bool, MainWidgets);
    void sigSetActionSaveEnabled(bool, MainWidgets);
    void sigDownloadsStarted(QString, int);
    void sigDownloadsProgress(int, int, int);
    void sigDownloadsFinished(int);

protected:
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void onAddGenre(QString genre);
    void onRemoveGenre(QString removeGenre);
    void onAddTag(QString tag);
    void onRemoveTag(QString tag);
    void onAddActor();
    void onRemoveActor();
    void onInfoLoadDone(TvShow* show, QSet<ShowScraperInfo> details, mediaelch::Locale locale, bool success);
    void onLoadDone(TvShow* show, QMap<ImageType, QVector<Poster>> posters);

    void onChooseImage();
    void onDeleteImage();
    void onImageDropped(ImageType imageType, QUrl imageUrl);

    void onPosterDownloadFinished(DownloadManagerElement elem);
    void onDownloadsFinished(TvShow* show);
    void onDownloadsLeft(int left, DownloadManagerElement elem);
    void onActorChanged();
    void onChangeActorImage();
    void onRevertChanges();
    void onArtPageOne();
    void onArtPageTwo();
    void onDownloadTune();

    void onTitleChange(QString text);
    void onSortTitleChange(QString text);
    void onOriginalTitleChange(QString text);
    void onImdbIdChange(QString text);
    void onTmdbIdChange(QString text);
    void onTvdbIdChange(QString text);
    void onTvMazeIdChange(QString text);
    void onStatusChange(int index);
    void onCertificationChange(QString text);
    void onUserRatingChange(double value);
    void onTop250Change(int value);
    void onFirstAiredChange(QDate date);
    void onStudioChange(QString studios);
    void onOverviewChange();
    void onActorEdited(QTableWidgetItem* item);
    void onRuntimeChange(int runtime);

    void onRemoveExtraFanart(QString file);
    void onRemoveExtraFanart(QByteArray image);
    void onAddExtraFanart();
    void onExtraFanartDropped(QVector<QUrl> imageUrls);

    void onImdbIdOpen();
    void onTmdbIdOpen();
    void onTvMazeIdOpen();

    void onShowScraperProgress(TvShow* show, int current, int max);

private:
    Ui::TvShowWidgetTvShow* ui;
    QPointer<TvShow> m_show;
    QSet<TvShow*> m_pendingArtworkShows;
    QLabel* m_savingWidget;
    QMovie* m_loadingMovie;
    DownloadManager* m_imageDownloadManager;
    void updateImages(QSet<ImageType> images);
};
