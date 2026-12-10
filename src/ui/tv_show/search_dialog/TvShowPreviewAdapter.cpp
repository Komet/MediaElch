#include "ui/tv_show/search_dialog/TvShowPreviewAdapter.h"

#include "globals/Manager.h"
#include "scrapers/image/FanartTv.h"
#include "scrapers/tv_show/custom/CustomTvScraper.h"
#include "settings/Settings.h"

namespace mediaelch {

namespace {

class FanartPreviewJob : public worker::Job
{
public:
    FanartPreviewJob(scraper::ShowScrapeJob* showJob, Locale locale) :
        m_showJob{showJob}, m_locale{std::move(locale)}
    {
        m_showJob->setParent(this);
    }

    Poster poster() const { return m_poster; }

protected:
    bool doKill() override
    {
        if (m_started) {
            return false;
        }
        disconnect(m_showJob, nullptr, this, nullptr);
        return true;
    }

    void doStart() override
    {
        if (isFinished()) {
            return;
        }
        m_started = true;
        connect(m_showJob, &scraper::ShowScrapeJob::loadFinished, this, [this](scraper::ShowScrapeJob* job) {
            if (job->hasError()) {
                setError(job->errorCode());
                setErrorString(job->errorString());
                setErrorText(job->errorText());
                emitFinished();
                return;
            }
            if (!job->tvShow().tvdbId().isValid()) {
                emitFinished();
                return;
            }
            auto* fanart = Manager::instance()->fanartTv();
            connect(fanart, &scraper::ImageProvider::sigTvShowImagesLoaded, this,
                [this](TvShow* show, const QMap<ImageType, QVector<Poster>>& images) {
                    if (show != &m_showJob->tvShow() || isFinished()) {
                        return;
                    }
                    const auto posters = images.value(ImageType::TvShowPoster);
                    if (!posters.isEmpty()) {
                        m_poster = posters.first();
                    }
                    emitFinished();
                });
            fanart->tvShowImages(&job->tvShow(), job->tvShow().tvdbId(), {ImageType::TvShowPoster}, m_locale);
        });
        m_showJob->start();
    }

private:
    scraper::ShowScrapeJob* m_showJob;
    Locale m_locale;
    Poster m_poster;
    bool m_started = false;
};

} // namespace

TvShowPreviewAdapter::~TvShowPreviewAdapter() = default;

Poster TvShowPreviewAdapter::poster()
{
    MediaElch_Expects(m_scrapeJob != nullptr);
    if (auto* fanartJob = dynamic_cast<FanartPreviewJob*>(m_previewJob.data())) {
        const Poster preferred = fanartJob->poster();
        if (!preferred.originalUrl.isEmpty()) {
            return preferred;
        }
    }
    return m_scrapeJob->tvShow().posters().isEmpty() ? Poster{} : m_scrapeJob->tvShow().posters().first();
}

std::unique_ptr<ScrapePreview::JobAdapter>
TvShowPreviewAdapter::createFor(scraper::TvScraper* scraper, scraper::ShowIdentifier id, Locale locale)
{
    scraper::ShowScrapeJob::Config config;
    config.identifier = std::move(id);
    config.locale = locale;
    config.details = {ShowScraperInfo::Title, ShowScraperInfo::Overview, ShowScraperInfo::Poster};

    scraper::ShowScrapeJob* job = scraper->loadShow(config);
    worker::Job* previewJob = job;
    if (dynamic_cast<scraper::CustomTvScraper*>(scraper) != nullptr
        && Settings::instance()->customTvScraperShow().value(ShowScraperInfo::Poster) == scraper::FanartTv::ID) {
        previewJob = new FanartPreviewJob(job, std::move(locale));
    }
    return std::make_unique<TvShowPreviewAdapter>(job, previewJob);
}

} // namespace mediaelch
