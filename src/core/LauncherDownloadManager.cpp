#include "LauncherDownloadManager.h"

#include "PlatformManager.h"
#include "Logging.h"
#include "NetworkErrors.h"

#include <QtConcurrent/QtConcurrentRun>
#include <QFile>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>
#include <QVariantMap>
#include <QUuid>
#include <QUrl>

#include <filesystem>
#include <memory>

namespace {
// Files RecompStation writes into every install.
const QStringList kInstallMarkers{QStringLiteral(".recompstation-managed"),
                                  QStringLiteral(".recompstation-install"),
                                  QStringLiteral(".recompstation-files"),
                                  QStringLiteral(".recompstation-release"),
                                  QStringLiteral(".recompstation-launch.json"),
                                  QStringLiteral(".recompstation-flatpak"),
                                  QStringLiteral(".recompstation-placed")};
// Where an update keeps the old version while the two are swapped.
const QString kPreviousPrefix = QStringLiteral(".previous-");

// Every file in a folder as relative paths, without following links.
QStringList relativeFiles(const QString &root)
{
    QStringList files;
    QDirIterator it(root, QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        if (it.fileInfo().isSymLink())
            continue;
        const QString relative = QDir(root).relativeFilePath(it.filePath());
        if (!kInstallMarkers.contains(relative))
            files.append(relative);
    }
    return files;
}

// Whether two files hold the same game: the same size, and the same first
// and last megabyte (a disc image is never compared whole).
bool sameContent(const QString &first, const QString &second)
{
    QFile a(first), b(second);
    if (a.size() != b.size() || !a.open(QIODevice::ReadOnly) || !b.open(QIODevice::ReadOnly))
        return false;
    constexpr qint64 chunk = 1024 * 1024;
    if (a.read(chunk) != b.read(chunk))
        return false;
    const qint64 tail = qMax<qint64>(0, a.size() - chunk);
    return a.seek(tail) && b.seek(tail) && a.read(chunk) == b.read(chunk);
}

// A save pattern ("saves/", "user/*/saves/", "*.sav") matches a file's
// path in the launcher's folder: a pattern ending in / takes everything
// under that folder, any other the file itself (wildcards stay inside one
// folder level).
bool matchesSavePattern(const QString &relative, const QString &pattern)
{
    if (pattern.isEmpty() || pattern.contains(QStringLiteral("..")) || pattern.startsWith(QLatin1Char('/'))
        || pattern.contains(QLatin1Char('\\')))
        return false;
    QString expression;
    for (const QChar character : pattern) {
        if (character == QLatin1Char('*'))
            expression += QStringLiteral("[^/]*");
        else if (character == QLatin1Char('?'))
            expression += QStringLiteral("[^/]");
        else
            expression += QRegularExpression::escape(QString(character));
    }
    if (pattern.endsWith(QLatin1Char('/')))
        expression += QStringLiteral(".*");
    const QRegularExpression matcher(QRegularExpression::anchoredPattern(expression),
                                     QRegularExpression::CaseInsensitiveOption);
    return matcher.match(relative).hasMatch();
}

// Moves one file, replacing what is at the destination. Both sit under
// RecompStation's data folder, so a rename is enough.
bool moveReplacing(const QString &source, const QString &destination)
{
    if (!QDir().mkpath(QFileInfo(destination).absolutePath()))
        return false;
    if (QFileInfo::exists(destination) && !QFile::remove(destination))
        return false;
    return QFile::rename(source, destination);
}

void removeEmptyFolders(const QString &root)
{
    QDirIterator it(root, QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
    QStringList folders;
    while (it.hasNext())
        folders.prepend(it.next());
    for (const QString &folder : std::as_const(folders))
        QDir().rmdir(folder);
    QDir().rmdir(root);
}
constexpr qint64 MaximumDownloadSize = 8LL * 1024LL * 1024LL * 1024LL;
}

struct LauncherDownloadManager::Download
{
    int requestId = 0;
    QString projectId;
    QString assetName;
    QString targetPath;
    qint64 expectedSize = -1;
    qint64 bytesReceived = 0;
    QString expectedSha256;
    QCryptographicHash hash{QCryptographicHash::Sha256};
    QSaveFile file;
    QPointer<QNetworkReply> reply;
};

LauncherDownloadManager::LauncherDownloadManager(
    PlatformManager *platformManager,
    QObject *parent
)
    : QObject(parent),
      m_platformManager(platformManager)
{
}

LauncherDownloadManager::~LauncherDownloadManager()
{
    const auto downloads = m_downloads;
    m_downloads.clear();
    for (Download *download : downloads) {
        if (download->reply)
            download->reply->abort();
        download->file.cancelWriting();
        delete download;
    }
}

int LauncherDownloadManager::downloadAsset(
    const QString &projectId,
    const QString &assetName,
    const QString &downloadUrl,
    qint64 expectedSize,
    const QString &expectedSha256
)
{
    const int requestId = m_nextRequestId++;
    qCInfo(lcLauncher) << "Launcher asset download requested:" << projectId << assetName;

    QString validationError;
    if (!m_platformManager) {
        validationError = QStringLiteral("The application storage manager is unavailable.");
    } else if (!isValidProjectId(projectId)) {
        validationError = QStringLiteral("The project identifier is invalid.");
    } else if (!isValidAssetName(assetName)) {
        validationError = QStringLiteral("The release asset filename is invalid.");
    } else if (!isValidHttpsUrl(downloadUrl)) {
        validationError = QStringLiteral("Only valid HTTPS release asset URLs are allowed.");
    } else if (expectedSize < -1 || expectedSize > MaximumDownloadSize) {
        validationError = QStringLiteral("The release asset size is outside the supported limit.");
    }

    if (!validationError.isEmpty()) {
        qCWarning(lcLauncher) << "Download rejected:" << validationError;
        QTimer::singleShot(0, this, [this, requestId, validationError]() {
            emit downloadFailed(requestId, validationError);
        });
        return requestId;
    }

    const QString stagingDirectory = m_platformManager->stagingDirectory();
    const QString canonicalDataRoot =
        QFileInfo(m_platformManager->dataDirectory()).canonicalFilePath();
    const QString canonicalStagingRoot =
        QFileInfo(stagingDirectory).canonicalFilePath();
    const QString expectedStagingRoot =
        QDir(canonicalDataRoot).filePath("downloads/staging");
    if (canonicalDataRoot.isEmpty() || canonicalStagingRoot.isEmpty()
        || canonicalStagingRoot != expectedStagingRoot) {
        QTimer::singleShot(0, this, [this, requestId]() {
            emit downloadFailed(
                requestId,
                QStringLiteral("The download staging directory must not resolve through a symlink.")
            );
        });
        return requestId;
    }

    const QString projectStagingPath =
        QDir(stagingDirectory).filePath(projectId);
    if (!QDir().mkpath(projectStagingPath)) {
        QTimer::singleShot(0, this, [this, requestId]() {
            emit downloadFailed(
                requestId,
                QStringLiteral("Could not create the launcher download staging directory.")
            );
        });
        return requestId;
    }

    const QString canonicalProjectStaging =
        QFileInfo(projectStagingPath).canonicalFilePath();
    const QString expectedProjectStaging =
        QDir(canonicalStagingRoot).filePath(projectId);
    if (canonicalProjectStaging.isEmpty()
        || canonicalProjectStaging != expectedProjectStaging) {
        QTimer::singleShot(0, this, [this, requestId]() {
            emit downloadFailed(
                requestId,
                QStringLiteral("The project staging directory resolves outside the download staging area.")
            );
        });
        return requestId;
    }

    const QString targetPath = QDir(canonicalProjectStaging).filePath(assetName);
    if (m_activeTargets.contains(targetPath)) {
        QTimer::singleShot(0, this, [this, requestId]() {
            emit downloadFailed(
                requestId,
                QStringLiteral("This release asset is already being downloaded.")
            );
        });
        return requestId;
    }

    auto *download = new Download;
    download->requestId = requestId;
    download->projectId = projectId;
    download->assetName = assetName;
    download->targetPath = targetPath;
    download->expectedSize = expectedSize;
    // Only a well-formed digest counts; anything else means "not published".
    static const QRegularExpression sha256Pattern(QStringLiteral("^[0-9a-f]{64}$"));
    const QString digest = expectedSha256.trimmed().toLower();
    download->expectedSha256 = sha256Pattern.match(digest).hasMatch() ? digest : QString();
    download->file.setFileName(targetPath);

    if (!download->file.open(QIODevice::WriteOnly)) {
        const QString message = QStringLiteral("Could not create the temporary download file: %1")
                                    .arg(download->file.errorString());
        delete download;
        QTimer::singleShot(0, this, [this, requestId, message]() {
            qCWarning(lcLauncher) << "Download failed (request" << requestId << "):" << message;
    emit downloadFailed(requestId, message);
        });
        return requestId;
    }

    QNetworkRequest request{QUrl(downloadUrl)};
    request.setTransferTimeout(30000);
    request.setAttribute(
        QNetworkRequest::RedirectPolicyAttribute,
        QNetworkRequest::NoLessSafeRedirectPolicy
    );
    request.setRawHeader("User-Agent", "RecompStation");

    qCInfo(lcLauncher) << "Starting HTTPS download for" << projectId << assetName;
    QNetworkReply *reply = m_network.get(request);
    download->reply = reply;
    m_downloads.insert(requestId, download);
    m_activeTargets.insert(targetPath);

    connect(reply, &QIODevice::readyRead, this, [this, requestId]() {
        receiveDownloadData(requestId);
    });
    connect(reply, &QNetworkReply::downloadProgress, this,
            [this, requestId](qint64 received, qint64 total) {
        if (m_downloads.contains(requestId))
            emit downloadProgress(requestId, received, total);
    });
    connect(reply, &QNetworkReply::finished, this, [this, requestId]() {
        finishDownload(requestId);
    });

    return requestId;
}

void LauncherDownloadManager::cancelDownload(int requestId)
{
    if (!m_downloads.contains(requestId))
        return;

    // Stops the transfer and discards what was written; the player's
    // request, so it is reported as cancelled, not as a network failure.
    failDownload(requestId, QStringLiteral("The download was cancelled."));
}

void LauncherDownloadManager::receiveDownloadData(int requestId)
{
    Download *download = m_downloads.value(requestId, nullptr);
    if (!download || !download->reply)
        return;

    const QByteArray data = download->reply->readAll();
    if (data.isEmpty())
        return;

    if (download->bytesReceived > MaximumDownloadSize - data.size()) {
        failDownload(requestId, QStringLiteral("The release asset exceeds the 8 GiB download limit."));
        return;
    }

    if (download->expectedSize >= 0
        && download->bytesReceived + data.size() > download->expectedSize) {
        failDownload(requestId, QStringLiteral("The downloaded data is larger than GitHub's reported asset size."));
        return;
    }

    const qint64 written = download->file.write(data);
    if (written != data.size()) {
        const QString message = QStringLiteral("Could not write the downloaded asset: %1")
                                    .arg(download->file.errorString());
        failDownload(requestId, message);
        return;
    }

    download->hash.addData(data);
    download->bytesReceived += written;
}

void LauncherDownloadManager::finishDownload(int requestId)
{
    Download *download = m_downloads.value(requestId, nullptr);
    if (!download || !download->reply)
        return;

    receiveDownloadData(requestId);
    download = m_downloads.value(requestId, nullptr);
    if (!download || !download->reply)
        return;

    QNetworkReply *reply = download->reply;
    const int statusCode =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QUrl finalUrl = reply->url();

    if (reply->error() != QNetworkReply::NoError) {
        qCWarning(lcLauncher) << "Launcher download failed:" << reply->errorString();
        QString message = plainNetworkError(reply->error(), reply->url().host());
        if (message.isEmpty())
            message = QStringLiteral("The launcher's download failed: %1").arg(reply->errorString());
        reply->deleteLater();
        download->reply = nullptr;
        failDownload(requestId, message);
        return;
    }

    if (statusCode < 200 || statusCode >= 300
        || finalUrl.scheme() != QStringLiteral("https")) {
        reply->deleteLater();
        download->reply = nullptr;
        failDownload(
            requestId,
            QStringLiteral("The release server returned an unsuccessful or insecure response.")
        );
        return;
    }

    if (download->expectedSize >= 0
        && download->bytesReceived != download->expectedSize) {
        const QString message = QStringLiteral(
            "The downloaded asset size does not match GitHub's reported size "
            "(received %1 bytes, expected %2 bytes)."
        ).arg(download->bytesReceived).arg(download->expectedSize);
        reply->deleteLater();
        download->reply = nullptr;
        failDownload(requestId, message);
        return;
    }

    const QString actualSha256 = QString::fromLatin1(download->hash.result().toHex());
    if (!download->expectedSha256.isEmpty() && actualSha256 != download->expectedSha256) {
        qCWarning(lcLauncher) << "Checksum mismatch for" << download->projectId << download->assetName
                              << "expected" << download->expectedSha256 << "got" << actualSha256;
        reply->deleteLater();
        download->reply = nullptr;
        failDownload(requestId, QStringLiteral(
            "The download doesn't match the checksum the project published, so it wasn't kept. "
            "It may have been damaged on the way; try again."));
        return;
    }

    if (!download->file.commit()) {
        const QString message = QStringLiteral("Could not finalize the downloaded asset: %1")
                                    .arg(download->file.errorString());
        reply->deleteLater();
        download->reply = nullptr;
        failDownload(requestId, message);
        return;
    }

    const QString projectId = download->projectId;
    const QString assetName = download->assetName;
    const QString filePath = download->targetPath;
    const qint64 bytesReceived = download->bytesReceived;
    m_checksums.insert(filePath, Checksum{actualSha256, !download->expectedSha256.isEmpty()});
    m_activeTargets.remove(download->targetPath);
    m_downloads.remove(requestId);
    reply->deleteLater();
    delete download;

    qCInfo(lcLauncher) << "Download completed:" << projectId << assetName
                       << "bytes:" << bytesReceived
                       << (m_checksums.value(filePath).verified ? "checksum verified" : "no published checksum");
    emit downloadCompleted(requestId, projectId, assetName, filePath);
}

void LauncherDownloadManager::failDownload(
    int requestId,
    const QString &message
)
{
    Download *download = m_downloads.take(requestId);
    if (!download)
        return;

    m_activeTargets.remove(download->targetPath);
    if (download->reply) {
        disconnect(download->reply, nullptr, this, nullptr);
        download->reply->abort();
        download->reply->deleteLater();
    }
    download->file.cancelWriting();
    delete download;

    qCWarning(lcLauncher) << "Download failed (request" << requestId << "):" << message;
    emit downloadFailed(requestId, message);
}

bool LauncherDownloadManager::isValidProjectId(const QString &projectId)
{
    static const QRegularExpression pattern(
        QStringLiteral("^[a-z0-9][a-z0-9-]*$")
    );
    return pattern.match(projectId).hasMatch();
}

bool LauncherDownloadManager::isValidAssetName(const QString &assetName)
{
    static const QRegularExpression pattern(
        QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._+-]{0,199}$")
    );
    return pattern.match(assetName).hasMatch()
        && assetName != QStringLiteral(".")
        && assetName != QStringLiteral("..");
}

