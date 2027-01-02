#include "ArtworkManager.h"

#include <QImageReader>
#include <QUrl>
#include <algorithm>
#include <array>
#include <cmath>
#include "Logging.h"

#include "../database/DatabaseManager.h"

#include <QDir>
#include <QByteArray>
#include <QFile>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QUrl>

namespace {
QString imageExtension(const QByteArray &contentType, const QByteArray &bytes)
{
    const QByteArray mime = contentType.split(';').first().trimmed().toLower();
    if (mime == "image/jpeg" || mime == "image/jpg") return QStringLiteral("jpg");
    if (mime == "image/png") return QStringLiteral("png");
    if (mime == "image/webp") return QStringLiteral("webp");
    if (mime == "image/gif") return QStringLiteral("gif");

    if (bytes.startsWith(QByteArray::fromHex("ffd8ff"))) return QStringLiteral("jpg");
    if (bytes.startsWith(QByteArray::fromHex("89504e470d0a1a0a"))) return QStringLiteral("png");
    if (bytes.startsWith("GIF87a") || bytes.startsWith("GIF89a")) return QStringLiteral("gif");
    if (bytes.size() >= 12 && bytes.startsWith("RIFF")
        && bytes.mid(8, 4) == "WEBP") return QStringLiteral("webp");
    return {};
}
}

ArtworkManager::ArtworkManager(DatabaseManager *database,
                               const QString &artworkDirectory,
                               QObject *parent)
    : QObject(parent),
      m_database(database),
      m_artworkDirectory(artworkDirectory)
{
}

void ArtworkManager::downloadArtwork(int gameId, const QString &artworkUrl)
{
    qCDebug(lcArtwork) << "Artwork download requested for library game:" << gameId;
    const QUrl url(artworkUrl);
    if (!m_database || gameId <= 0 || !url.isValid()
        || url.scheme() != QStringLiteral("https") || url.host().isEmpty()) {
        qCWarning(lcArtwork) << "Rejected invalid artwork request for game" << gameId;
        emit artworkFailed(gameId, QStringLiteral("A valid HTTPS artwork URL and local game are required."));
        return;
    }

    QNetworkRequest request(url);
    request.setRawHeader("Accept", "image/*");
    request.setTransferTimeout(20000);
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, gameId]() {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError) {
            const QString message = QStringLiteral("Artwork download failed (HTTP %1): %2")
                                        .arg(status).arg(reply->errorString());
            reply->deleteLater();
            qCWarning(lcArtwork) << "Artwork request failed for game" << gameId << ":" << message;
            emit artworkFailed(gameId, message);
            return;
        }

        const QByteArray bytes = reply->readAll();
        const QString extension = imageExtension(reply->header(QNetworkRequest::ContentTypeHeader).toByteArray(), bytes);
        reply->deleteLater();

        if (bytes.isEmpty() || bytes.size() > 20 * 1024 * 1024 || extension.isEmpty()) {
            qCWarning(lcArtwork) << "Artwork response rejected for game" << gameId
                                 << "bytes:" << bytes.size();
            emit artworkFailed(gameId, QStringLiteral("The artwork response was empty, too large, or not a supported image."));
            return;
        }

        if (!QDir().mkpath(m_artworkDirectory)) {
            qCCritical(lcArtwork) << "Could not create artwork cache directory:" << m_artworkDirectory;
            emit artworkFailed(gameId, QStringLiteral("Unable to create the local artwork cache directory."));
            return;
        }

        const QString path = QDir(m_artworkDirectory)
                                 .filePath(QString::number(gameId) + "." + extension);
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()
            || !file.commit()) {
            const QString error = file.errorString();
            qCCritical(lcArtwork) << "Could not save artwork for game" << gameId << ":" << error;
            emit artworkFailed(gameId, QStringLiteral("Unable to save artwork: %1").arg(error));
            return;
        }

        if (!m_database->setArtworkPath(gameId, path)) {
            QFile::remove(path);
            qCCritical(lcArtwork) << "Could not update artwork path for game" << gameId
                                  << ":" << m_database->lastError();
            emit artworkFailed(gameId, m_database->lastError());
            return;
        }

        qCDebug(lcArtwork) << "Artwork saved for game" << gameId;
        emit artworkSaved(gameId, path);
    });
}

QString ArtworkManager::coverColor(const QString &path)
{
    if (path.isEmpty())
        return {};
    const auto cached = m_coverColors.constFind(path);
    if (cached != m_coverColors.constEnd())
        return cached.value().isValid() ? cached.value().name() : QString();
    const QUrl url(path);
    const QString file = url.isLocalFile() ? url.toLocalFile() : path;
    QImageReader reader(file);
    // A tiny copy is plenty for a colour, and JPEG decodes one cheaply.
    const QSize size = reader.size();
    if (size.isValid() && size.width() > 0 && size.height() > 0)
        reader.setScaledSize(size.scaled(32, 32, Qt::KeepAspectRatio));
    const QColor colour = dominantColor(reader.read());
    m_coverColors.insert(path, colour);
    return colour.isValid() ? colour.name() : QString();
}

QColor ArtworkManager::dominantColor(const QImage &source)
{
    if (source.isNull())
        return {};
    const QImage image = source.width() > 48 || source.height() > 48
        ? source.scaled(32, 32, Qt::KeepAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32)
        : source.convertToFormat(QImage::Format_ARGB32);
    // Twelve hue families; each pixel counts by how colourful it is, so the
    // white boxes, black bars and grey logos around a cover don't decide it.
    struct Bucket { double weight = 0, r = 0, g = 0, b = 0; };
    std::array<Bucket, 12> buckets{};
    double total = 0;
    for (int y = 0; y < image.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QColor pixel = QColor::fromRgba(line[x]);
            if (pixel.alpha() < 128)
                continue;
            const double saturation = pixel.hsvSaturationF();
            const double value = pixel.valueF();
            if (saturation < 0.2 || value < 0.18)
                continue;
            const double weight = saturation * value;
            const int hue = std::max(0, pixel.hsvHue());
            Bucket &bucket = buckets[static_cast<size_t>(hue / 30) % 12];
            bucket.weight += weight;
            bucket.r += pixel.redF() * weight;
            bucket.g += pixel.greenF() * weight;
            bucket.b += pixel.blueF() * weight;
            total += weight;
        }
    }
    const Bucket *best = &buckets[0];
    for (const Bucket &bucket : buckets) {
        if (bucket.weight > best->weight)
            best = &bucket;
    }
    // Too little colour overall (a mostly white or grey cover): no tint.
    const double pixels = double(image.width()) * image.height();
    if (best->weight <= 0 || total < pixels * 0.04)
        return {};
    QColor colour = QColor::fromRgbF(float(best->r / best->weight), float(best->g / best->weight),
                                     float(best->b / best->weight));
    // Bright and clear enough to read as light, never neon.
    const float hue = colour.hsvHueF();
    const float saturation = std::clamp(colour.hsvSaturationF(), 0.45f, 0.85f);
    return QColor::fromHsvF(hue < 0 ? 0 : hue, saturation, 0.9f);
}

