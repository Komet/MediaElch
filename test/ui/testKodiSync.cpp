#include "test/test_helpers.h"

#include "globals/Manager.h"
#include "test/ui/UiTestHelpers.h"
#include "ui/media_center/KodiSync.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <QPointer>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <memory>

namespace {

constexpr const char* worker = "Kodi sync in an isolated profile";

void configureProfile()
{
    const QString profile = qEnvironmentVariable("MEDIAELCH_UI_PROFILE");
    REQUIRE_FALSE(profile.isEmpty());

    QCoreApplication::setOrganizationName("MediaElch");
    QCoreApplication::setApplicationName("MediaElch Renamer Test");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, profile + "/config");
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, profile + "/system-config");
    REQUIRE_FALSE(QFile::exists(Settings::applicationDir() + "/advancedsettings.xml"));

    Settings* settings = Settings::instance();
    REQUIRE(settings->settings()->fileName().startsWith(profile + '/'));
    REQUIRE(settings->databaseDir().toString().startsWith(profile + '/'));
    settings->loadSettings();
    settings->setAutoLoadStreamDetails(false);
    QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", 1));
}

class LocalOnlyProxyFactory : public QNetworkProxyFactory
{
public:
    QList<QNetworkProxy> queryProxy(const QNetworkProxyQuery& query) override
    {
        if (query.url().host() == "127.0.0.1") {
            return {QNetworkProxy(QNetworkProxy::NoProxy)};
        }
        return {QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", 1)};
    }
};

class KodiServer : public QObject
{
public:
    QTcpServer server;
    QJsonArray movies;
    QVector<QJsonObject> requests;
    QString failedMethod;
    bool malformed = false;
    bool httpFailure = false;
    bool omitEmptyList = false;
    QString heldMethod;
    struct PendingResponse
    {
        QPointer<QTcpSocket> socket;
        QByteArray body;
    };
    QVector<PendingResponse> pending;

    KodiServer()
    {
        REQUIRE(server.listen(QHostAddress::LocalHost, 0));
        connect(&server, &QTcpServer::newConnection, this, &KodiServer::acceptConnections);
    }

    void respond(QTcpSocket* socket, const QByteArray& body)
    {
        const QByteArray status = httpFailure ? "503 Unavailable" : "200 OK";
        socket->write("HTTP/1.1 " + status + "\r\nContent-Type: application/json\r\nContent-Length: "
                      + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
        socket->disconnectFromHost();
    }

    void releaseFirst()
    {
        REQUIRE_FALSE(pending.isEmpty());
        const PendingResponse response = pending.takeFirst();
        REQUIRE(response.socket);
        respond(response.socket, response.body);
    }

    QVector<QJsonObject> calls(const QString& method) const
    {
        QVector<QJsonObject> calls;
        for (const QJsonObject& request : requests) {
            if (request.value("method").toString() == method) {
                calls.append(request);
            }
        }
        return calls;
    }

    void movie(int id, const QString& file, int playCount = 3)
    {
        movies.append(QJsonObject{
            {"movieid", id}, {"file", file}, {"playcount", playCount}, {"lastplayed", "2026-01-02T03:04:05"}});
    }

private:
    void acceptConnections()
    {
        while (server.hasPendingConnections()) {
            QTcpSocket* socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, this, [this, socket]() { readRequest(socket); });
        }
    }

    void readRequest(QTcpSocket* socket)
    {
        const QByteArray data = socket->property("requestData").toByteArray() + socket->readAll();
        socket->setProperty("requestData", data);
        const int end = qsizetype_to_int(data.indexOf("\r\n\r\n"));
        if (end < 0 || socket->property("answered").toBool()) {
            return;
        }

        int length = -1;
        for (const QByteArray& line : data.left(end).split('\n')) {
            if (line.toLower().startsWith("content-length:")) {
                length = line.mid(line.indexOf(':') + 1).trimmed().toInt();
            }
        }
        if (length < 0 || data.size() < end + 4 + length) {
            return;
        }
        socket->setProperty("answered", true);

        const QJsonObject request = QJsonDocument::fromJson(data.mid(end + 4, length)).object();
        requests.append(request);
        const QByteArray body = responseBody(request);
        if (request.value("method").toString() == heldMethod) {
            pending.append({socket, body});
        } else {
            respond(socket, body);
        }
    }

