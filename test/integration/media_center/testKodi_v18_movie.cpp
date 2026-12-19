#include "test/test_helpers.h"

#include "media_center/KodiXml.h"
#include "media_center/kodi/MovieXmlReader.h"
#include "media_center/kodi/MovieXmlWriter.h"
#include "test/helpers/resource_dir.h"

#include <QDateTime>
#include <QDomDocument>
#include <QUrl>
#include <chrono>

using namespace std::chrono_literals;

/// Reads a file, parses it, executes callback (you can add further checks), then
/// writes the file to a temporary file and compares the created file with the
/// reference file.
template<class Callback>
static void createAndCompareMovie(const QString& filename, Callback callback)
{
    CAPTURE(filename);

    Movie movie;

    mediaelch::kodi::MovieXmlReader reader(movie);
    QDomDocument doc;
    doc.setContent(test::readResourceFile(filename));
    CHECK(reader.parseNfoDom(doc));

    mediaelch::kodi::MovieXmlWriterGeneric writer(mediaelch::KodiVersion(18), movie);
    QString actual = writer.getMovieXml(true).trimmed();
    test::compareXmlAgainstResourceFile(actual, filename);

    callback(movie);
}

TEST_CASE("Movie XML writer for Kodi v18", "[data][movie][kodi][nfo]")
{
    SECTION("Empty movie")
    {
        Movie movie;
        const QString filename = "movie/kodi_v18_movie_empty.nfo";
        CAPTURE(filename);

        mediaelch::kodi::MovieXmlWriterGeneric writer(mediaelch::KodiVersion(18), movie);
        const QString actual = writer.getMovieXml(true).trimmed();
        test::compareXmlAgainstResourceFile(actual, filename);
    }

    SECTION("Artwork data stays below Kodi text-field limits")
    {
        constexpr int ArtworkCount = 1000;
        constexpr int ArtworkUrlLength = 1000;

        Movie posterMovie;
        Movie backdropMovie;
        for (int i = 0; i < ArtworkCount; ++i) {
            Poster poster;
            poster.originalUrl = QUrl("https://example.test/" + QString(ArtworkUrlLength, 'p') + QString::number(i));
            poster.thumbUrl = QUrl("https://example.test/preview/" + QString::number(i));
            poster.aspect = "poster";
            poster.language = "en";
            poster.originalSize = QSize(1000, 1500);
            posterMovie.images().addPoster(poster);
            backdropMovie.images().addBackdrop(poster);
        }

        mediaelch::kodi::MovieXmlWriterGeneric posterWriter(mediaelch::KodiVersion(18), posterMovie);
        mediaelch::kodi::MovieXmlWriterGeneric backdropWriter(mediaelch::KodiVersion(18), backdropMovie);
        const QByteArray posterXml = posterWriter.getMovieXml(true);
        const QByteArray backdropXml = backdropWriter.getMovieXml(true);

        const auto posterStart = posterXml.indexOf("<thumb");
        const auto posterEnd = posterXml.lastIndexOf("</thumb>");
        REQUIRE(posterStart >= 0);
        REQUIRE(posterEnd >= posterStart);
        CHECK(posterXml.mid(posterStart, posterEnd + 8 - posterStart).size() < 65535);

        const auto fanartStart = backdropXml.indexOf("<fanart>");
        const auto fanartEnd = backdropXml.indexOf("</fanart>", fanartStart);
        REQUIRE(fanartStart >= 0);
        REQUIRE(fanartEnd > fanartStart);
        CHECK(backdropXml.mid(fanartStart, fanartEnd + 9 - fanartStart).size() < 65535);
        CHECK(posterXml.count("<thumb") > 0);
        CHECK(backdropXml.count("<thumb") > 0);
        CHECK(posterXml.count("<thumb") < ArtworkCount);
        CHECK(backdropXml.count("<thumb") < ArtworkCount);

        Movie loadedPosterMovie;
        QDomDocument posterDocument;
        REQUIRE(posterDocument.setContent(posterXml));
        mediaelch::kodi::MovieXmlReader posterReader(loadedPosterMovie);
        REQUIRE(posterReader.parseNfoDom(posterDocument));
        const QVector<Poster> loadedPosters = loadedPosterMovie.images().posters();
        REQUIRE(loadedPosters.size() == ArtworkCount);
        CHECK(loadedPosters.first().originalUrl == QUrl("https://example.test/" +
                                                        QString(ArtworkUrlLength, 'p') + "0"));
        CHECK(loadedPosters.last().originalUrl == QUrl("https://example.test/" +
                                                       QString(ArtworkUrlLength, 'p') +
                                                       QString::number(ArtworkCount - 1)));
        CHECK(loadedPosters.last().thumbUrl == QUrl("https://example.test/preview/999"));
        CHECK(loadedPosters.last().language == "en");
        CHECK(loadedPosters.last().originalSize == QSize(1000, 1500));

        Movie loadedBackdropMovie;
        QDomDocument backdropDocument;
        REQUIRE(backdropDocument.setContent(backdropXml));
        mediaelch::kodi::MovieXmlReader backdropReader(loadedBackdropMovie);
        REQUIRE(backdropReader.parseNfoDom(backdropDocument));
        const QVector<Poster> loadedBackdrops = loadedBackdropMovie.images().backdrops();
        REQUIRE(loadedBackdrops.size() == ArtworkCount);
        CHECK(loadedBackdrops.first().originalUrl == QUrl("https://example.test/" +
                                                          QString(ArtworkUrlLength, 'p') + "0"));
        CHECK(loadedBackdrops.last().thumbUrl == QUrl("https://example.test/preview/999"));
        CHECK(loadedBackdrops.last().originalSize == QSize(1000, 1500));
    }

    SECTION("Artwork budget includes Kodi apostrophe escaping")
    {
        constexpr int ArtworkCount = 100;
        Movie movie;
        for (int i = 0; i < ArtworkCount; ++i) {
            Poster poster;
            poster.originalUrl = QUrl("https://example.test/" + QString(400, '\'') + QString::number(i));
            poster.thumbUrl = QUrl("https://example.test/" + QString(400, '\'') + QString::number(i));
            movie.images().addPoster(poster);
            movie.images().addBackdrop(poster);
        }

        mediaelch::kodi::MovieXmlWriterGeneric writer(mediaelch::KodiVersion(18), movie);
        const QByteArray xml = writer.getMovieXml(true);
        const auto fanartStart = xml.indexOf("<fanart>");
        const auto fanartEnd = xml.indexOf("</fanart>", fanartStart);
        const auto posterStart = xml.indexOf("<thumb");
        REQUIRE(posterStart >= 0);
        REQUIRE(fanartStart > posterStart);
        REQUIRE(fanartEnd > fanartStart);
        QByteArray posters = xml.mid(posterStart, fanartStart - posterStart);
        QByteArray backdrops = xml.mid(fanartStart, fanartEnd + 9 - fanartStart);
        REQUIRE(posters.contains('\''));
        REQUIRE(backdrops.contains('\''));
        CHECK(posters.count("<thumb") > 0);
        CHECK(posters.count("<thumb") < ArtworkCount);
        CHECK(backdrops.count("<thumb") > 0);
        CHECK(backdrops.count("<thumb") < ArtworkCount);
        posters.replace("'", "&apos;");
        backdrops.replace("'", "&apos;");
        CHECK(posters.size() < 65535);
        CHECK(backdrops.size() < 65535);

        Movie loaded;
        QDomDocument document;
        REQUIRE(document.setContent(xml));
        mediaelch::kodi::MovieXmlReader reader(loaded);
        REQUIRE(reader.parseNfoDom(document));
        CHECK(loaded.images().posters().size() == ArtworkCount);
        CHECK(loaded.images().backdrops().size() == ArtworkCount);
        CHECK(loaded.images().posters().last().originalUrl == movie.images().posters().last().originalUrl);
        CHECK(loaded.images().backdrops().last().thumbUrl == movie.images().backdrops().last().thumbUrl);
    }

    SECTION("read / write details: Alien 1979")
    {
        createAndCompareMovie("movie/kodi_v18_Alien_1979.nfo", [](Movie& movie) {
            // check some details
            CHECK(movie.title() == "Alien");
            REQUIRE_FALSE(movie.ratings().isEmpty());
            CHECK(movie.ratings().first().voteCount == 7653);
            CHECK(movie.images().posters().size() == 176);  // TODO: currently every thumb is a poster...
            CHECK(movie.images().backdrops().size() == 57); // <fanart>
            CHECK(movie.certification() == Certification("Rated R"));
            CHECK(movie.set().name == "Alien Collection");
            CHECK(movie.actors().size() == 10);
        });
    }

    SECTION("read / write details: Toy Story 3 2010")
    {
        createAndCompareMovie("movie/kodi_v18_Toy_Story_3_2010.nfo", [](Movie& movie) {
            // check some details
            CHECK(movie.title() == "Toy Story 3");
            CHECK(movie.ratings().first().voteCount == 8542);
            CHECK(movie.images().posters().size() == 101);  // TODO: currently every thumb is a poster...
            CHECK(movie.images().backdrops().size() == 29); // <fanart>
            CHECK(movie.certification() == Certification("Rated G"));
            CHECK(movie.set().name == "Toy Story Collection");
            CHECK(movie.actors().size() == 59);
        });
    }

    SECTION("Full movie details")
    {
        // Taken from https://kodi.wiki/view/NFO_files/Movies#Sample_Movie_nfo_File
        Movie movie;

        // What's missing?
        // - userrating
        // - path
        // - filenameandpath
        // - basepath
        // - uniqueId
        // - set details^(overview)
        // - premiered
        // - status
        // - aired
        // - showlink
        // - resume
        // - dateadded
        // - art

        movie.setTitle("Allegiant");
        movie.setOriginalTitle("AllegiantOriginal");
        movie.setSortTitle("TmovieFc10");

        {
            Rating rating;
            rating.rating = 5.8;
            rating.voteCount = 1641;
            rating.source = "imdb";
            rating.maxRating = 10;
            movie.ratings().setOrAddRating(rating);
        }
        {
            Rating rating;
            rating.rating = 1.2;
            rating.voteCount = 3400;
            rating.source = "themoviedb";
            rating.maxRating = 10;
            movie.ratings().setOrAddRating(rating);
        }
        {
            Rating rating;
            rating.rating = 4.2;
            rating.voteCount = 784;
            rating.source = "someOther";
            movie.ratings().setOrAddRating(rating);
        }

        movie.setTop250(240);
        movie.setOutline("TmovieFc02");
        movie.setOverview("Beatrice Prior and Tobias Eaton venture into the world outside of the fence and are taken "
                          "into protective custody by a mysterious agency known as the Bureau of Genetic Welfare.");
        movie.setTagline("Break the boundaries of your world");
        movie.setRuntime(88min);
        Poster poster;
        poster.originalUrl = "http://image.tmdb.org/t/p/original/tSFBh9Ayn5uiwbUK9HvD2lrRgaQ.jpg";
        poster.thumbUrl = "http://image.tmdb.org/t/p/w500/tSFBh9Ayn5uiwbUK9HvD2lrRgaQ.jpg";
        movie.images().addPoster(poster);
        movie.setCertification(Certification("Rated M"));
        movie.setPlayCount(1);
        movie.setLastPlayed(QDateTime::fromString("2017-09-06 12:44:12", Qt::ISODate));
        movie.setFiles(mediaelch::FileList({R"(F:\Movies- Test - Scraped\Allegiant (2016)\BDMV\index.bdmv)"}));
        // TODO: basepath
        movie.setImdbId(ImdbId("tt3410834"));
        movie.addGenre("Adventure");
        movie.addGenre("Science Fiction");
        movie.addCountry("United States of America");

        MovieSet set;
        set.tmdbId = TmdbId(283579);
        set.name = "Divergent Collection";
        set.overview =
            "A series of dystopian science fiction action films based on the Divergent novels by the American author "
            "Veronica Roth. Set in a dystopian and post-apocalyptic Chicago where people are divided into distinct "
            "factions based on human virtues. Beatrice Prior (Tris) is warned that she is Divergent and thus will "
            "never fit into any one of the factions. She along with Tobias Eaton (Four) soon learn that a sinister "
            "plot is brewing in the seemingly perfect society.";
        movie.setSet(set);

        movie.addTag("Best Tag");
        movie.setDirector("Robert Schwentke");
        movie.setWriter("Adam Cooper, Bill Collage, Stephen Chbosky");
        movie.setReleased(QDate::fromString("2016-03-09", Qt::ISODate));
        movie.addStudio("Summit Entertainment");
        movie.setTrailer(QUrl("TmovieFc19"));
        movie.setTvShowLinks({"Some Allegiant show 1", "Some Allegiant show 2"});
        // requires that setFiles() was called
        movie.streamDetails()->setVideoDetail(StreamDetails::VideoDetails::Codec, "h264");
        movie.streamDetails()->setVideoDetail(StreamDetails::VideoDetails::Aspect, "1.777778");
        movie.streamDetails()->setVideoDetail(StreamDetails::VideoDetails::Width, "1920");
        movie.streamDetails()->setVideoDetail(StreamDetails::VideoDetails::Height, "1080");
        movie.streamDetails()->setVideoDetail(StreamDetails::VideoDetails::DurationInSeconds, "5311");
        movie.streamDetails()->setVideoDetail(StreamDetails::VideoDetails::StereoMode, "");
        movie.streamDetails()->setAudioDetail(1, StreamDetails::AudioDetails::Codec, "ac3");
        movie.streamDetails()->setAudioDetail(1, StreamDetails::AudioDetails::Language, "eng");
        movie.streamDetails()->setAudioDetail(1, StreamDetails::AudioDetails::Channels, "2");
        movie.streamDetails()->setAudioDetail(2, StreamDetails::AudioDetails::Codec, "ac3");
        movie.streamDetails()->setAudioDetail(2, StreamDetails::AudioDetails::Language, "");
        movie.streamDetails()->setAudioDetail(2, StreamDetails::AudioDetails::Channels, "2");
        movie.streamDetails()->setSubtitleDetail(1, StreamDetails::SubtitleDetails::Language, "eng");
        movie.streamDetails()->setSubtitleDetail(2, StreamDetails::SubtitleDetails::Language, "");
        Actor actor;
        actor.name = "Shailene Woodley";
        actor.role = R"(Beatrice "Tris" Prior)";
        actor.thumb = "http://image.tmdb.org/t/p/original/kkLbiTlBGNwJL9qHuVHeqCMNrEx.jpg";
        // TODO: order
        movie.addActor(actor);
        // 2nd actor
        actor.name = "Theo James";
        actor.role = R"(Tobias "Four" Eaton)";
        actor.thumb = "http://image.tmdb.org/t/p/original/hLNSoQ3gc52X5VVb172yO3CuUEq.jpg";
        // TODO: order
        movie.addActor(actor);

        mediaelch::kodi::MovieXmlWriterGeneric writer(mediaelch::KodiVersion(18), movie);
        const QString actual = writer.getMovieXml(true);
        test::compareXmlAgainstResourceFile(actual, "movie/kodi_v18_movie_all.nfo");
    }
}