bool LauncherDownloadManager::isValidHttpsUrl(const QString &value)
{
    const QUrl url(value);
    return url.isValid()
        && url.scheme() == QStringLiteral("https")
        && !url.host().isEmpty()
        && url.userInfo().isEmpty();
}


int LauncherDownloadManager::installDownloadedAsset(
    const QString &projectId,
    const QString &assetName,
    const QString &packageFormat,
    const QString &expectedExecutable,
    const QString &releaseTag,
    bool replaceExisting,
    const QString &build
)
{
    const int requestId = m_nextRequestId++;
    qCInfo(lcLauncher) << "Launcher installation requested:" << projectId
                       << assetName << "format:" << packageFormat;
    auto reject = [this, requestId](const QString &message) {
        QTimer::singleShot(0, this, [this, requestId, message]() {
            emit installationFailed(requestId, message);
        });
    };

    if (!m_platformManager || !isValidProjectId(projectId)
        || !isValidAssetName(assetName)) {
        reject(QStringLiteral("The project identifier or release asset filename is invalid."));
        return requestId;
    }
    if (packageFormat != QStringLiteral("tar.gz")
        && packageFormat != QStringLiteral("tar.xz")
        && packageFormat != QStringLiteral("zip")
        && packageFormat != QStringLiteral("appimage")
        && packageFormat != QStringLiteral("executable")) {
        reject(QStringLiteral("This package format is not supported by the automatic installer."));
        return requestId;
    }
    if ((packageFormat == QStringLiteral("appimage") || packageFormat == QStringLiteral("executable"))
        && QFileInfo(expectedExecutable).fileName() != expectedExecutable) {
        reject(QStringLiteral("A standalone AppImage must use its filename as the executable path."));
        return requestId;
    }
    const bool windowsBuild = build.startsWith(QStringLiteral("windows-"));
    if (expectedExecutable.isEmpty()
            ? !(windowsBuild && packageFormat == QStringLiteral("zip"))
            : !isSafeRelativePath(expectedExecutable)) {
        reject(QStringLiteral("The expected launcher executable path is invalid."));
        return requestId;
    }
    if (!build.isEmpty() && build != QStringLiteral("linux-x86_64") && build != QStringLiteral("linux-aarch64")
        && build != QStringLiteral("windows-x86_64")) {
        reject(QStringLiteral("The launcher build is invalid."));
        return requestId;
    }
    if (m_activeInstallProjects.contains(projectId)) {
        reject(QStringLiteral("An installation for this project is already in progress."));
        return requestId;
    }

    const QString dataRoot = QFileInfo(m_platformManager->dataDirectory()).canonicalFilePath();
    const QString stagingRoot = QFileInfo(m_platformManager->stagingDirectory()).canonicalFilePath();
    if (dataRoot.isEmpty() || stagingRoot != QDir(dataRoot).filePath("downloads/staging")) {
        reject(QStringLiteral("The application or staging directory resolves through an unexpected filesystem path."));
        return requestId;
    }

    const QString projectStaging = QDir(stagingRoot).filePath(projectId);
    const QString canonicalProjectStaging = QFileInfo(projectStaging).canonicalFilePath();
    if (canonicalProjectStaging != projectStaging) {
        reject(QStringLiteral("The project staging directory is missing or resolves through a symlink."));
        return requestId;
    }

    const QString archivePath = QDir(canonicalProjectStaging).filePath(assetName);
    const QFileInfo archiveInfo(archivePath);
    if (!archiveInfo.isFile() || archiveInfo.isSymLink() || !archiveInfo.isReadable()) {
        reject(QStringLiteral("The downloaded archive is missing, unreadable, or is a symbolic link."));
        return requestId;
    }

    const QString launcherRoot = QDir(dataRoot).filePath("launchers");
    const QString canonicalLauncherRoot = QFileInfo(launcherRoot).canonicalFilePath();
    if (canonicalLauncherRoot != launcherRoot) {
        reject(QStringLiteral("The launcher installation directory resolves through an unexpected filesystem path."));
        return requestId;
    }

    const QString destination = QDir(canonicalLauncherRoot).filePath(projectId);
    const QFileInfo destinationInfo(destination);
    if (destinationInfo.isSymLink()) {
        reject(QStringLiteral("The launcher's folder is a link; refusing to touch it."));
        return requestId;
    }
    if (destinationInfo.exists()) {
        bool managed = false;
        for (const QVariant &entry : installedLaunchers()) {
            if (entry.toMap().value(QStringLiteral("projectId")).toString() == projectId)
                managed = true;
        }
        if (managed && !replaceExisting) {
            reject(QStringLiteral("A launcher is already installed for this project. Existing installations will not be overwritten."));
            return requestId;
        }
        if (!managed) {
            QString error;
            if (!setAsideIncompleteFolder(projectId, build, destination, &error)) {
                reject(error);
                return requestId;
            }
        }
    }
    if (releaseTag.size() > 100 || releaseTag.contains(QLatin1Char('\n'))) {
        reject(QStringLiteral("The release name is invalid."));
        return requestId;
    }
    const Checksum checksum = m_checksums.value(archivePath);

    const QString extractionPath = QDir(canonicalProjectStaging)
        .filePath(assetName + ".extracting-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
    const QFileInfo extractionInfo(extractionPath);
    if (extractionInfo.exists() || extractionInfo.isSymLink()) {
        reject(QStringLiteral("A temporary extraction directory already exists; refusing to overwrite it."));
        return requestId;
    }

    m_activeInstallProjects.insert(projectId);
    auto *watcher = new QFutureWatcher<ArchiveExtractor::Result>(this);
    m_installations.insert(requestId, watcher);
    connect(watcher, &QFutureWatcher<ArchiveExtractor::Result>::finished,
            this, [this, watcher, requestId, projectId, archivePath, assetName,
                   extractionPath, destination, releaseTag, checksum, replaceExisting, build]() {
        const ArchiveExtractor::Result result = watcher->result();
        m_installations.remove(requestId);
        m_activeInstallProjects.remove(projectId);
        watcher->deleteLater();

        if (!result.success) {
            qCWarning(lcLauncher) << "Launcher extraction failed for" << projectId << ":" << result.error;
            emit installationFailed(requestId, result.error);
            return;
        }

        const QString executableRelativePath =
            QDir(extractionPath).relativeFilePath(result.executablePath);
        if (!isSafeRelativePath(executableRelativePath)) {
            QDir(extractionPath).removeRecursively();
            emit installationFailed(requestId, QStringLiteral("The extracted launcher path failed final validation."));
            return;
        }

        const QString markerPath = QDir(extractionPath).filePath(".recompstation-managed");
        const QString manifestPath = QDir(extractionPath).filePath(".recompstation-install");
        QSaveFile marker(markerPath);
        QSaveFile manifest(manifestPath);
        const QByteArray markerContent("RecompStation managed launcher installation v1\n");
        const QByteArray manifestContent = executableRelativePath.toUtf8() + "\n";
        // Which release this is, for Game Details and update checks.
        {
            const QJsonObject release{
                {QStringLiteral("tag"), releaseTag},
                {QStringLiteral("asset"), assetName},
                {QStringLiteral("sha256"), checksum.sha256},
                {QStringLiteral("checksumVerified"), checksum.verified},
                {QStringLiteral("build"), build},
                {QStringLiteral("installedAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
            QSaveFile releaseFile(QDir(extractionPath).filePath(QStringLiteral(".recompstation-release")));
            const QByteArray content = QJsonDocument(release).toJson(QJsonDocument::Indented);
            if (!releaseFile.open(QIODevice::WriteOnly) || releaseFile.write(content) != content.size()
                || !releaseFile.commit()) {
                QDir(extractionPath).removeRecursively();
                emit installationFailed(requestId, QStringLiteral("Could not record the launcher's release."));
                return;
            }
        }
        // What the package itself contains: anything else found here later
        // (saves, settings, portable mode) is the player's, and uninstall
        // sets it aside instead of deleting it.
        {
            QSaveFile fileList(QDir(extractionPath).filePath(QStringLiteral(".recompstation-files")));
            const QByteArray listContent = relativeFiles(extractionPath).join(QLatin1Char('\n')).toUtf8() + "\n";
            if (!fileList.open(QIODevice::WriteOnly) || fileList.write(listContent) != listContent.size()
                || !fileList.commit()) {
                QDir(extractionPath).removeRecursively();
                emit installationFailed(requestId, QStringLiteral("Could not record the launcher's files."));
                return;
            }
        }
        if (!marker.open(QIODevice::WriteOnly)
            || marker.write(markerContent) != markerContent.size()
            || !marker.commit()
            || !manifest.open(QIODevice::WriteOnly)
            || manifest.write(manifestContent) != manifestContent.size()
            || !manifest.commit()) {
            QDir(extractionPath).removeRecursively();
            emit installationFailed(requestId, QStringLiteral("Could not write the launcher ownership marker and installation manifest."));
            return;
        }

        if (replaceExisting && QFileInfo::exists(destination)) {
            QString error;
            if (!replaceInstallation(projectId, extractionPath, destination, executableRelativePath, &error)) {
                QDir(extractionPath).removeRecursively();
                qCWarning(lcLauncher) << "Update of" << projectId << "failed; the previous version stays:" << error;
                emit installationFailed(requestId, error);
                return;
            }
            QFile::remove(archivePath);
            m_checksums.remove(archivePath);
            qCInfo(lcLauncher) << "Launcher updated:" << projectId << (releaseTag.isEmpty() ? QString() : releaseTag);
            emit installationCompleted(requestId, projectId, QDir(destination).filePath(executableRelativePath));
            return;
        }

        const QFileInfo finalDestinationInfo(destination);
        if (finalDestinationInfo.exists() || finalDestinationInfo.isSymLink()
            || !QDir().rename(extractionPath, destination)) {
            QDir(extractionPath).removeRecursively();
            emit installationFailed(requestId, QStringLiteral("Could not safely move the extracted launcher into its permanent installation directory. Existing files were left untouched."));
            return;
        }

        const QString executablePath = QDir(destination).filePath(executableRelativePath);
        const QFileInfo installedExecutable(executablePath);
        const QString canonicalExecutable = installedExecutable.canonicalFilePath();
        if (!installedExecutable.isFile() || installedExecutable.isSymLink()
            || !canonicalExecutable.startsWith(destination + QLatin1Char('/'))) {
            QDir(destination).removeRecursively();
            emit installationFailed(requestId, QStringLiteral("The installed launcher executable failed its final validation."));
            return;
        }

        QFile::remove(archivePath);
        m_checksums.remove(archivePath);
        const int restored = restoreKeptFiles(projectId, destination);
        if (restored > 0)
            qCInfo(lcLauncher) << "Put back" << restored << "kept file(s) for" << projectId;
        qCInfo(lcLauncher) << "Launcher installed:" << projectId;
        emit installationCompleted(requestId, projectId, executablePath);
    });

    watcher->setFuture(QtConcurrent::run(
        [archivePath, extractionPath, expectedExecutable, packageFormat]() {
            if (packageFormat == QStringLiteral("appimage")) {
                return ArchiveExtractor::stageAppImage(
                    archivePath, extractionPath, expectedExecutable);
            }
            if (packageFormat == QStringLiteral("executable")) {
                return ArchiveExtractor::stageExecutable(
                    archivePath, extractionPath, expectedExecutable);
            }
            return ArchiveExtractor::extractArchive(
                archivePath, extractionPath, expectedExecutable);
        }));
    return requestId;
}

bool LauncherDownloadManager::setAsideIncompleteFolder(const QString &projectId, const QString &build,
                                                       const QString &destination, QString *error)
{
    // The folder is left from an install whose program or RecompStation's
    // own files have gone (only RecompStation makes folders here).
    // Everything in it is set aside with the player's kept files, and put
    // back after installing where the new version doesn't ship the same file.
    const QFileInfo destinationInfo(destination);
    const QString keepRoot = keptFilesDirectory(projectId, build);
    if (keepRoot.isEmpty() || !destinationInfo.isDir()
        || destinationInfo.canonicalFilePath() != destination) {
        *error = QStringLiteral("The launcher's old folder couldn't be checked; it was left as it is.");
        return false;
    }
    int kept = 0;
    for (const QString &relative : relativeFiles(destination)) {
        if (kInstallMarkers.contains(relative))
            continue;
        if (!moveReplacing(QDir(destination).filePath(relative), QDir(keepRoot).filePath(relative))) {
            *error = QStringLiteral("Couldn't set aside the files in the launcher's old folder; it was left as it is.");
            return false;
        }
        ++kept;
    }
    if (!QDir(destination).removeRecursively()) {
        *error = QStringLiteral("Couldn't clear the launcher's old folder after setting its files aside.");
        return false;
    }
    qCInfo(lcLauncher) << "Installing again over an incomplete launcher folder for" << projectId
                       << "; set aside" << kept << "file(s) in" << RecompLogging::redactHome(keepRoot);
    return true;
}

// ---- Flatpak-only launchers ----------------------------------------------

QString LauncherDownloadManager::flatpakProgram() const
{
    if (m_flatpakOverridden)
        return m_flatpakOverride;
#ifdef Q_OS_LINUX
    return QStandardPaths::findExecutable(QStringLiteral("flatpak"));
#else
    return {};
#endif
}

void LauncherDownloadManager::setFlatpakProgramForTesting(const QString &program)
{
    m_flatpakOverridden = true;
    m_flatpakOverride = program;
}

bool LauncherDownloadManager::isValidFlatpakAppId(const QString &appId)
{
    static const QRegularExpression pattern(
        QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*(\\.[A-Za-z_][A-Za-z0-9_-]*){2,}$"));
    return appId.size() <= 255 && pattern.match(appId).hasMatch();
}

namespace {
// The last lines a flatpak command printed: its explanation when it fails.
QString lastLines(const QByteArray &output, int count)
{
    QStringList lines;
    for (const QString &line : QString::fromLocal8Bit(output).split(QLatin1Char('\n'))) {
        // Progress lines redraw themselves with carriage returns.
        const QString text = line.section(QLatin1Char('\r'), -1).trimmed();
        if (!text.isEmpty())
            lines << text;
    }
    return lines.mid(qMax(0, int(lines.size()) - count)).join(QLatin1Char(' '));
}
}

int LauncherDownloadManager::installFlatpakBundle(const QString &projectId, const QString &assetName,
                                                  const QString &appId, const QString &releaseTag,
                                                  bool replaceExisting, const QString &build,
                                                  const QString &bundleInZip)
{
    const int requestId = m_nextRequestId++;
    qCInfo(lcLauncher) << "Flatpak launcher installation requested:" << projectId << assetName << appId;
    auto reject = [this, requestId](const QString &message) {
        QTimer::singleShot(0, this, [this, requestId, message]() {
            emit installationFailed(requestId, message);
        });
    };

    // The download is the bundle, or a zip holding it (bundleInZip names it).
    const bool zipped = assetName.endsWith(QStringLiteral(".zip"), Qt::CaseInsensitive);
    const bool bundleNamed = zipped
        ? bundleInZip.endsWith(QStringLiteral(".flatpak"), Qt::CaseInsensitive) && isSafeRelativePath(bundleInZip)
        : assetName.endsWith(QStringLiteral(".flatpak"), Qt::CaseInsensitive);
    if (!m_platformManager || !isValidProjectId(projectId) || !isValidAssetName(assetName)
        || !bundleNamed || !isValidFlatpakAppId(appId)) {
        reject(QStringLiteral("The project, its Flatpak app or the downloaded file name is invalid."));
        return requestId;
    }
    if (build != QStringLiteral("linux-x86_64") && build != QStringLiteral("linux-aarch64")) {
        reject(QStringLiteral("Flatpak launchers are only for Linux."));
        return requestId;
    }
    if (releaseTag.size() > 100 || releaseTag.contains(QLatin1Char('\n'))) {
        reject(QStringLiteral("The release name is invalid."));
        return requestId;
    }
    const QString flatpak = flatpakProgram();
    if (flatpak.isEmpty()) {
        reject(QStringLiteral("Flatpak isn't installed on this computer. Install it with your system's "
                              "software manager (flatpak.org/setup), then try again."));
        return requestId;
    }
    if (m_activeInstallProjects.contains(projectId)) {
        reject(QStringLiteral("An installation for this project is already in progress."));
        return requestId;
    }

    const QString dataRoot = QFileInfo(m_platformManager->dataDirectory()).canonicalFilePath();
    const QString stagingRoot = QFileInfo(m_platformManager->stagingDirectory()).canonicalFilePath();
    if (dataRoot.isEmpty() || stagingRoot != QDir(dataRoot).filePath("downloads/staging")) {
        reject(QStringLiteral("The application or staging directory resolves through an unexpected filesystem path."));
        return requestId;
    }
    const QString projectStaging = QDir(stagingRoot).filePath(projectId);
    if (QFileInfo(projectStaging).canonicalFilePath() != projectStaging) {
        reject(QStringLiteral("The project staging directory is missing or resolves through a symlink."));
        return requestId;
    }
    const QString bundlePath = QDir(projectStaging).filePath(assetName);
    const QFileInfo bundleInfo(bundlePath);
    if (!bundleInfo.isFile() || bundleInfo.isSymLink() || !bundleInfo.isReadable()) {
        reject(QStringLiteral("The downloaded Flatpak bundle is missing, unreadable, or is a symbolic link."));
        return requestId;
    }
    const QString launcherRootPath = QDir(dataRoot).filePath("launchers");
    if (QFileInfo(launcherRootPath).canonicalFilePath() != launcherRootPath) {
        reject(QStringLiteral("The launcher installation directory resolves through an unexpected filesystem path."));
        return requestId;
    }
    const QString destination = QDir(launcherRootPath).filePath(projectId);
    const QFileInfo destinationInfo(destination);
    if (destinationInfo.isSymLink()) {
        reject(QStringLiteral("The launcher's folder is a link; refusing to touch it."));
        return requestId;
    }
    if (destinationInfo.exists()) {
        bool managed = false;
        for (const QVariant &entry : installedLaunchers()) {
            if (entry.toMap().value(QStringLiteral("projectId")).toString() == projectId)
                managed = true;
        }
        if (managed && !replaceExisting) {
            reject(QStringLiteral("A launcher is already installed for this project. Existing installations will not be overwritten."));
            return requestId;
        }
        if (!managed) {
            QString error;
            if (!setAsideIncompleteFolder(projectId, build, destination, &error)) {
                reject(error);
                return requestId;
            }
        }
    }
    const Checksum checksum = m_checksums.value(bundlePath);

    m_activeInstallProjects.insert(projectId);
    // --reinstall: an update, or the same app installed earlier by hand,
    // replaces what is there; Flatpak keeps the app's data (saves) either way.
    // bundle: the .flatpak to install; unpacked: the folder a zip was
    // unpacked into (removed afterwards), or "".
    auto startInstall = [=, this](const QString &bundle, const QString &unpacked) {
    auto *process = new QProcess(this);
    process->setProgram(flatpak);
    process->setArguments({QStringLiteral("install"), QStringLiteral("--user"),
                           QStringLiteral("--noninteractive"), QStringLiteral("--assumeyes"),
                           QStringLiteral("--reinstall"), QStringLiteral("--bundle"), bundle});
    process->setProcessChannelMode(QProcess::MergedChannels);
    auto output = std::make_shared<QByteArray>();
    connect(process, &QProcess::readyReadStandardOutput, this, [process, output]() {
        output->append(process->readAllStandardOutput());
        if (output->size() > 256 * 1024)
            output->remove(0, output->size() - 64 * 1024);
    });
    auto fail = [this, requestId, projectId, unpacked](const QString &message) {
        if (!unpacked.isEmpty())
            QDir(unpacked).removeRecursively();
        m_activeInstallProjects.remove(projectId);
        qCWarning(lcLauncher).noquote() << "Flatpak install of" << projectId << "failed:" << message;
        emit installationFailed(requestId, message);
    };
    connect(process, &QProcess::errorOccurred, this, [process, fail](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        fail(QStringLiteral("Flatpak couldn't be started: %1").arg(process->errorString()));
    });
    connect(process, &QProcess::finished, this,
            [this, process, output, fail, flatpak, requestId, projectId, appId, assetName, bundlePath,
             destination, releaseTag, checksum, build, projectStaging, unpacked](int exitCode, QProcess::ExitStatus status) {
        output->append(process->readAllStandardOutput());
        process->deleteLater();
        if (status != QProcess::NormalExit || exitCode != 0) {
            const QString reason = lastLines(*output, 3);
            fail(QStringLiteral("Flatpak couldn't install it%1").arg(
                reason.isEmpty() ? QStringLiteral(".") : QStringLiteral(": ") + reason));
            return;
        }
        // The bundle must have been the app the catalog names.
        QProcess info;
        info.start(flatpak, {QStringLiteral("info"), QStringLiteral("--user"), appId});
        if (!info.waitForFinished(15000) || info.exitStatus() != QProcess::NormalExit || info.exitCode() != 0) {
            fail(QStringLiteral("Flatpak installed the download, but not as %1, the app RecompStation expected. "
                                "Check \"flatpak list --user\".").arg(appId));
            return;
        }

        // The launcher's folder: RecompStation's records, and a small file
        // naming the app (the "program" Play looks for).
        const QString building = QDir(projectStaging).filePath(
            assetName + QStringLiteral(".installing-") + QUuid::createUuid().toString(QUuid::WithoutBraces));
        auto writeFile = [](const QString &path, const QByteArray &content) {
            QSaveFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(content) == content.size() && file.commit();
        };
        const QJsonObject release{
            {QStringLiteral("tag"), releaseTag},
            {QStringLiteral("asset"), assetName},
            {QStringLiteral("sha256"), checksum.sha256},
            {QStringLiteral("checksumVerified"), checksum.verified},
            {QStringLiteral("build"), build},
            {QStringLiteral("installedAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
        const QJsonObject flatpakRecord{{QStringLiteral("appId"), appId}};
        const bool written = QDir().mkpath(building)
            && writeFile(QDir(building).filePath(QStringLiteral("flatpak-app")), appId.toUtf8() + "\n")
            && writeFile(QDir(building).filePath(QStringLiteral(".recompstation-files")), "flatpak-app\n")
            && writeFile(QDir(building).filePath(QStringLiteral(".recompstation-release")),
                         QJsonDocument(release).toJson(QJsonDocument::Indented))
            && writeFile(QDir(building).filePath(QStringLiteral(".recompstation-flatpak")),
                         QJsonDocument(flatpakRecord).toJson(QJsonDocument::Indented))
            && writeFile(QDir(building).filePath(QStringLiteral(".recompstation-install")), "flatpak-app\n")
            && writeFile(QDir(building).filePath(QStringLiteral(".recompstation-managed")),
                         "RecompStation managed launcher installation v1\n");
        if (!written) {
            QDir(building).removeRecursively();
            fail(QStringLiteral("Flatpak installed it, but RecompStation couldn't record the launcher."));
            return;
        }
        // An update: the old folder only holds records, so it is replaced.
        if (QFileInfo::exists(destination) && !QDir(destination).removeRecursively()) {
            QDir(building).removeRecursively();
            fail(QStringLiteral("Flatpak installed it, but the launcher's old folder couldn't be replaced."));
            return;
        }
        if (!QDir().rename(building, destination)) {
            QDir(building).removeRecursively();
            fail(QStringLiteral("Flatpak installed it, but RecompStation couldn't record the launcher."));
            return;
        }
        QFile::remove(bundlePath);
        if (!unpacked.isEmpty())
            QDir(unpacked).removeRecursively();
        m_checksums.remove(bundlePath);
        m_activeInstallProjects.remove(projectId);
        qCInfo(lcLauncher) << "Flatpak launcher installed:" << projectId << appId
                           << (releaseTag.isEmpty() ? QString() : releaseTag);
        emit installationCompleted(requestId, projectId, QDir(destination).filePath(QStringLiteral("flatpak-app")));
    });
    process->start();
    };

    if (!zipped) {
        startInstall(bundlePath, QString());
        return requestId;
    }
    // A zip holding the bundle (Unleashed Recompiled's "-Flatpak.zip"):
    // unpacked off the interface's thread, then the bundle is installed.
    const QString unpacking = QDir(projectStaging).filePath(
        assetName + QStringLiteral(".unpacking-") + QUuid::createUuid().toString(QUuid::WithoutBraces));
    auto *watcher = new QFutureWatcher<ArchiveExtractor::Result>(this);
    connect(watcher, &QFutureWatcher<ArchiveExtractor::Result>::finished, this,
            [this, watcher, startInstall, unpacking, requestId, projectId]() {
        const ArchiveExtractor::Result result = watcher->result();
        watcher->deleteLater();
        if (!result.success) {
            QDir(unpacking).removeRecursively();
            m_activeInstallProjects.remove(projectId);
            qCWarning(lcLauncher).noquote() << "Flatpak download of" << projectId << "couldn't be unpacked:"
                                            << result.error;
            emit installationFailed(requestId, QStringLiteral("The download didn't hold the Flatpak bundle "
                                                              "RecompStation expected. %1").arg(result.error));
            return;
        }
        startInstall(result.executablePath, unpacking);
    });
    watcher->setFuture(QtConcurrent::run([bundlePath, unpacking, bundleInZip]() {
        return ArchiveExtractor::extractArchive(bundlePath, unpacking, bundleInZip);
    }));
    return requestId;
}

bool LauncherDownloadManager::isSafeRelativePath(const QString &path)
{
    if (path.trimmed().isEmpty() || path.startsWith('/')
        || path.contains('\\') || path.contains(':'))
        return false;

    const QStringList parts = path.split('/', Qt::KeepEmptyParts);
    if (parts.isEmpty())
        return false;
    for (const QString &part : parts) {
        if (part.isEmpty() || part == QStringLiteral(".")
            || part == QStringLiteral(".."))
            return false;
    }
    return true;
}


QVariantList LauncherDownloadManager::installedLaunchers() const
{
    QVariantList installed;
    if (!m_platformManager)
        return installed;

    const QString dataRoot = QFileInfo(m_platformManager->dataDirectory()).canonicalFilePath();
    if (dataRoot.isEmpty())
        return installed;

    const QString launcherRoot = QDir(dataRoot).filePath("launchers");
    if (QFileInfo(launcherRoot).canonicalFilePath() != launcherRoot)
        return installed;

    const QStringList directories = QDir(launcherRoot).entryList(
        QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    const QByteArray expectedMarker("RecompStation managed launcher installation v1\n");

    for (const QString &projectId : directories) {
        if (!isValidProjectId(projectId))
            continue;

        const QString directory = QDir(launcherRoot).filePath(projectId);
        const QFileInfo directoryInfo(directory);
        if (directoryInfo.isSymLink()
            || directoryInfo.canonicalFilePath() != directory)
            continue;

        const QString markerPath = QDir(directory).filePath(".recompstation-managed");
        const QString manifestPath = QDir(directory).filePath(".recompstation-install");
        const QFileInfo markerInfo(markerPath);
        const QFileInfo manifestInfo(manifestPath);
        if (!markerInfo.isFile() || markerInfo.isSymLink()
            || !manifestInfo.isFile() || manifestInfo.isSymLink())
            continue;

        QFile marker(markerPath);
        QFile manifest(manifestPath);
        if (!marker.open(QIODevice::ReadOnly)
            || marker.readAll() != expectedMarker
            || !manifest.open(QIODevice::ReadOnly))
            continue;

        const QString executableRelativePath =
            QString::fromUtf8(manifest.readAll()).trimmed();
        if (!isSafeRelativePath(executableRelativePath))
            continue;

        const QString executablePath = QDir(directory).filePath(executableRelativePath);
        const QFileInfo executableInfo(executablePath);
        const QString canonicalExecutable = executableInfo.canonicalFilePath();
        if (!executableInfo.isFile() || executableInfo.isSymLink()
            || !canonicalExecutable.startsWith(directory + QLatin1Char('/')))
            continue;

        QVariantMap entry{
            {QStringLiteral("projectId"), projectId},
            {QStringLiteral("directory"), directory},
            {QStringLiteral("executablePath"), executablePath},
            {QStringLiteral("version"), QString()},
            {QStringLiteral("checksumVerified"), false}
        };
        // Installs from before release tracking have no record: version "".
        QFile releaseFile(QDir(directory).filePath(QStringLiteral(".recompstation-release")));
        if (!QFileInfo(releaseFile.fileName()).isSymLink() && releaseFile.size() < 4096
            && releaseFile.open(QIODevice::ReadOnly)) {
            const QJsonObject release = QJsonDocument::fromJson(releaseFile.readAll()).object();
            entry.insert(QStringLiteral("version"), release.value(QStringLiteral("tag")).toString().left(100));
            entry.insert(QStringLiteral("assetName"), release.value(QStringLiteral("asset")).toString().left(200));
            entry.insert(QStringLiteral("checksumVerified"), release.value(QStringLiteral("checksumVerified")).toBool());
            entry.insert(QStringLiteral("installedAt"), release.value(QStringLiteral("installedAt")).toString().left(40));
            entry.insert(QStringLiteral("build"), release.value(QStringLiteral("build")).toString().left(40));
        }
        // A Flatpak-only launcher: the app Flatpak installed for the player.
        QFile flatpakFile(QDir(directory).filePath(QStringLiteral(".recompstation-flatpak")));
        if (!QFileInfo(flatpakFile.fileName()).isSymLink() && flatpakFile.size() < 4096
            && flatpakFile.open(QIODevice::ReadOnly)) {
            const QString appId = QJsonDocument::fromJson(flatpakFile.readAll()).object()
                                      .value(QStringLiteral("appId")).toString();
            if (!isValidFlatpakAppId(appId))
                continue;
            entry.insert(QStringLiteral("flatpakAppId"), appId);
        }
        installed.append(entry);
    }

    return installed;
}

int LauncherDownloadManager::cleanUpStaging()
{
    if (!m_platformManager || !m_activeTargets.isEmpty() || !m_activeInstallProjects.isEmpty())
        return 0;
    const QString dataRoot = QFileInfo(m_platformManager->dataDirectory()).canonicalFilePath();
    const QString stagingRoot = QFileInfo(m_platformManager->stagingDirectory()).canonicalFilePath();
    if (dataRoot.isEmpty() || stagingRoot.isEmpty()
        || stagingRoot != QDir(dataRoot).filePath(QStringLiteral("downloads/staging")))
        return -1;

    int removed = 0;
    qint64 bytes = 0;
    const QFileInfoList projects = QDir(stagingRoot).entryInfoList(
        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    for (const QFileInfo &project : projects) {
        // Only the folders downloads create; anything else (a link, a stray
        // file) is left alone rather than guessed at.
        if (project.isSymLink() || !project.isDir() || !isValidProjectId(project.fileName()))
            continue;
        const QFileInfoList entries = QDir(project.filePath()).entryInfoList(
            QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const QFileInfo &entry : entries) {
            bool ok = false;
            if (entry.isSymLink() || !entry.isDir()) {
                bytes += entry.isSymLink() ? 0 : entry.size();
                ok = QFile::remove(entry.filePath());
            } else {
                QDirIterator it(entry.filePath(), QDir::Files | QDir::Hidden | QDir::System,
                                QDirIterator::Subdirectories);
                while (it.hasNext()) {
                    it.next();
                    if (!it.fileInfo().isSymLink())
                        bytes += it.fileInfo().size();
                }
                // Links inside are removed as links; their targets are kept.
                ok = QDir(entry.filePath()).removeRecursively();
            }
            if (ok)
                ++removed;
            else
                qCWarning(lcLauncher) << "Could not remove a leftover download:"
                                      << RecompLogging::redactHome(entry.filePath());
        }
        QDir().rmdir(project.filePath());
    }
    if (removed > 0)
        qCInfo(lcLauncher) << "Removed" << removed << "leftover download(s) from earlier sessions,"
                           << QString::number(bytes / (1024.0 * 1024.0), 'f', 1) << "MB";
    return removed;
}

QString LauncherDownloadManager::sha256OfFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file))
        return {};
    return QString::fromLatin1(hash.result().toHex());
}

QString LauncherDownloadManager::launcherRoot() const
{
    if (!m_platformManager)
        return {};
    const QString dataRoot = QFileInfo(m_platformManager->dataDirectory()).canonicalFilePath();
    if (dataRoot.isEmpty())
        return {};
    const QString root = QDir(dataRoot).filePath(QStringLiteral("launchers"));
    return QFileInfo(root).canonicalFilePath() == root ? root : QString();
}

QStringList LauncherDownloadManager::playerFiles(const QString &installDirectory)
{
    QSet<QString> packaged;
    bool hasList = false;
    QFile list(QDir(installDirectory).filePath(QStringLiteral(".recompstation-files")));
    if (list.open(QIODevice::ReadOnly)) {
        hasList = true;
        for (const QByteArray &line : list.readAll().split('\n')) {
            if (!line.isEmpty())
                packaged.insert(QString::fromUtf8(line));
        }
    }
    // Installs made before the file list existed: the usual places
    // launchers write to.
    static const QStringList fallback{QStringLiteral("saves"), QStringLiteral("portable"),
                                      QStringLiteral("portable.txt"), QStringLiteral("userdata"),
                                      QStringLiteral("mods"), QStringLiteral("mod_config"),
                                      QStringLiteral("mods.json")};
    QStringList files;
    for (const QString &relative : relativeFiles(installDirectory)) {
        if (hasList ? !packaged.contains(relative)
                    : fallback.contains(relative.section(QLatin1Char('/'), 0, 0)))
            files.append(relative);
    }
    return files;
}

bool LauncherDownloadManager::replaceInstallation(const QString &projectId, const QString &newDirectory,
                                                  const QString &destination,
                                                  const QString &executableRelative, QString *error)
{
    const QString root = launcherRoot();
    if (root.isEmpty() || QFileInfo(destination).absolutePath() != root) {
        *error = QStringLiteral("The launcher folder isn't where it should be.");
        return false;
    }
    const QString previous = QDir(root).filePath(QLatin1Char('.') + projectId + kPreviousPrefix
                                                 + QUuid::createUuid().toString(QUuid::WithoutBraces));
    // 1. The installed version steps aside (one rename, so it stays whole).
    if (!QDir().rename(destination, previous)) {
        *error = QStringLiteral("Couldn't move the installed version aside, so nothing was changed.");
        return false;
    }
    auto rollBack = [&]() {
        QDir(destination).removeRecursively();
        QDir().rename(previous, destination);
    };
    // 2. The new version takes its place.
    if (!QDir().rename(newDirectory, destination)) {
        rollBack();
        *error = QStringLiteral("Couldn't put the new version in place; the previous version was kept.");
        return false;
    }
    const QFileInfo executable(QDir(destination).filePath(executableRelative));
    if (!executable.isFile() || executable.isSymLink()
        || !executable.canonicalFilePath().startsWith(destination + QLatin1Char('/'))) {
        rollBack();
        *error = QStringLiteral("The new version's launcher failed its final check; the previous version was kept.");
        return false;
    }
    // 3. The player's files move across. If the new package ships a file of
    // the same name, the new one wins and the old one is kept aside.
    for (const QString &relative : playerFiles(previous)) {
        const QString source = QDir(previous).filePath(relative);
        const QString target = QDir(destination).filePath(relative);
        const QString moveTo = QFileInfo::exists(target)
            ? QDir(keptFilesDirectory(projectId, installedBuild(destination))).filePath(relative) : target;
        if (!moveReplacing(source, moveTo)) {
            rollBack();
            *error = QStringLiteral("Couldn't carry your saves over to the new version; the previous version was kept.");
            return false;
        }
    }
    // 4. Only now is the old version removed.
    if (!QDir(previous).removeRecursively())
        qCWarning(lcLauncher) << "Could not remove the previous version of" << projectId
                              << "; it is removed at the next start.";
    return true;
}

int LauncherDownloadManager::recoverInterruptedUpdates()
{
    const QString root = launcherRoot();
    if (root.isEmpty() || !m_activeInstallProjects.isEmpty())
        return 0;
    int recovered = 0;
    const QFileInfoList entries = QDir(root).entryInfoList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot);
    for (const QFileInfo &entry : entries) {
        const QString name = entry.fileName();
        const int at = name.indexOf(kPreviousPrefix);
        if (!name.startsWith(QLatin1Char('.')) || at <= 1 || entry.isSymLink())
            continue;
        const QString projectId = name.mid(1, at - 1);
        if (!isValidProjectId(projectId))
            continue;
        const QString destination = QDir(root).filePath(projectId);
        if (!QFileInfo::exists(destination)) {
            // Interrupted before the new version was in place: put the old back.
            if (QDir().rename(entry.filePath(), destination)) {
                qCInfo(lcLauncher) << "Restored" << projectId << "after an interrupted update.";
                ++recovered;
            }
            continue;
        }
        // The new version is in place: finish moving the player's files.
        for (const QString &relative : playerFiles(entry.filePath())) {
            const QString target = QDir(destination).filePath(relative);
            moveReplacing(QDir(entry.filePath()).filePath(relative),
                          QFileInfo::exists(target) ? QDir(keptFilesDirectory(projectId, installedBuild(destination))).filePath(relative) : target);
        }
        QDir(entry.filePath()).removeRecursively();
        qCInfo(lcLauncher) << "Finished an interrupted update of" << projectId;
        ++recovered;
    }
    return recovered;
}

QString LauncherDownloadManager::keptFilesDirectory(const QString &projectId, const QString &build) const
{
    if (!m_platformManager || !isValidProjectId(projectId))
        return {};
    const QString dataRoot = QFileInfo(m_platformManager->dataDirectory()).canonicalFilePath();
    // Linux launchers keep the folder name they always had.
    const QString name = build.startsWith(QStringLiteral("windows-"))
        ? projectId + QStringLiteral(".windows") : projectId;
    return dataRoot.isEmpty() ? QString()
                              : QDir(dataRoot).filePath(QStringLiteral("launcher-data/") + name);
}

QString LauncherDownloadManager::installedBuild(const QString &installDirectory)
{
    QFile releaseFile(QDir(installDirectory).filePath(QStringLiteral(".recompstation-release")));
    if (QFileInfo(releaseFile.fileName()).isSymLink() || releaseFile.size() >= 4096
        || !releaseFile.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(releaseFile.readAll()).object()
        .value(QStringLiteral("build")).toString().left(40);
}

int LauncherDownloadManager::setAsideUserFiles(const QString &projectId, const QString &installDirectory)
{
    return setAsideFiles(projectId, installDirectory, playerFiles(installDirectory));
}

int LauncherDownloadManager::setAsideFiles(const QString &projectId, const QString &installDirectory,
                                           const QStringList &files)
{
    const QString keepRoot = keptFilesDirectory(projectId, installedBuild(installDirectory));
    if (keepRoot.isEmpty())
        return -1;
    int moved = 0;
    for (const QString &relative : files) {
        if (!moveReplacing(QDir(installDirectory).filePath(relative), QDir(keepRoot).filePath(relative)))
            return -1;
        ++moved;
    }
    return moved;
}

int LauncherDownloadManager::restoreKeptFiles(const QString &projectId, const QString &installDirectory)
{
    const QString keepRoot = keptFilesDirectory(projectId, installedBuild(installDirectory));
    const QFileInfo keepInfo(keepRoot);
    if (keepRoot.isEmpty() || !keepInfo.isDir() || keepInfo.isSymLink())
        return 0;
    int restored = 0;
    for (const QString &relative : relativeFiles(keepRoot)) {
        const QString destination = QDir(installDirectory).filePath(relative);
        // A file the new version ships itself wins; the old copy stays kept.
        if (QFileInfo::exists(destination) || QFileInfo(destination).isSymLink())
            continue;
        if (moveReplacing(QDir(keepRoot).filePath(relative), destination))
            ++restored;
    }
    removeEmptyFolders(keepRoot);
    return restored;
}

void LauncherDownloadManager::fetchLaunchManifest(const QString &projectId, const QString &url)
{
    // A project's own recomplauncher.json, from its repository or release on
    // GitHub, kept beside the installed launcher (.recompstation-launch.json).
    const QUrl source(url);
    const QStringList hosts{QStringLiteral("raw.githubusercontent.com"), QStringLiteral("github.com")};
    QString directory;
    for (const QVariant &entry : installedLaunchers()) {
        const QVariantMap installation = entry.toMap();
        if (installation.value(QStringLiteral("projectId")).toString() == projectId)
            directory = installation.value(QStringLiteral("directory")).toString();
    }
    if (!isValidProjectId(projectId) || directory.isEmpty() || source.scheme() != QStringLiteral("https")
        || !hosts.contains(source.host())) {
        QTimer::singleShot(0, this, [this, projectId]() {
            emit launchManifestFetched(projectId, false);
        });
        return;
    }
    QNetworkRequest request{source};
    request.setTransferTimeout(20000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setRawHeader("User-Agent", "RecompStation");
    QNetworkReply *reply = m_network.get(request);
    constexpr qint64 Limit = 512 * 1024;
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > Limit)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, projectId, directory]() {
        reply->deleteLater();
        const QByteArray data = reply->error() == QNetworkReply::NoError ? reply->read(Limit + 1) : QByteArray();
        QJsonParseError error{};
        const QJsonDocument document = QJsonDocument::fromJson(data, &error);
        bool ok = data.size() <= Limit && error.error == QJsonParseError::NoError && document.isObject()
            && document.object().value(QStringLiteral("format")).toInt() == 1;
        if (ok) {
            QSaveFile file(QDir(directory).filePath(QStringLiteral(".recompstation-launch.json")));
            ok = file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(document.object()).toJson()) > 0
                && file.commit();
        }
        if (ok)
            qCInfo(lcLauncher) << "Got the launch steps" << projectId << "publishes";
        else
            qCWarning(lcLauncher) << "Couldn't get the launch steps for" << projectId << reply->errorString();
        emit launchManifestFetched(projectId, ok);
    });
}

LauncherDownloadManager::LauncherFiles
LauncherDownloadManager::sortLauncherFiles(const QString &installDirectory, const QStringList &savePatterns,
                                           bool savesElsewhere) const
{
    LauncherFiles sorted;
    QStringList patterns;
    for (const QString &pattern : savePatterns) {
        if (!pattern.trimmed().isEmpty())
            patterns << pattern.trimmed();
    }
    // The launcher's own recomplauncher.json may name its saves: those
    // inside its folder ({install}/…) count.
    QFile manifest(QDir(installDirectory).filePath(QStringLiteral(".recompstation-launch.json")));
    if (manifest.size() < 512 * 1024 && manifest.open(QIODevice::ReadOnly)) {
        const QJsonArray saves = QJsonDocument::fromJson(manifest.readAll()).object()
                                     .value(QStringLiteral("saves")).toArray();
        for (const QJsonValue &save : saves) {
            QString path = save.toString();
            if (!path.startsWith(QStringLiteral("{install}/")))
                continue;
            path = path.mid(10);
            if (QFileInfo(QDir(installDirectory).filePath(path)).isDir() && !path.endsWith(QLatin1Char('/')))
                path += QLatin1Char('/');
            patterns << path;
        }
    }
    sorted.savesKnown = !patterns.isEmpty() || savesElsewhere;

    QSet<QString> placed;
    QFile placedList(QDir(installDirectory).filePath(QStringLiteral(".recompstation-placed")));
    if (placedList.size() < 1024 * 1024 && placedList.open(QIODevice::ReadOnly)) {
        for (const QByteArray &line : placedList.readAll().split('\n')) {
            if (!line.trimmed().isEmpty())
                placed.insert(QString::fromUtf8(line.trimmed()));
        }
    }
    // The library's files by size, to recognise copies of a game (placed
    // by an older RecompStation, or made by the launcher itself). Files of
    // 16 KB or more are compared: a Super Mario World ROM is 512 KB, a Game
    // Boy one 32 KB. Only a file whose contents match a library file counts,
    // so deleting it never loses anything.
    constexpr qint64 smallest = 16 * 1024;
    QHash<qint64, QStringList> librarySizes;
    const QString library = m_platformManager ? m_platformManager->libraryDirectory() : QString();
    bool libraryRead = false;

    const QStringList made = playerFiles(installDirectory);
    for (const QString &relative : made) {
        const QString path = QDir(installDirectory).filePath(relative);
        const QFileInfo info(path);
        const qint64 size = info.size();
        sorted.totalBytes += size;
        bool copy = placed.contains(relative);
        if (!copy && size >= smallest) {
            std::error_code error;
            const auto links = std::filesystem::hard_link_count(std::filesystem::path(path.toStdU16String()), error);
            copy = !error && links > 1;
        }
        if (!copy && size >= smallest && !library.isEmpty() && QFileInfo(library).isDir()) {
            if (!libraryRead) {
                libraryRead = true;
                QDirIterator it(library, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
                while (it.hasNext()) {
                    it.next();
                    if (!it.fileInfo().isSymLink() && it.fileInfo().size() >= smallest)
                        librarySizes[it.fileInfo().size()].append(it.filePath());
                }
            }
            for (const QString &game : librarySizes.value(size)) {
                if (sameContent(path, game)) {
                    copy = true;
                    break;
                }
            }
        }
        if (copy) {
            sorted.copies << relative;
            sorted.copiesBytes += size;
            continue;
        }
        bool save = false;
        for (const QString &pattern : std::as_const(patterns)) {
            if (matchesSavePattern(relative, pattern)) {
                save = true;
                break;
            }
        }
        if (save) {
            sorted.saves << relative;
            sorted.savesBytes += size;
        } else {
            sorted.other << relative;
            sorted.otherBytes += size;
        }
    }
    // The download itself.
    qint64 all = 0;
    QDirIterator it(installDirectory, QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        if (!it.fileInfo().isSymLink())
            all += it.fileInfo().size();
    }
    sorted.totalBytes = all;
    return sorted;
}

namespace {
QString startedListPath(PlatformManager *platformManager)
{
    const QString root = platformManager ? platformManager->dataDirectory() : QString();
    return root.isEmpty() ? QString() : QDir(root).filePath(QStringLiteral("launchers-started.json"));
}

QJsonObject readStartedList(const QString &path)
{
    QFile file(path);
    if (path.isEmpty() || file.size() > 1024 * 1024 || !file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

// "~/…" or "%APPDATA%\…" made into a path on this computer; "" when it
// isn't for this system or can't be resolved.
QString expandedBuiltPattern(const QString &pattern)
{
    QString path;
#ifdef Q_OS_WIN
    for (const QString &variable : {QStringLiteral("APPDATA"), QStringLiteral("LOCALAPPDATA")}) {
        const QString prefix = QLatin1Char('%') + variable + QStringLiteral("%\\");
        if (pattern.startsWith(prefix, Qt::CaseInsensitive)) {
            const QString base = qEnvironmentVariable(variable.toLatin1().constData());
            if (base.isEmpty())
                return {};
            path = QDir(base).filePath(pattern.mid(prefix.size()).replace(QLatin1Char('\\'), QLatin1Char('/')));
        }
    }
#else
    if (pattern.startsWith(QStringLiteral("~/")))
        path = QDir::home().filePath(pattern.mid(2));
#endif
    if (path.isEmpty() || pattern.contains(QStringLiteral("..")))
        return {};
    return QDir::cleanPath(path);
}
}

bool LauncherDownloadManager::looksAlreadyBuilt(const QString &projectId, const QString &build,
                                                const QVariantMap &builtFiles) const
{
    if (!isValidProjectId(projectId))
        return false;
    if (readStartedList(startedListPath(m_platformManager)).contains(projectId))
        return true;
    const QString kept = keptFilesDirectory(projectId, build);
    if (!kept.isEmpty() && QFileInfo(kept).isDir() && !relativeFiles(kept).isEmpty())
        return true;
    for (const QVariant &value : builtFiles.value(build).toList()) {
        const QString path = expandedBuiltPattern(value.toString());
        if (path.isEmpty())
            continue;
        const QFileInfo info(path);
        if (!info.fileName().contains(QLatin1Char('*')) && !info.fileName().contains(QLatin1Char('?'))) {
            if (info.exists())
                return true;
            continue;
        }
        if (info.absolutePath().contains(QLatin1Char('*')))
            continue;
        if (!QDir(info.absolutePath()).entryList({info.fileName()}, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot).isEmpty())
            return true;
    }
    return false;
}

void LauncherDownloadManager::noteStarted(const QString &projectId)
{
    const QString path = startedListPath(m_platformManager);
    if (path.isEmpty() || !isValidProjectId(projectId))
        return;
    QJsonObject list = readStartedList(path);
    if (list.contains(projectId))
        return;
    list.insert(projectId, QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(list).toJson(QJsonDocument::Compact));
        file.commit();
    }
}

QString LauncherDownloadManager::managedInstallDirectory(const QString &projectId) const
{
    if (!m_platformManager || !isValidProjectId(projectId))
        return {};
    const QString dataRoot = QFileInfo(m_platformManager->dataDirectory()).canonicalFilePath();
    if (dataRoot.isEmpty())
        return {};
    const QString launcherRoot = QDir(dataRoot).filePath("launchers");
    if (QFileInfo(launcherRoot).canonicalFilePath() != launcherRoot)
        return {};
    const QString target = QDir(launcherRoot).filePath(projectId);
    const QFileInfo targetInfo(target);
    if (!targetInfo.isDir() || targetInfo.isSymLink() || targetInfo.canonicalFilePath() != target)
        return {};
    return target;
}

QString LauncherDownloadManager::savesElsewhereFor(const QString &installDirectory, const QVariantMap &savesOutside)
{
    QString build = installedBuild(installDirectory);
    if (build.isEmpty())
        build = QStringLiteral("linux-x86_64");
    return savesOutside.value(build).toString();
}

QVariantMap LauncherDownloadManager::uninstallSummary(const QString &projectId, const QStringList &savePatterns,
                                                      const QVariantMap &savesOutside) const
{
    const QString target = managedInstallDirectory(projectId);
    if (target.isEmpty())
        return {};
    const QString elsewhere = savesElsewhereFor(target, savesOutside);
    const LauncherFiles sorted = sortLauncherFiles(target, savePatterns, !elsewhere.isEmpty());
    const qint64 made = sorted.copiesBytes + sorted.savesBytes + sorted.otherBytes;
    return {{QStringLiteral("savesKnown"), sorted.savesKnown},
            {QStringLiteral("totalBytes"), double(sorted.totalBytes)},
            {QStringLiteral("copiesBytes"), double(sorted.copiesBytes)},
            {QStringLiteral("savesBytes"), double(sorted.savesBytes)},
            {QStringLiteral("otherBytes"), double(sorted.otherBytes)},
            {QStringLiteral("packagedBytes"), double(qMax<qint64>(0, sorted.totalBytes - made))},
            {QStringLiteral("savesElsewhere"), elsewhere}};
}

bool LauncherDownloadManager::uninstallLauncher(const QString &projectId, const QString &keep,
                                                const QStringList &savePatterns, const QVariantMap &savesOutside)
{
    if (keep != QStringLiteral("all") && keep != QStringLiteral("saves") && keep != QStringLiteral("nothing"))
        return false;
    if (!m_platformManager || !isValidProjectId(projectId)
        || m_activeInstallProjects.contains(projectId))
        return false;

    const QString dataRoot = QFileInfo(m_platformManager->dataDirectory()).canonicalFilePath();
    if (dataRoot.isEmpty())
        return false;

    const QString launcherRoot = QDir(dataRoot).filePath("launchers");
    if (QFileInfo(launcherRoot).canonicalFilePath() != launcherRoot)
        return false;

    const QString target = QDir(launcherRoot).filePath(projectId);
    const QFileInfo targetInfo(target);
    if (!targetInfo.isDir() || targetInfo.isSymLink()
        || targetInfo.canonicalFilePath() != target)
        return false;

    bool isManagedInstallation = false;
    QString flatpakAppId;
    for (const QVariant &entry : installedLaunchers()) {
        if (entry.toMap().value(QStringLiteral("projectId")).toString() == projectId) {
            isManagedInstallation = true;
            flatpakAppId = entry.toMap().value(QStringLiteral("flatpakAppId")).toString();
            break;
        }
    }
    if (!isManagedInstallation)
        return false;

    // A Flatpak-only launcher: Flatpak removes the app (for this player
    // only) and keeps its data, the saves, under ~/.var/app; the runtime
    // stays for other apps. It runs in the background and is logged, so
    // the Library doesn't wait on it.
    if (!flatpakAppId.isEmpty()) {
        const QString flatpak = flatpakProgram();
        if (flatpak.isEmpty()) {
            qCWarning(lcLauncher) << "Flatpak isn't installed any more; only RecompStation's record of"
                                  << flatpakAppId << "is removed";
        } else {
            auto *process = new QProcess(this);
            process->setProcessChannelMode(QProcess::MergedChannels);
            connect(process, &QProcess::finished, this,
                    [process, flatpakAppId](int exitCode, QProcess::ExitStatus status) {
                const QByteArray output = process->readAll();
                process->deleteLater();
                if (status == QProcess::NormalExit && exitCode == 0)
                    qCInfo(lcLauncher) << "Flatpak removed" << flatpakAppId << "(its saves are kept)";
                else
                    qCWarning(lcLauncher).noquote() << "Flatpak couldn't remove" << flatpakAppId << ":"
                                                    << lastLines(output, 3);
            });
            connect(process, &QProcess::errorOccurred, this, [process](QProcess::ProcessError error) {
                if (error == QProcess::FailedToStart)
                    process->deleteLater();
            });
            process->start(flatpak, {QStringLiteral("uninstall"), QStringLiteral("--user"),
                                     QStringLiteral("--noninteractive"), QStringLiteral("--assumeyes"),
                                     flatpakAppId});
        }
        return QDir(target).removeRecursively();
    }

    const QString build = installedBuild(target);
    const LauncherFiles sorted = sortLauncherFiles(target, savePatterns,
                                                   !savesElsewhereFor(target, savesOutside).isEmpty());
    // Only saves kept, but where they are isn't known: nothing is removed.
    if (keep == QStringLiteral("saves") && !sorted.savesKnown) {
        qCWarning(lcLauncher) << "Uninstall stopped: the save locations of" << projectId << "aren't known";
        return false;
    }
    // Copies of the player's game first: the game in the library stays.
    for (const QString &relative : sorted.copies) {
        if (!QFile::remove(QDir(target).filePath(relative)))
            qCWarning(lcLauncher) << "Could not remove a copy of the game in" << projectId << ":" << relative;
    }
    if (!sorted.copies.isEmpty())
        qCInfo(lcLauncher) << "Removed" << sorted.copies.size() << "copy(ies) of the game from" << projectId;
    QStringList keepFiles;
    if (keep == QStringLiteral("all"))
        keepFiles = sorted.saves + sorted.other;
    else if (keep == QStringLiteral("saves"))
        keepFiles = sorted.saves;
    const int kept = setAsideFiles(projectId, target, keepFiles);
    if (kept < 0) {
        qCWarning(lcLauncher) << "Uninstall stopped: could not set aside the player's files for" << projectId;
        return false;
    }
    if (kept > 0)
        qCInfo(lcLauncher) << "Set aside" << kept << "file(s) the launcher created, in"
                           << RecompLogging::redactHome(keptFilesDirectory(projectId, build));
    return QDir(target).removeRecursively();
}
