#include "test/test_helpers.h"

#include "export/CsvExport.h"

#include "data/tv_show/TvShow.h"

#include <QString>
#include <QTextStream>

using namespace mediaelch;

TEST_CASE("TV show CSV exports dates and list metadata", "[export][csv]")
{
    TvShow show;
    show.setTitle("Example Show");
    show.setFirstAired(QDate(2020, 2, 3));
    show.setNetworks({"Network A", "Network B"});

    QString output;
    QTextStream stream(&output);

    using F = CsvTvShowExport::Field;
    CsvTvShowExport csv(stream, {F::Type, F::ShowTitle, F::ShowFirstAired, F::ShowNetwork});

    int progress = 0;
    csv.exportTvShows({&show}, [&]() { ++progress; });
    stream.flush();

    CHECK(progress == 1);
    CHECK(output
          == "type\tshow_title\tshow_first_aired\tshow_network\n"
             "tvshow\tExample Show\t2020-02-03\tNetwork A, Network B\n");
}
