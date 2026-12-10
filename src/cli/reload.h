#pragma once

#include "cli/common.h"
#include "settings/DirectorySettings.h"

#include <QApplication>
#include <QCommandLineParser>

namespace mediaelch {
namespace cli {

struct ReloadConfig
{
    MediaType mediaType = MediaType::All;
};

void reloadMovies(const DirectorySettings& directories);
void reloadTvShows(const DirectorySettings& directories);
void reloadConcerts(const DirectorySettings& directories);
void reloadMusic(const DirectorySettings& directories);

void reloadEntries(ReloadConfig config, const DirectorySettings& directories);

int reload(QApplication& app, QCommandLineParser& parser, const DirectorySettings& directories);

} // namespace cli
} // namespace mediaelch