    ELCH_NODISCARD QByteArray responseBody(const QJsonObject& request) const
    {
        const QString method = request.value("method").toString();
        QJsonObject response{{"jsonrpc", "2.0"}, {"id", request.value("id")}};
        if (method == failedMethod) {
            response.insert("error", QJsonObject{{"code", -32603}, {"message", "Synthetic Kodi failure"}});
        } else if (method == "VideoLibrary.GetMovies") {
            response.insert("result",
                omitEmptyList && movies.isEmpty() ? QJsonObject{{"limits", QJsonObject{{"total", 0}}}}
                                                  : QJsonObject{{"movies", movies}});
        } else {
            response.insert("result", "OK");
        }

        return malformed ? QByteArray("not JSON") : QJsonDocument(response).toJson();
    }
};

struct SyncFixture
{
    QTemporaryDir library;
    KodiServer server;
    std::unique_ptr<KodiSync> dialog;

    SyncFixture()
    {
        REQUIRE(library.isValid());
        QNetworkProxyFactory::setApplicationProxyFactory(new LocalOnlyProxyFactory);
        mediaelch::KodiSyncSettings* settings = Manager::instance()->kodiSyncSettings();
        settings->setXbmcHost("127.0.0.1");
        settings->setXbmcPort(server.server.serverPort());
        settings->setXbmcUser({});
        settings->setXbmcPassword({});
        dialog = std::make_unique<KodiSync>(*settings);
        dialog->show();
    }

    ~SyncFixture() { Manager::instance()->movieModel()->clear(); }

    Movie* movie(const QStringList& files, bool syncNeeded = true)
    {
        Movie* movie = new Movie;
        movie->setFiles(mediaelch::FileList(files));
        movie->setTitle("Sync test");
        movie->setPlayCount(9);
        movie->setSyncNeeded(syncNeeded);
        Manager::instance()->movieModel()->addMovie(movie);
        return movie;
    }

    QString path(const QString& file) const { return library.filePath(file); }

    void start(bool watched = false)
    {
        QRadioButton* radio =
            test::requireChild<QRadioButton>(*dialog, watched ? "radioGetWatched" : "radioUpdateContents");
        QTest::mouseClick(radio, Qt::LeftButton, Qt::NoModifier, QPoint(8, radio->height() / 2));
        REQUIRE(radio->isChecked());
        QTest::mouseClick(test::requireChild<QPushButton>(*dialog, "buttonSync"), Qt::LeftButton);
    }

    void waitUntil(const std::function<bool()>& condition) { REQUIRE(QTest::qWaitFor(condition, 5000)); }

    void waitFinished()
    {
        QPushButton* button = test::requireChild<QPushButton>(*dialog, "buttonSync");
        waitUntil([button]() { return button->isEnabled(); });
    }
};

} // namespace

