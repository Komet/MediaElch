#include "test/test_helpers.h"

#include "media/MediaInfoFile.h"
#include "media/StreamDetails.h"
#include "test/helpers/resource_dir.h"

#include <QFile>
#include <QTemporaryDir>

TEST_CASE("MediaInfo reads video, audio and subtitle streams", "[media][mediainfo]")
{
    REQUIRE(MediaInfoFile::hasMediaInfo());

    const auto path = test::resourceDir().filePath("media/streams.mkv");
    REQUIRE(QFile::exists(path));

    MediaInfoFile file(path, {});
    REQUIRE(file.isReady());

    CHECK(file.videoStreamCount() == 1);
    CHECK(file.audioStreamCount() == 2);
    CHECK(file.subtitleCount() == 1);

    CHECK(file.videoWidth(0) == 32);
    CHECK(file.videoHeight(0) == 24);
    CHECK(file.aspectRatio(0) == Approx(4.0 / 3.0).margin(0.001));

    CHECK(file.codec(0) == "MPEG Video");
    CHECK(file.format(0) == "mpeg2");
    CHECK(file.scanType(0) == "progressive");
    CHECK(file.hdrType(0).isEmpty());
    CHECK(file.stereoFormat(0).isEmpty());

    // AC-3 frames may extend the container duration slightly beyond 200 ms.
    CHECK(file.duration(0).count() >= 200);
    CHECK(file.duration(0).count() <= 250);

    CHECK(file.audioCodec(0) == "ac3");
    CHECK(file.audioCodec(1) == "flac");
    CHECK(file.audioChannels(0) == "2");
    CHECK(file.audioChannels(1) == "2");
    CHECK(file.audioLanguage(0) == "eng");
    CHECK(file.audioLanguage(1) == "deu");

    CHECK(file.subtitleLang(0) == "fra");

    SECTION("invalid stream indices return empty values")
    {
        for (const int index : {-1, 100}) {
            CAPTURE(index);

            CHECK(file.duration(index).count() == 0);

            CHECK(file.videoWidth(index) == 0);
            CHECK(file.videoHeight(index) == 0);
            CHECK(file.aspectRatio(index) == 0);

            CHECK(file.format(index).isEmpty());
            CHECK(file.scanType(index).isEmpty());
            CHECK(file.hdrType(index).isEmpty());
            CHECK(file.stereoFormat(index).isEmpty());

            CHECK(file.audioCodec(index).isEmpty());
            CHECK(file.audioLanguage(index).isEmpty());
            CHECK(file.audioChannels(index).isEmpty());

            CHECK(file.subtitleLang(index).isEmpty());
        }
    }
    SECTION("codec mappings are supplied per operation")
    {
        const mediaelch::MediaInfoConfig config{{{"ac3", "custom-audio"}}, {{"mpeg2", "custom-video"}}};

        SECTION("File readers use independent configurations")
        {
            MediaInfoFile configured(path, config);
            MediaInfoFile defaults(path, {});

            CHECK(configured.audioCodec(0) == "custom-audio");
            CHECK(configured.audioCodec(1) == "flac");
            CHECK(configured.format(0) == "custom-video");
            CHECK(defaults.audioCodec(0) == "ac3");
            CHECK(defaults.format(0) == "mpeg2");
        }

        SECTION("Stream loading forwards the operation configuration")
        {
            StreamDetails streams(nullptr, mediaelch::FileList{mediaelch::FilePath(path)});

            REQUIRE(streams.loadStreamDetails(config));

            CHECK(streams.videoDetails().value(StreamDetails::VideoDetails::Codec) == "custom-video");
            REQUIRE(streams.audioDetails().size() == 2);
            CHECK(streams.audioDetails().at(0).value(StreamDetails::AudioDetails::Codec) == "custom-audio");
            CHECK(streams.audioDetails().at(1).value(StreamDetails::AudioDetails::Codec) == "flac");
        }
    }
}

TEST_CASE("MediaInfo handles missing and invalid media without streams", "[media][mediainfo]")
{
    REQUIRE(MediaInfoFile::hasMediaInfo());

    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const auto path = directory.filePath("invalid.mkv");

    SECTION("missing file")
    {
    }

    SECTION("invalid file")
    {
        QFile invalid(path);
        REQUIRE(invalid.open(QIODevice::WriteOnly));
        REQUIRE(invalid.write("This is not a media container") > 0);
    }

    MediaInfoFile file(path, {});

    // isReady() describes the library, not whether a media file was recognized.
    CHECK(file.videoStreamCount() == 0);
    CHECK(file.audioStreamCount() == 0);
    CHECK(file.subtitleCount() == 0);
    CHECK(file.duration(0).count() == 0);

    CHECK(file.videoWidth(0) == 0);
    CHECK(file.videoHeight(0) == 0);
    CHECK(file.format(0).isEmpty());

    CHECK(file.audioCodec(0).isEmpty());

    CHECK(file.subtitleLang(0).isEmpty());
}
