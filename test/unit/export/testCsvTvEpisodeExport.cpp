#include "test/test_helpers.h"

#include "export/CsvExport.h"

#include "data/Actor.h"
#include "data/tv_show/TvShow.h"
#include "data/tv_show/TvShowEpisode.h"

#include <QString>
#include <QTextStream>

using namespace mediaelch;

TEST_CASE("Episode CSV keeps dates, credits and actors in separate columns", "[export][csv]")
{
    TvShow show;
    show.setTitle("Example Show");

    TvShowEpisode episode;
    episode.setTitle("Pilot");
    episode.setSeason(SeasonNumber(1));
    episode.setEpisode(EpisodeNumber(2));
    episode.setFirstAired(QDate(2020, 2, 4));
    episode.setWriters({"Writer A", "Writer B"});
    episode.setDirectors({"Director"});

    Actor actor;
    actor.name = "Example Actor";
    actor.role = "Lead";
    episode.addActor(actor);
    show.addEpisode(&episode);

    TvShow emptyShow;

    QString output;
    QTextStream stream(&output);

    using F = CsvTvEpisodeExport::Field;
    CsvTvEpisodeExport csv(stream,
        {F::Type,
            F::ShowTitle,
            F::EpisodeTitle,
            F::EpisodeSeason,
            F::EpisodeNumber,
            F::EpisodeFirstAired,
            F::EpisodeWriters,
            F::EpisodeDirectors,
            F::EpisodeActors});

    int progress = 0;
    csv.exportEpisodes({&emptyShow, &show}, [&]() { ++progress; });
    stream.flush();

    CHECK(progress == 2); // Progress is per show, including shows without episodes.
    CHECK(output
          == "type\tshow_title\tepisode_title\tepisode_season\tepisode_number\tepisode_first_aired\t"
             "episode_writers\tepisode_directors\tepisode_actors\n"
             "episode\tExample Show\tPilot\t1\t2\t2020-02-04\tWriter A, Writer B\tDirector\t"
             "Example Actor (Lead)\n");
}
