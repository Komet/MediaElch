#pragma once

#include "cli/common.h"
#include "settings/DirectorySettings.h"

#include <QApplication>
#include <QCommandLineParser>

class Album;
class Artist;
class Concert;
class Movie;
class TableWriter;
class TvShow;

namespace mediaelch {
namespace cli {

struct ListConfig
{
    MediaType mediaType = MediaType::All;
    bool reload = false;
};

void printMovie(TableWriter& table, Movie& movie);
void printConcert(TableWriter& table, Concert& concert);
void printArtist(TableWriter& table, Artist& album);
void printAlbum(TableWriter& table, Album& album);

void listMovies(const DirectorySettings& directories);
void listConcerts(const DirectorySettings& directories);
void listMusic(const DirectorySettings& directories);
void listTvShows(const DirectorySettings& directories);

void listEntries(ListConfig config, const DirectorySettings& directories);

int list(QApplication& app, QCommandLineParser& parser, const DirectorySettings& directories);

} // namespace cli
} // namespace mediaelch
