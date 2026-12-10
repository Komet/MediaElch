#include "third_party/catch2/catch.hpp"

#include "test/ui/UiTestHelpers.h"

#include "test/ui/FixedMovieScraper.h"

#include "globals/Manager.h"
#include "settings/Settings.h"
#include "ui/concerts/ConcertInfoWidget.h"
#include "ui/main/FileScannerDialog.h"
#include "ui/main/MainWindow.h"
#include "ui/main/Message.h"
#include "ui/movies/MovieFilesWidget.h"
#include "ui/movies/MovieSearch.h"
#include "ui/music/MusicWidgetAlbum.h"
#include "ui/renamer/MovieRenamerDialog.h"

#include <QAbstractButton>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkProxy>
#include <QProcess>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QTimer>
#include <QTreeView>
#include <QXmlStreamReader>
#include <algorithm>
#include <utility>

namespace {

constexpr auto originalA = "<movie><title>Alpha Feature</title></movie>";
constexpr auto originalB = "<movie><title>Bravo Feature</title></movie>";
constexpr auto savedTitle = "Updated Feature";
constexpr auto worker = "Library window in an isolated profile";

enum class Workflow
{
    MovieEdit,
    MovieReopen,
    MovieRename,
    MovieScrape,
    MovieSaveSelected,
    MovieSaveAll,
    EpisodeSave,
    AlbumEdit,
    AlbumReopen,
    ConcertEdit,
    ConcertReopen
};
enum class LibraryType
{
    Album,
    Concert
};
enum class Operation
{
    Edit,
    Reopen
};

const std::pair<Workflow, const char*> workflows[] = {
    {Workflow::MovieEdit, "edit"},
    {Workflow::MovieReopen, "reopen"},
    {Workflow::MovieRename, "rename"},
    {Workflow::MovieScrape, "scrape"},
    {Workflow::MovieSaveSelected, "save-selected"},
    {Workflow::MovieSaveAll, "save-all"},
    {Workflow::EpisodeSave, "tv"},
    {Workflow::AlbumEdit, "album"},
    {Workflow::AlbumReopen, "album-reopen"},
    {Workflow::ConcertEdit, "concert"},
    {Workflow::ConcertReopen, "concert-reopen"},
};

QString workflowName(Workflow workflow)
{
    for (const auto& entry : workflows) {
        if (entry.first == workflow) {
            return QLatin1String(entry.second);
        }
    }
    FAIL("Unknown workflow");
    return {};
}

Workflow parseWorkflow(const QString& name)
{
    for (const auto& entry : workflows) {
        if (name == QLatin1String(entry.second)) {
            return entry.first;
        }
    }
    FAIL("Unknown workflow: " << name.toStdString());
    return Workflow::MovieEdit;
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    return file.readAll();
}

void writeFile(const QString& path, const QByteArray& contents)
{
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    REQUIRE(file.write(contents) == contents.size());
}

QString nfoTitle(const QByteArray& contents, const char* root = "movie")
{
    QXmlStreamReader xml(contents);
    QString title;
    if (xml.readNextStartElement() && xml.name() == QLatin1String(root)) {
        while (xml.readNextStartElement()) {
            if (xml.name() == QLatin1String("title")) {
                title = xml.readElementText();
            } else {
                xml.skipCurrentElement();
            }
        }
    }
    REQUIRE_FALSE(xml.hasError());
    return title;
}

void checkMovieRename(MainWindow& window, QVector<Movie*> movies, const QDir& library)
{
    auto* settings = Settings::instance();
    settings->setRenamePatterns(RenameType::Movies, "<title>.<extension>", {}, {}, {}, {});
    settings->setRenamings(RenameType::Movies, true, false, false, false);
    MovieRenamerDialog dialog(&window);
    auto* preview = test::requireChild<QAbstractButton>(dialog, "btnDryRun");
    auto* rename = test::requireChild<QAbstractButton>(dialog, "btnRename");
    auto* close = test::requireChild<QAbstractButton>(dialog, "btnClose");
    auto* results = test::requireChild<QTableWidget>(dialog, "resultsTable");
    REQUIRE(movies.size() == 1);

    const QDir folder(library.filePath("Bravo"));
    const auto originalFiles = folder.entryList(QDir::Files | QDir::NoDotAndDotDot);
    QStringList destinations;
    const auto run = [&](QAbstractButton* action) {
        destinations.clear();
        dialog.setMovies(movies);
        QTimer::singleShot(0, &dialog, [&]() {
            QTest::mouseClick(action, Qt::LeftButton);
            for (int row = 0; row < results->rowCount(); ++row) {
                destinations.append(QFileInfo(results->item(row, 2)->text()).fileName());
            }
            QTest::mouseClick(close, Qt::LeftButton);
        });
        dialog.exec();
        REQUIRE_FALSE(dialog.renameErrorOccurred());
        destinations.sort();
    };

    run(preview);
    const QStringList expected{"Bravo Feature.mkv", "Bravo Feature.nfo"};
    REQUIRE(destinations == expected);
    CHECK(folder.entryList(QDir::Files | QDir::NoDotAndDotDot) == originalFiles);
    CHECK(readFile(folder.filePath("Bravo.nfo")) == originalB);

    run(rename);
    CHECK(destinations == expected);
    CHECK(folder.entryList(QDir::Files | QDir::NoDotAndDotDot) == expected);
    CHECK(readFile(folder.filePath("Bravo Feature.nfo")) == originalB);
    CHECK(readFile(library.filePath("Alpha/Alpha.nfo")) == originalA);
}

void checkMovieScrape(MainWindow& window, QLineEdit& title)
{
    auto& scrapers = Manager::instance()->scrapers();
    auto fixture = std::make_unique<test::FixedMovieScraper>();
    auto* scraper = fixture.get();
    const auto registered = scrapers.movieScrapers();
    auto* settings = Settings::instance();
    const auto scraperIndex = std::count_if(registered.cbegin(), registered.cend(), [settings](const auto* entry) {
        return settings->showAdultScrapers() || !entry->meta().isAdult;
    });
    scrapers.addMovieScraper(std::move(fixture),
        std::make_unique<mediaelch::ScraperConfigurationStub>(scraper->meta().identifier, *settings));
    settings->setCurrentMovieScraper(qsizetype_to_int(scraperIndex));
    auto* search = test::requireChild<QAbstractButton>(window, "btnSearch");
    REQUIRE(search->isEnabled());

    bool clicked = false;
    QString callbackError;
    QTest::mouseClick(search, Qt::LeftButton);
    QTimer::singleShot(0, &window, [&]() {
        auto* dialog = qobject_cast<MovieSearch*>(QApplication::activeModalWidget());
        if (!dialog) {
            callbackError = "Movie search dialog was not active";
            return;
        }
        auto* cancel = dialog->findChild<QAbstractButton*>("buttonClose");
        if (cancel && scraper->searchJob) {
            QTest::mouseClick(cancel, Qt::LeftButton);
            clicked = true;
        } else {
            callbackError = "Cancel control or search job was missing";
            dialog->reject();
        }
    });
    QApplication::processEvents();
    INFO(callbackError.toStdString());
    REQUIRE(clicked);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    REQUIRE(scraper->searchJob);
    CHECK(scraper->searchJob->cancellationRequested);
    scraper->searchJob->complete();
    CHECK(title.text() == "Bravo Feature");

    clicked = false;
    callbackError.clear();
    QTest::mouseClick(search, Qt::LeftButton);
    QTimer::singleShot(0, &window, [&]() {
        auto* dialog = qobject_cast<MovieSearch*>(QApplication::activeModalWidget());
        if (!dialog) {
            callbackError = "Movie search dialog was not active";
            return;
        }
        auto* results = dialog->findChild<QTableWidget*>("results");
        auto* scrape = dialog->findChild<QAbstractButton*>("buttonScrape");
        if (results && scrape && scraper->searchJob) {
            scraper->searchJob->complete();
            if (results->item(1, 0)) {
                const auto cell = results->visualItemRect(results->item(1, 0));
                QTest::mouseClick(results->viewport(), Qt::LeftButton, Qt::NoModifier, cell.center());
                if (scrape->isEnabled() && results->currentRow() == 1) {
                    QTest::mouseClick(scrape, Qt::LeftButton);
                    clicked = true;
                    return;
                }
            }
        }
        callbackError = "Could not select and scrape the second result";
        dialog->reject();
    });
    QApplication::processEvents();
    INFO(callbackError.toStdString());
    REQUIRE(clicked);
    test::waitForText(title, "Second Result");
}

void checkEpisodeSave(MainWindow& window)
{
    auto* files = test::requireChild<QWidget>(window, "tvShowFilesWidget");
    auto* episode = test::requireChild<QWidget>(window, "episodeWidget");
    auto* season = test::requireChild<QWidget>(window, "seasonWidget");
    auto* tree = test::requireChild<QTreeView>(*files, "files");
    auto* title = test::requireChild<QLineEdit>(*episode, "name");
    auto* save = test::requireChild<QAbstractButton>(window, "btnSave");
    REQUIRE(tree->model()->rowCount() == 1);
    const auto showIndex = tree->model()->index(0, 0);
    REQUIRE(tree->model()->rowCount(showIndex) == 1);
    const auto seasonIndex = tree->model()->index(0, 0, showIndex);
    REQUIRE(tree->model()->rowCount(seasonIndex) == 2);
    tree->setAnimated(false);
    tree->expand(showIndex);
    tree->expand(seasonIndex);

    auto* pages = qobject_cast<QStackedWidget*>(episode->parentWidget());
    REQUIRE(pages);
    const auto select = [&](const QModelIndex& index, QWidget* page) {
        test::selectIndex(*tree, index);
        REQUIRE(QTest::qWaitFor([&]() { return pages->currentWidget() == page; }, 3000));
    };

    select(tree->model()->index(0, 0, seasonIndex), episode);
    REQUIRE(episode->isVisible());
    REQUIRE(title->text() == "First Episode");
    select(seasonIndex, season);
    REQUIRE(season->isVisible());
    select(tree->model()->index(1, 0, seasonIndex), episode);
    REQUIRE(episode->isVisible());
    REQUIRE(title->text() == "Second Episode");
    test::replaceText(*title, "Updated Episode");
    REQUIRE(save->isEnabled());
    QTest::mouseClick(save, Qt::LeftButton);
}

void checkLibraryTitle(MainWindow& window, LibraryType type, Operation operation)
{
    const bool album = type == LibraryType::Album;
    const bool reopen = operation == Operation::Reopen;
    auto* files = window.findChild<QWidget*>(album ? "musicFilesWidget" : "concertFilesWidget");
    QWidget* editor = album ? static_cast<QWidget*>(window.findChild<MusicWidgetAlbum*>())
                            : static_cast<QWidget*>(window.findChild<ConcertInfoWidget*>());
    auto* save = test::requireChild<QAbstractButton>(window, "btnSave");
    REQUIRE(files);
    REQUIRE(editor);
    auto* title = test::requireChild<QLineEdit>(*editor, "title");

    QAbstractItemView* view = album ? static_cast<QAbstractItemView*>(files->findChild<QTreeView*>("music"))
                                    : static_cast<QAbstractItemView*>(files->findChild<QTableView*>("files"));
    REQUIRE(view);
    const auto* model = view->model();
    REQUIRE(model->rowCount() == 1);
    auto index = model->index(0, 0);
    if (album) {
        REQUIRE(index.data().toString() == "Example Artist");
        REQUIRE(model->rowCount(index) == 1);
        auto* tree = static_cast<QTreeView*>(view);
        tree->setAnimated(false);
        tree->expand(index);
        index = model->index(0, 0, index);
    }
    test::selectIndex(*view, index);
    test::waitForText(*title, reopen ? "Updated Title" : "Original Title");
    if (album) {
        auto* artist = test::requireChild<QLineEdit>(*editor, "artist");
        CHECK(artist->text() == "Example Artist");
    }
    if (reopen) {
        return;
    }
    test::replaceText(*title, "Updated Title");
    REQUIRE(save->isEnabled());
    QTest::mouseClick(save, Qt::LeftButton);
}

void runLibraryWindow(const QDir& profile, const QDir& library, Workflow mode)
{
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("XDG_CONFIG_HOME", profile.filePath("config"));
    env.insert("XDG_CONFIG_DIRS", profile.filePath("system-config"));
    env.insert("XDG_DATA_HOME", profile.filePath("data"));
    env.insert("XDG_CACHE_HOME", profile.filePath("cache"));
    env.insert("MEDIAELCH_UI_PROFILE", profile.absolutePath());
    env.insert("MEDIAELCH_UI_LIBRARY", library.absolutePath());
    env.insert("MEDIAELCH_UI_MODE", workflowName(mode));

    QProcess process;
    process.setProcessEnvironment(env);
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(QCoreApplication::applicationFilePath(), {worker, "--warn", "NoTests"});
    REQUIRE(process.waitForStarted(5000));
    const bool finished = process.waitForFinished(30000);
    if (!finished) {
        process.kill();
        process.waitForFinished();
    }
    INFO(process.readAll().toStdString());
    REQUIRE(finished);
    REQUIRE(process.exitStatus() == QProcess::NormalExit);
    REQUIRE(process.exitCode() == 0);
}

Settings* configureLibraryProfile(const QDir& profile, const QDir& library, Workflow mode)
{
    const bool album = mode == Workflow::AlbumEdit || mode == Workflow::AlbumReopen;
    const bool concert = mode == Workflow::ConcertEdit || mode == Workflow::ConcertReopen;
    QCoreApplication::setOrganizationName("MediaElch");
    QCoreApplication::setApplicationName("MediaElch UI Test");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, profile.filePath("config"));
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, profile.filePath("system-config"));
    REQUIRE_FALSE(QFile::exists(Settings::applicationDir() + "/advancedsettings.xml"));
    auto* settings = Settings::instance();
    REQUIRE(settings->settings()->fileName().startsWith(profile.absolutePath() + '/'));
    REQUIRE(settings->databaseDir().toString().startsWith(profile.absolutePath() + '/'));
    REQUIRE(settings->imageCacheDir().toString().startsWith(profile.absolutePath() + '/'));
    settings->loadSettings();
    // Startup initializes remote scraper providers. Route those requests to loopback.
    QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", 1));
    settings->setDownloadActorImages(false);
    settings->setAutoLoadStreamDetails(false);
    settings->setCheckForUpdates(false);
    const mediaelch::MediaDirectory directory{mediaelch::DirectoryPath(library.absolutePath()), true, true, false};
    if (album) {
        settings->directorySettings().setMusicDirectories({directory});
        settings->setStartupSection("music");
    } else if (concert) {
        settings->directorySettings().setConcertDirectories({directory});
        settings->setStartupSection("concerts");
    } else if (mode == Workflow::EpisodeSave) {
        settings->directorySettings().setTvShowDirectories({directory});
        settings->setStartupSection("tvshows");
    } else if (mode == Workflow::MovieReopen) {
        const auto& dirs = settings->directorySettings().movieDirectories();
        REQUIRE(dirs.size() == 1);
        REQUIRE(dirs.first().path.toString() == library.absolutePath());
    } else {
        settings->directorySettings().setMovieDirectories({directory});
        settings->directorySettings().saveSettings();
        settings->settings()->sync();
        REQUIRE(settings->settings()->status() == QSettings::NoError);
    }

    return settings;
}

