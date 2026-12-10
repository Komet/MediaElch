#include "test/test_helpers.h"

#include "media/ImageCache.h"
#include "media/ImageUtils.h"

#include <QFile>
#include <QTemporaryDir>

TEST_CASE("Image caches use independent injected directories", "[media][image_cache]")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const mediaelch::DirectoryPath firstDirectory(directory.filePath("first/nested"));
    const mediaelch::DirectoryPath secondDirectory(directory.filePath("second/nested"));
    ImageCache first(firstDirectory);
    ImageCache second(secondDirectory);
    const mediaelch::FilePath source(directory.filePath("poster.png"));
    const QString cacheName = mediaelch::pathHash(source) + "_100_100.png";
    const QString firstImage = firstDirectory.subDir("images").filePath(cacheName);
    const QString secondImage = secondDirectory.subDir("images").filePath(cacheName);
    for (const QString& path : {firstImage, secondImage}) {
        QFile file(path);
        REQUIRE(file.open(QIODevice::WriteOnly));
        REQUIRE(file.write("cached image") > 0);
    }

    SECTION("Invalidation only removes entries in its cache")
    {
        first.invalidateImages(source);
    }

    SECTION("Clearing only removes entries in its cache")
    {
        first.clearCache();
    }

    CHECK_FALSE(QFile::exists(firstImage));
    CHECK(QFile::exists(secondImage));
}
