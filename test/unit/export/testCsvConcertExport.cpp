#include "test/test_helpers.h"

#include "export/CsvExport.h"

#include "data/concert/Concert.h"

#include <QString>
#include <QTextStream>

using namespace mediaelch;

TEST_CASE("Concert CSV does not retain metadata from the previous concert", "[export][csv]")
{
    Concert first;
    first.setTitle("Live");
    first.setArtists({"Band A", "Band B"});

    Concert second;
    second.setTitle("Another concert");

    QString output;
    QTextStream stream(&output);

    using F = CsvConcertExport::Field;
    CsvConcertExport csv(stream, {F::Type, F::Title, F::Artist});

    int progress = 0;
    csv.exportConcerts({&first, &second}, [&]() { ++progress; });
    stream.flush();

    CHECK(progress == 2);
    CHECK(output
          == "type\tconcert_title\tconcert_artist\n"
             "concert\tLive\tBand A, Band B\nconcert\tAnother concert\t\n");
}