TEST_CASE("Movie XML defaults to the first available identifier", "[movie][kodi][nfo][uniqueid]")
{
    const int identifiers = GENERATE(0, 1, 2, 3, 4, 5, 6, 7);
    CAPTURE(identifiers);

    Movie movie;
    if (identifiers & 1) {
        movie.setImdbId(ImdbId("tt0078748"));
    }
    if (identifiers & 2) {
        movie.setTmdbId(TmdbId(348));
    }
    if (identifiers & 4) {
        movie.setWikidataId(WikidataId("Q103125"));
    }

    mediaelch::kodi::MovieXmlWriterGeneric writer(mediaelch::KodiVersion(18), movie);
    QDomDocument doc;
    REQUIRE(doc.setContent(writer.getMovieXml(true)));

    const auto ids = doc.elementsByTagName("uniqueid");
    const int expectedCount = ((identifiers & 1) != 0) + ((identifiers & 2) != 0) + ((identifiers & 4) != 0);
    REQUIRE(ids.size() == expectedCount);
    for (int i = 0; i < ids.size(); ++i) {
        CHECK((ids.at(i).toElement().attribute("default") == "true") == (i == 0));
    }
    if (expectedCount > 0) {
        const QString expectedType = (identifiers & 1) ? "imdb" : (identifiers & 2) ? "tmdb" : "wikidata";
        CHECK(ids.at(0).toElement().attribute("type") == expectedType);
    }
}
