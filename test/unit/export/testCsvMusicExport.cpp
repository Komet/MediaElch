#include "test/test_helpers.h"

#include "export/CsvExport.h"

#include "data/music/Album.h"
#include "data/music/Artist.h"

#include <QString>
#include <QTextStream>

using namespace mediaelch;

TEST_CASE("Music CSV exports artist and album metadata", "[export][csv]")
{
    Artist artist;
    artist.setName("Example Artist");
    artist.setGenres({"Rock", "Blues"});

    Album first;
    first.setTitle("First Album");
    first.setArtist("Album Artist");
    first.setYear(2001);

    Album second;
    second.setTitle("Second Album");
    second.setArtist("Various Artists");
    second.setYear(2002);

    artist.addAlbum(&first);
    artist.addAlbum(&second);

    Artist emptyArtist;
    emptyArtist.setName("No Albums");

    QString output;
    QTextStream stream(&output);

    int progress = 0;

    SECTION("artists")
    {
        using F = CsvArtistExport::Field;
        CsvArtistExport csv(stream, {F::Type, F::ArtistName, F::ArtistGenres});

        csv.exportArtists({&artist, &emptyArtist}, [&]() { ++progress; });
        stream.flush();

        CHECK(progress == 2);
        CHECK(output
              == "type\tartist_name\tartist_genres\nartist\tExample Artist\tRock, Blues\n"
                 "artist\tNo Albums\t\n");
    }

    SECTION("albums use their album artist and preserve parent artist")
    {
        using F = CsvAlbumExport::Field;
        CsvAlbumExport csv(stream, {F::Type, F::ArtistName, F::AlbumTitle, F::AlbumArtistName, F::AlbumYear});

        csv.exportAlbumsOfArtists({&emptyArtist, &artist}, [&]() { ++progress; });
        stream.flush();

        CHECK(progress == 2); // Progress is per artist, not per album.
        CHECK(output
              == "type\tartist_name\talbum_title\talbum_artist_name\talbum_year\n"
                 "album\tExample Artist\tFirst Album\tAlbum Artist\t2001\n"
                 "album\tExample Artist\tSecond Album\tVarious Artists\t2002\n");
    }
}
