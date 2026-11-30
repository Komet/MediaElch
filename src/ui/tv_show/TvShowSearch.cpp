#include "TvShowSearch.h"
#include "ui_TvShowSearch.h"

#include "globals/Manager.h"
#include "settings/Settings.h"
#include "ui/small_widgets/MyCheckBox.h"
#include "utils/Math.h"

using namespace mediaelch::scraper;

TvShowSearch::TvShowSearch(QWidget* parent) : QDialog(parent), ui(new Ui::TvShowSearch)
{
    ui->setupUi(this);

#ifdef Q_OS_MACOS
    setWindowFlags((windowFlags() & ~Qt::WindowType_Mask) | Qt::Sheet);
#else
    setWindowFlags((windowFlags() & ~Qt::WindowType_Mask) | Qt::Dialog);
#endif

    connect(ui->buttonClose, &QAbstractButton::clicked, this, &QDialog::reject);
    connect(ui->buttonScrape, &QAbstractButton::clicked, this, &QDialog::accept);
    connect(ui->tvShowSearchWidget, &TvShowSearchWidget::sigResultClicked, this, &QDialog::accept);
}

TvShowSearch::~TvShowSearch()
{
    delete ui;
}

int TvShowSearch::execWithSearch(QString searchString, TmdbId tmdbId)
{
    QSize newSize;
    newSize.setHeight(qMax(400, parentWidget()->size().height() - 200));
    newSize.setWidth(mediaelch::math::clamp(640, 840, parentWidget()->size().width() - 380));
    resize(newSize);

    ui->tvShowSearchWidget->search(searchString, tmdbId);
    return exec();
}

void TvShowSearch::setSearchType(TvShowType type)
{
    ui->tvShowSearchWidget->setSearchType(type);
}

QString TvShowSearch::showIdentifier()
{
    return ui->tvShowSearchWidget->showIdentifier();
}

mediaelch::scraper::TvScraper* TvShowSearch::scraper()
{
    return ui->tvShowSearchWidget->scraper();
}

SeasonOrder TvShowSearch::seasonOrder() const
{
    return ui->tvShowSearchWidget->seasonOrder();
}

const mediaelch::Locale& TvShowSearch::scraperLocale() const
{
    return ui->tvShowSearchWidget->scraperLocale();
}

const QSet<ShowScraperInfo>& TvShowSearch::showDetailsToLoad() const
{
    return ui->tvShowSearchWidget->showDetailsToLoad();
}

const QSet<EpisodeScraperInfo>& TvShowSearch::episodeDetailsToLoad() const
{
    return ui->tvShowSearchWidget->episodeDetailsToLoad();
}

TvShowUpdateType TvShowSearch::updateType() const
{
    return ui->tvShowSearchWidget->updateType();
}
