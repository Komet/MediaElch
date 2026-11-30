#include "test/test_helpers.h"

#include "data/music/Artist.h"
#include "globals/Manager.h"
#include "model/music/MusicModel.h"

#include <QAbstractItemModelTester>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <memory>

TEST_CASE("MusicModel", "[model][music]")
{
    SECTION("passes Qt model checker with one item")
    {
        auto model = std::make_unique<MusicModel>();
        auto artist = std::make_unique<Artist>();
        model->appendChild(artist.get());
        auto tester = std::make_unique<QAbstractItemModelTester>(
            model.get(), QAbstractItemModelTester::FailureReportingMode::Fatal);
    }

    SECTION("empty model has zero rows")
    {
        MusicModel model;
        CHECK(model.rowCount() == 0);
    }

    SECTION("rowCount increases after adding an artist")
    {
        MusicModel model;
        Artist artist;
        model.appendChild(&artist);
        CHECK(model.rowCount() == 1);
    }

    SECTION("data() returns valid QVariant for first row")
    {
        MusicModel model;
        Artist artist;
        model.appendChild(&artist);
        const QVariant v = model.data(model.index(0, 0), Qt::DisplayRole);
        CHECK(v.isValid());
    }
}

TEST_CASE("Music scanner follows an empty concert scan", "[model][music][scanner]")
{
    const bool wasTestModeEnabled = QStandardPaths::isTestModeEnabled();
    struct RestoreTestMode
    {
        bool enabled;
        ~RestoreTestMode() { QStandardPaths::setTestModeEnabled(enabled); }
    } restoreTestMode{wasTestModeEnabled};
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir musicDir;
    REQUIRE(musicDir.isValid());

    auto* manager = Manager::instance();
    REQUIRE(manager->database()->db().isOpen());
    auto* concertScanner = manager->concertFileSearcher();
    concertScanner->setConcertDirectories({});
    QSignalSpy concertsLoaded(concertScanner, &ConcertFileSearcher::concertsLoaded);
    concertScanner->reload(false);
    REQUIRE(concertsLoaded.count() == 1);

    auto* scanner = manager->musicFileSearcher();
    mediaelch::MediaDirectory directory;
    directory.path = mediaelch::DirectoryPath(musicDir.path());
    scanner->setMusicDirectories({directory});
    QSignalSpy loaded(scanner, &MusicFileSearcher::musicLoaded);
    scanner->reload(false);
    CHECK(loaded.count() == 1);
    scanner->setMusicDirectories({});
}
