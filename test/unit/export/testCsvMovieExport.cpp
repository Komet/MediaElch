#include "test/test_helpers.h"

#include "export/CsvExport.h"

#include "data/Actor.h"
#include "data/movie/Movie.h"

#include <QString>
#include <QTextStream>

using namespace mediaelch;

TEST_CASE("Movie CSV exports metadata and multiple streams in selected order", "[export][csv]")
{
    Movie movie;
    movie.setTitle("Alien; Extended");
    movie.setReleased(QDate(1979, 5, 25));
    movie.setRuntime(std::chrono::minutes(117));

    Rating imdbRating;
    imdbRating.source = "imdb";
    imdbRating.rating = 8.5;
    imdbRating.voteCount = 100;
    movie.ratings().addRating(imdbRating);

    Rating personalRating;
    personalRating.source = "personal";
    personalRating.rating = 9;
    personalRating.voteCount = 1;
    movie.ratings().addRating(personalRating);

    Actor actor;
    actor.name = "Sigourney Weaver";
    actor.role = "Ripley";
    movie.addActor(actor);

    actor.name = "Tom Skerritt";
    actor.role.clear();
    movie.addActor(actor);

    auto* details = movie.streamDetails();
    details->setVideoDetail(StreamDetails::VideoDetails::Width, "1920");
    details->setAudioDetail(0, StreamDetails::AudioDetails::Language, "eng");
    details->setAudioDetail(1, StreamDetails::AudioDetails::Language, "deu");
    details->setSubtitleDetail(0, StreamDetails::SubtitleDetails::Language, "fra");

    QString output;
    QTextStream stream(&output);

    using F = CsvMovieExport::Field;
    CsvMovieExport csv(stream,
        {F::Title,
            F::Type,
            F::ReleaseDate,
            F::Runtime,
            F::Ratings,
            F::Actors,
            F::StreamDetails_Video_Width,
            F::StreamDetails_Audio_Language,
            F::StreamDetails_Subtitle_Language});
    csv.setSeparator(";");
    csv.setReplacement("|");

    int progress = 0;
    csv.exportMovies({&movie}, [&]() { ++progress; });
    stream.flush();

    CHECK(progress == 1);
    CHECK(output
          == "movie_title;type;movie_release_date;movie_runtime;movie_ratings;movie_actors;"
             "movie_streamdetails_video_width;movie_streamdetails_audio_languages;"
             "movie_streamdetails_subtitle_languages\n"
             "Alien| Extended;movie;1979-05-25;117;imdb: 8.5 (100 votes), personal: 9;"
             "Sigourney Weaver (Ripley), Tom Skerritt;1920;eng, deu;fra\n");
}

TEST_CASE("Movie CSV exports empty collections and missing optional metadata", "[export][csv]")
{
    QString output;
    QTextStream stream(&output);

    using F = CsvMovieExport::Field;
    CsvMovieExport csv(stream, {F::Title, F::ReleaseDate, F::Filenames, F::StreamDetails_Audio_Language});

    int progress = 0;

    SECTION("empty collection only writes the header")
    {
        csv.exportMovies({}, [&]() { ++progress; });
        stream.flush();

        CHECK(progress == 0);
        CHECK(output == "movie_title\tmovie_release_date\tmovie_filenames\tmovie_streamdetails_audio_languages\n");
    }

    SECTION("missing values remain empty across multiple rows")
    {
        Movie first;
        Movie second;
        first.setTitle("First");
        second.setTitle("Second");

        csv.exportMovies({&first, &second}, [&]() { ++progress; });
        stream.flush();

        CHECK(progress == 2);
        CHECK(output
              == "movie_title\tmovie_release_date\tmovie_filenames\tmovie_streamdetails_audio_languages\n"
                 "First\t\t\t\nSecond\t\t\t\n");
    }
}