TEST_CASE("Kodi sync matches library items and preserves pending changes on failures", "[ui][kodi_sync]")
{
    const char* section = GENERATE("watched matches duplicate filenames",
        "stack matching ignores case and order",
        "ambiguous short stacks stay pending",
        "contents removes only changed items",
        "RPC failures stay pending",
        "malformed responses stay pending",
        "cancel queued scan",
        "watched preserves blocked signals",
        "HTTP failures stay pending",
        "empty Kodi library is scanned",
        "clean validates acknowledgements",
        "late responses cannot complete a new sync");
    CAPTURE(section);

    QTemporaryDir profile;
    REQUIRE(profile.isValid());

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("MEDIAELCH_UI_PROFILE", profile.path());
    env.insert("XDG_CONFIG_HOME", profile.filePath("config"));
    env.insert("XDG_CONFIG_DIRS", profile.filePath("system-config"));
    env.insert("XDG_DATA_HOME", profile.filePath("data"));
    env.insert("XDG_CACHE_HOME", profile.filePath("cache"));

    QProcess process;
    process.setProcessEnvironment(env);
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(QCoreApplication::applicationFilePath(), {worker, "--section", section, "--warn", "NoTests"});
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
TEST_CASE("Kodi sync in an isolated profile", "[.kodi-sync-worker]")
{
    configureProfile();
    SyncFixture fixture;

    SECTION("watched matches duplicate filenames")
    {
        Movie* movie = fixture.movie({fixture.path("A/shared.mkv")});
        Movie* missing = fixture.movie({fixture.path("missing.mkv")});
        fixture.server.movie(10, R"(C:\Kodi\A\shared.mkv)", 4);
        fixture.server.movie(11, "smb://server/B/shared.mkv", 8);

        fixture.start(true);
        fixture.waitFinished();

        CHECK(movie->playCount() == 4);
        CHECK(movie->lastPlayed() == QDateTime::fromString("2026-01-02T03:04:05", Qt::ISODate));
        CHECK_FALSE(movie->syncNeeded());
        CHECK(missing->playCount() == 9);
        CHECK(missing->syncNeeded());
        CHECK(fixture.server.calls("VideoLibrary.RemoveMovie").isEmpty());
        CHECK(fixture.server.calls("VideoLibrary.Scan").isEmpty());
    }

    SECTION("stack matching ignores case and order")
    {
        Movie* movie = fixture.movie({fixture.path("Movie/CD1.mkv"), fixture.path("Movie/CD2.mkv")});
        fixture.server.movie(10, "stack://smb://server/movie/cd2.MKV , smb://server/movie/cd1.MKV", 4);

        fixture.start(true);
        fixture.waitFinished();

        CHECK(movie->playCount() == 4);
        CHECK_FALSE(movie->syncNeeded());
    }

    SECTION("ambiguous short stacks stay pending")
    {
        Movie* movie = fixture.movie({"one.mkv", "two.mkv"});
        fixture.server.movie(10, "stack://one.mkv , two.mkv", 4);
        fixture.server.movie(11, "stack://one.mkv , two.mkv", 8);

        fixture.start(true);
        fixture.waitFinished();

        CHECK(movie->playCount() == 9);
        CHECK(movie->syncNeeded());
    }

    SECTION("contents removes only changed items")
    {
        Movie* changed = fixture.movie({fixture.path("changed.mkv")});
        Movie* unchanged = fixture.movie({fixture.path("unchanged.mkv")}, false);
        fixture.server.movie(10, "smb://server/changed.mkv");
        fixture.server.movie(11, "smb://server/unchanged.mkv");

        fixture.start();
        fixture.waitFinished();

        const QVector<QJsonObject> removals = fixture.server.calls("VideoLibrary.RemoveMovie");
        REQUIRE(removals.size() == 1);
        CHECK(removals.first().value("params").toObject().value("movieid").toInt() == 10);
        CHECK(fixture.server.calls("VideoLibrary.Scan").size() == 1);
        CHECK_FALSE(changed->syncNeeded());
        CHECK_FALSE(unchanged->syncNeeded());
    }

    SECTION("RPC failures stay pending")
    {
        const char* method = GENERATE("VideoLibrary.GetMovies", "VideoLibrary.RemoveMovie", "VideoLibrary.Scan");
        CAPTURE(method);
        Movie* movie = fixture.movie({fixture.path("changed.mkv")});
        fixture.server.movie(10, "smb://server/changed.mkv");
        fixture.server.failedMethod = method;

        fixture.start();
        fixture.waitFinished();

        CHECK(movie->syncNeeded());
        CHECK(test::requireChild<QLabel>(*fixture.dialog, "status")->text().startsWith("Error:"));
        if (QString(method) != "VideoLibrary.Scan") {
            CHECK(fixture.server.calls("VideoLibrary.Scan").isEmpty());
        }
    }

    SECTION("malformed responses stay pending")
    {
        Movie* movie = fixture.movie({fixture.path("changed.mkv")});
        fixture.server.malformed = true;

        fixture.start();
        fixture.waitFinished();

        CHECK(movie->syncNeeded());
        CHECK(fixture.server.calls("VideoLibrary.RemoveMovie").isEmpty());
        CHECK(fixture.server.calls("VideoLibrary.Scan").isEmpty());
        CHECK(test::requireChild<QLabel>(*fixture.dialog, "status")->text().startsWith("Error:"));
    }

    SECTION("cancel queued scan")
    {
        Movie* movie = fixture.movie({fixture.path("changed.mkv")});
        fixture.server.movie(10, "smb://server/changed.mkv");
        fixture.start();
        QProgressBar* progress = test::requireChild<QProgressBar>(*fixture.dialog, "progressBar");
        fixture.waitUntil([progress]() { return progress->value() == 1; });

        fixture.dialog->reject();
        QTest::qWait(1700); // Exceed the production scan delay to detect a queued request after cancellation.

        CHECK(movie->syncNeeded());
        CHECK(fixture.server.calls("VideoLibrary.Scan").isEmpty());
    }

    SECTION("watched preserves blocked signals")
    {
        Movie* movie = fixture.movie({fixture.path("changed.mkv")});
        movie->blockSignals(true);
        fixture.server.movie(10, "smb://server/changed.mkv", 4);

        fixture.start(true);
        fixture.waitFinished();

        CHECK(movie->playCount() == 4);
        CHECK(movie->signalsBlocked());
    }

    SECTION("HTTP failures stay pending")
    {
        Movie* movie = fixture.movie({fixture.path("changed.mkv")});
        fixture.server.httpFailure = true;

        fixture.start();
        fixture.waitFinished();

        CHECK(movie->syncNeeded());
        CHECK(fixture.server.calls("VideoLibrary.RemoveMovie").isEmpty());
        CHECK(fixture.server.calls("VideoLibrary.Scan").isEmpty());
        CHECK(test::requireChild<QLabel>(*fixture.dialog, "status")->text().startsWith("Error:"));
    }

    SECTION("empty Kodi library is scanned")
    {
        const bool omitList = GENERATE(false, true);
        Movie* movie = fixture.movie({fixture.path("new.mkv")});
        fixture.server.omitEmptyList = omitList;

        fixture.start();
        fixture.waitFinished();

        CHECK(fixture.server.calls("VideoLibrary.RemoveMovie").isEmpty());
        CHECK(fixture.server.calls("VideoLibrary.Scan").size() == 1);
        CHECK_FALSE(movie->syncNeeded());
    }

    SECTION("clean validates acknowledgements")
    {
        const bool failure = GENERATE(false, true);
        Movie* movie = fixture.movie({fixture.path("changed.mkv")});
        fixture.server.failedMethod = failure ? "VideoLibrary.Clean" : "";
        QRadioButton* radio = test::requireChild<QRadioButton>(*fixture.dialog, "radioClean");

        QTest::mouseClick(radio, Qt::LeftButton, Qt::NoModifier, QPoint(8, radio->height() / 2));
        REQUIRE(radio->isChecked());
        QTest::mouseClick(test::requireChild<QPushButton>(*fixture.dialog, "buttonSync"), Qt::LeftButton);
        fixture.waitFinished();

        CHECK(fixture.server.calls("VideoLibrary.Clean").size() == 1);
        CHECK(fixture.server.calls("VideoLibrary.GetMovies").isEmpty());
        CHECK(movie->syncNeeded()); // Cleaning does not import pending metadata changes.
        CHECK(test::requireChild<QLabel>(*fixture.dialog, "status")->text().startsWith("Error:") == failure);
    }

    SECTION("late responses cannot complete a new sync")
    {
        Movie* movie = fixture.movie({fixture.path("changed.mkv")});
        fixture.server.movie(10, "smb://server/changed.mkv", 4);
        fixture.server.heldMethod = "VideoLibrary.GetMovies";
        fixture.start(true);
        fixture.waitUntil([&]() { return fixture.server.pending.size() == 1; });
        fixture.dialog->reject();

        fixture.server.movies = QJsonArray{};
        fixture.server.movie(10, "smb://server/changed.mkv", 8);
        fixture.dialog->show();
        fixture.start(true);
        fixture.waitUntil([&]() { return fixture.server.pending.size() == 2; });

        fixture.server.releaseFirst();
        QTest::qWait(100); // Deliver the canceled request while the current request remains held.

        CHECK(movie->playCount() == 9);
        CHECK(movie->syncNeeded());
        CHECK_FALSE(test::requireChild<QPushButton>(*fixture.dialog, "buttonSync")->isEnabled());

        fixture.server.releaseFirst();
        fixture.waitFinished();

        CHECK(movie->playCount() == 8);
        CHECK_FALSE(movie->syncNeeded());
    }
}
