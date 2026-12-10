#include "media/ImageCache.h"

#include "log/Log.h"
#include "media/ImageUtils.h"

#include <QDir>
#include <QFileInfo>
#include <QtConcurrent>

ImageCache::ImageCache(mediaelch::DirectoryPath cacheDirectory, QObject* parent) : QObject(parent)
{
    if (cacheDirectory.isValid()) {
        const mediaelch::DirectoryPath images = cacheDirectory.subDir("images");
        if (QDir().mkpath(images.toString())) {
            m_cacheDir = images;
        }
    }
    qCDebug(generic) << "[ImageCache] Using cache directory:" << m_cacheDir;
}

void ImageCache::invalidateImages(const mediaelch::FilePath& path)
{
    if (!m_cacheDir.isValid()) {
        return;
    }

    QDir dir = m_cacheDir.dir();
    const QStringList entries = dir.entryList({mediaelch::pathHash(path) + "*"});
    for (const QString& file : entries) {
        QFile f(dir.absolutePath() + "/" + file);
        f.remove();
    }
}

void ImageCache::clearCache()
{
    if (!m_cacheDir.isValid()) {
        return;
    }
    const auto entries = m_cacheDir.dir().entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
    for (const QFileInfo& file : entries) {
        QFile(file.absoluteFilePath()).remove();
    }
}

std::unique_ptr<mediaelch::AsyncImage> ImageCache::loadImageAsync(const mediaelch::FilePath& path, QSize targetSize)
{
    return mediaelch::AsyncImage::fromPathCached(m_cacheDir, path, targetSize);
}
