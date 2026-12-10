#include "cli/reload.h"

#include "file_search/movie/MovieFileSearcher.h"
#include "globals/Manager.h"

#include <iostream>

namespace mediaelch {
namespace cli {

void reloadMovies(const DirectorySettings& directories)
{
    Manager::instance()->movieFileSearcher()->setMovieDirectories(directories.movieDirectories());
    Manager::instance()->movieFileSearcher()->reload(true);
    std::cout << "Movies reloaded." << '\n';
}

void reloadTvShows(const DirectorySettings& directories)
{
    Manager::instance()->tvShowFileSearcher()->setTvShowDirectories(directories.tvShowDirectories());
    // The global TvShowFilesWidget instance is set in its constructor...
    // TODO: Don't implicitly expect that it is instantiated somewhere.
    TvShowFilesWidget filesWidget;
    Manager::instance()->tvShowFileSearcher()->reload(true);
    std::cout << "Concerts reloaded." << '\n';
}

void reloadConcerts(const DirectorySettings& directories)
{
    Manager::instance()->concertFileSearcher()->setConcertDirectories(directories.concertDirectories());
    Manager::instance()->concertFileSearcher()->reload(true);
    std::cout << "Concerts reloaded." << '\n';
}

void reloadMusic(const DirectorySettings& directories)
{
    Manager::instance()->musicFileSearcher()->setMusicDirectories(directories.musicDirectories());
    Manager::instance()->musicFileSearcher()->reload(true);
    std::cout << "Music reloaded." << '\n';
}

void reloadEntries(ReloadConfig config, const DirectorySettings& directories)
{
    switch (config.mediaType) {
    case MediaType::Movie: reloadMovies(directories); break;
    case MediaType::TvShow: reloadTvShows(directories); break;
    case MediaType::Concert: reloadConcerts(directories); break;
    case MediaType::Music: reloadMusic(directories); break;
    case MediaType::All:
        reloadMovies(directories);
        reloadTvShows(directories);
        reloadConcerts(directories);
        reloadMusic(directories);
        break;
    case MediaType::Unknown: break;
    }
}

int reload(QApplication& app, QCommandLineParser& parser, const DirectorySettings& directories)
{
    parser.clearPositionalArguments();
    // re-add this command so that it appears when help is printed
    parser.addPositionalArgument("reload", "Reload all media entries from disc", "reload [reload_options]");

    QCommandLineOption typeOption(
        "type", R"(Media type. Either "all", "movie", "concert", "music" or "tvshow")", "mediatype", "all");

    parser.addOption(typeOption);
    parser.process(app);

    ReloadConfig config;
    config.mediaType = mediaTypeFromString(parser.value(typeOption));

    if (config.mediaType == MediaType::Unknown) {
        std::cerr << "Unknown media type: " << parser.value(typeOption).toStdString() << '\n';
        return 1;
    }

    reloadEntries(config, directories);

    return 1;
}


} // namespace cli

} // namespace mediaelch