void waitForLibraryScan(MainWindow& window)
{
    auto* scanner = window.findChild<FileScannerDialog*>();
    REQUIRE(scanner);
    QSignalSpy scanFinished(scanner, &QDialog::finished);
    REQUIRE(scanFinished.wait(15000));
    REQUIRE(scanFinished.first().first().toInt() == QDialog::Accepted);
    // The scanner can close before the loader's deferred deletion lets its thread quit.
    const auto threads = Manager::instance()->movieFileSearcher()->findChildren<QThread*>();
    for (auto* thread : threads) {
        QSignalSpy stopped(thread, &QThread::finished);
        if (thread->isRunning() && stopped.isEmpty()) {
            REQUIRE(stopped.wait(3000));
        }
    }
}

void checkFailedSaveRecovery(MainWindow& window,
    const QDir& library,
    QLineEdit& title,
    QAbstractButton& revert,
    QAbstractButton& save,
    const QString& error = "Could not save movie \"Updated Feature\".")
{
    const auto sidecar = library.filePath("Bravo/Bravo.nfo");
    const auto backup = library.filePath("Bravo/original.nfo.backup");
    REQUIRE(QFile::rename(sidecar, backup));
    REQUIRE(QDir().mkdir(sidecar));
    QTest::mouseClick(&save, Qt::LeftButton);
    CHECK(title.text() == savedTitle);
    CHECK(revert.isVisible());
    CHECK(save.isEnabled());
    bool failureVisible = false;
    for (const auto* message : window.findChildren<Message*>()) {
        const auto* label = message->findChild<QLabel*>("label");
        failureVisible |= message->isVisible() && label && label->text().contains(error);
    }
    CHECK(failureVisible);
    REQUIRE(QDir().rmdir(sidecar));
    REQUIRE(QFile::rename(backup, sidecar));
    QTest::mouseClick(&save, Qt::LeftButton);
    CHECK_FALSE(revert.isVisible());
}

void checkMovieWorkflow(MainWindow& window, const QDir& library, Workflow mode)
{
    auto* list = test::requireChild<MovieFilesWidget>(window, "movieFilesWidget");
    auto* editor = test::requireChild<QWidget>(window, "movieWidget");
    auto* table = test::requireChild<QTableView>(*list, "files");
    auto* title = test::requireChild<QLineEdit>(*editor, "name");
    auto* revert = test::requireChild<QAbstractButton>(*editor, "buttonRevert");
    auto* save = test::requireChild<QAbstractButton>(window, "btnSave");
    REQUIRE(table->model()->rowCount() == 2);

    const auto select = [&](const QString& expectedTitle) {
        const auto indexes =
            table->model()->match(table->model()->index(0, 0), Qt::DisplayRole, expectedTitle, 1, Qt::MatchExactly);
        INFO("Selecting " << expectedTitle.toStdString());
        REQUIRE(indexes.size() == 1);
        test::selectIndex(*table, indexes.first());
        test::waitForText(*title, expectedTitle);
        CHECK_FALSE(revert->isVisible());
    };

    select("Alpha Feature");
    select(mode == Workflow::MovieReopen ? savedTitle : "Bravo Feature");
    if (mode == Workflow::MovieRename) {
        checkMovieRename(window, list->selectedMovies(), library);
        return;
    }
    if (mode == Workflow::MovieScrape) {
        checkMovieScrape(window, *title);
        return;
    }
    if (mode == Workflow::MovieReopen) {
        return;
    }

    if (mode == Workflow::MovieSaveSelected || mode == Workflow::MovieSaveAll) {
        select("Alpha Feature");
        test::replaceText(*title, "Updated Alpha");
        select("Bravo Feature");
        test::replaceText(*title, savedTitle);
        if (mode == Workflow::MovieSaveSelected) {
            // Select both rows while keeping Bravo as the current editor.
            table->selectionModel()->select(
                table->model()->index(0, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
            REQUIRE(list->selectedMovies().size() == 2);
        } else {
            save = test::requireChild<QAbstractButton>(window, "btnSaveAll");
        }
        REQUIRE(save->isEnabled());
        checkFailedSaveRecovery(window, library, *title, *revert, *save, "1 movie(s) could not be saved.");
        CHECK(nfoTitle(readFile(library.filePath("Alpha/Alpha.nfo"))) == "Updated Alpha");
        CHECK(nfoTitle(readFile(library.filePath("Bravo/Bravo.nfo"))) == savedTitle);
        return;
    }

    test::replaceText(*title, "Discard This");
    REQUIRE(revert->isVisible());
    QTest::mouseClick(revert, Qt::LeftButton);
    CHECK(title->text() == "Bravo Feature");
    CHECK_FALSE(revert->isVisible());
    CHECK(readFile(library.filePath("Alpha/Alpha.nfo")) == originalA);
    CHECK(readFile(library.filePath("Bravo/Bravo.nfo")) == originalB);
    test::replaceText(*title, savedTitle);
    REQUIRE(save->isEnabled());
    checkFailedSaveRecovery(window, library, *title, *revert, *save);
}

void runMovieWorkflow(Workflow mode)
{
    INFO("Workflow: " << workflowName(mode).toStdString());
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QDir library(temp.filePath("library"));
    REQUIRE(library.mkpath("Alpha"));
    REQUIRE(library.mkpath("Bravo"));
    writeFile(library.filePath("Alpha/Alpha.mkv"), {});
    writeFile(library.filePath("Bravo/Bravo.mkv"), {});
    writeFile(library.filePath("Alpha/Alpha.nfo"), originalA);
    writeFile(library.filePath("Bravo/Bravo.nfo"), originalB);

    INFO("Library: " << library.absolutePath().toStdString());
    // Keep fixtures when an assertion fails so the resulting sidecars can be inspected.
    temp.setAutoRemove(false);
    if (mode != Workflow::MovieEdit) {
        runLibraryWindow(QDir(temp.filePath("profile")), library, mode);
    } else {
        const QDir profile(temp.filePath("profile"));
        runLibraryWindow(profile, library, Workflow::MovieEdit);
        REQUIRE(readFile(library.filePath("Alpha/Alpha.nfo")) == originalA);
        REQUIRE(nfoTitle(readFile(library.filePath("Bravo/Bravo.nfo"))) == savedTitle);
        // Keep the saved settings and force the new process to rebuild its cache from disk.
        const QDir data(profile.filePath("data"));
        REQUIRE(data.exists());
        REQUIRE(QDir(data).removeRecursively());
        runLibraryWindow(profile, library, Workflow::MovieReopen);
    }
    temp.setAutoRemove(true);
}

} // namespace

TEST_CASE("Movie edits survive failed saves and reopening", "[ui][movies]")
{
    runMovieWorkflow(Workflow::MovieEdit);
}

TEST_CASE("Movie renaming previews and applies the selected movie", "[ui][movies]")
{
    runMovieWorkflow(Workflow::MovieRename);
}

TEST_CASE("Movie scraping cancels stale searches and applies the selected result", "[ui][movies]")
{
    runMovieWorkflow(Workflow::MovieScrape);
}

TEST_CASE("Saving selected movies preserves failed edits and saves other movies", "[ui][movies]")
{
    runMovieWorkflow(Workflow::MovieSaveSelected);
}

TEST_CASE("Saving all movies preserves failed edits and saves other movies", "[ui][movies]")
{
    runMovieWorkflow(Workflow::MovieSaveAll);
}

TEST_CASE("Saving a selected episode preserves its sibling and show", "[ui][tv]")
{
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QDir library(temp.filePath("library"));
    REQUIRE(library.mkpath("Example/Season 1"));
    const auto show = library.filePath("Example/tvshow.nfo");
    const auto first = library.filePath("Example/Season 1/Example.S01E01.nfo");
    const auto second = library.filePath("Example/Season 1/Example.S01E02.nfo");
    constexpr auto showNfo = "<tvshow><title>Example Show</title></tvshow>";
    constexpr auto firstNfo =
        "<episodedetails><title>First Episode</title><season>1</season><episode>1</episode></episodedetails>";
    constexpr auto secondNfo =
        "<episodedetails><title>Second Episode</title><season>1</season><episode>2</episode></episodedetails>";
    writeFile(show, showNfo);
    writeFile(first, firstNfo);
    writeFile(second, secondNfo);
    writeFile(library.filePath("Example/Season 1/Example.S01E01.mkv"), {});
    writeFile(library.filePath("Example/Season 1/Example.S01E02.mkv"), {});

    INFO("Library: " << library.absolutePath().toStdString());
    temp.setAutoRemove(false);
    runLibraryWindow(QDir(temp.filePath("profile")), library, Workflow::EpisodeSave);
    REQUIRE(readFile(show) == showNfo);
    REQUIRE(readFile(first) == firstNfo);
    REQUIRE(nfoTitle(readFile(second), "episodedetails") == "Updated Episode");
    temp.setAutoRemove(true);
}

TEST_CASE("Concert and album titles persist after reopening", "[ui][library]")
{
    const auto type = GENERATE(LibraryType::Concert, LibraryType::Album);
    const bool album = type == LibraryType::Album;
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QDir library(temp.filePath("library"));
    QString sidecar;
    Workflow mode;
    if (album) {
        mode = Workflow::AlbumEdit;
        REQUIRE(library.mkpath("Example Artist/Example Album"));
        writeFile(library.filePath("Example Artist/artist.nfo"), "<artist><name>Example Artist</name></artist>");
        sidecar = library.filePath("Example Artist/Example Album/album.nfo");
        writeFile(sidecar, "<album><title>Original Title</title><artist>Example Artist</artist></album>");
    } else {
        mode = Workflow::ConcertEdit;
        REQUIRE(library.mkpath("Example Concert"));
        writeFile(library.filePath("Example Concert/Example.mkv"), {});
        sidecar = library.filePath("Example Concert/Example.nfo");
        writeFile(sidecar, "<musicvideo><title>Original Title</title></musicvideo>");
    }

    INFO("Library: " << library.absolutePath().toStdString());
    temp.setAutoRemove(false);
    runLibraryWindow(QDir(temp.filePath("edit")), library, mode);
    REQUIRE(nfoTitle(readFile(sidecar), album ? "album" : "musicvideo") == "Updated Title");
    runLibraryWindow(QDir(temp.filePath("reopen")), library, album ? Workflow::AlbumReopen : Workflow::ConcertReopen);
    temp.setAutoRemove(true);
}

TEST_CASE("Library window in an isolated profile", "[.ui-worker]")
{
    const auto profilePath = qEnvironmentVariable("MEDIAELCH_UI_PROFILE");
    const auto libraryPath = qEnvironmentVariable("MEDIAELCH_UI_LIBRARY");
    const auto mode = parseWorkflow(qEnvironmentVariable("MEDIAELCH_UI_MODE"));
    REQUIRE(!profilePath.isEmpty());
    REQUIRE(!libraryPath.isEmpty());
    const bool album = mode == Workflow::AlbumEdit || mode == Workflow::AlbumReopen;
    const bool concert = mode == Workflow::ConcertEdit || mode == Workflow::ConcertReopen;
    const QDir profile(profilePath);
    const QDir library(libraryPath);
    INFO("Qt " << qVersion() << ", workflow " << workflowName(mode).toStdString() << ", profile "
               << profilePath.toStdString());

    auto* settings = configureLibraryProfile(profile, library, mode);

    MainWindowConfiguration config(*settings);
    config.init();
    MainWindow window(config);
    window.resize(1100, 750);
    waitForLibraryScan(window);

    if (album || concert) {
        const auto operation =
            mode == Workflow::AlbumReopen || mode == Workflow::ConcertReopen ? Operation::Reopen : Operation::Edit;
        checkLibraryTitle(window, album ? LibraryType::Album : LibraryType::Concert, operation);
        return;
    }
    if (mode == Workflow::EpisodeSave) {
        checkEpisodeSave(window);
        return;
    }

    checkMovieWorkflow(window, library, mode);
}
