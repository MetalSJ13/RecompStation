#include "LibraryScanner.h"
#include "DiscSets.h"

#include "PlatformManager.h"
#include "RomArchiveUnpacker.h"
#include "../database/DatabaseManager.h"
#include "Logging.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QSet>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtConcurrent/QtConcurrentRun>

LibraryScanner::LibraryScanner(PlatformManager *platformManager,
                               DatabaseManager *databaseManager,
                               QObject *parent)
    : QObject(parent),
      m_platformManager(platformManager),
      m_databaseManager(databaseManager)
{
    m_watchDebounceTimer.setSingleShot(true);
    m_watchDebounceTimer.setInterval(WatchDebounceMs);
    m_watchBaseInterval = WatchDebounceMs;

    // A system's files have been found on the worker thread: save them here.
    connect(&m_findWatcher, &QFutureWatcher<FoundFiles>::finished, this, [this]() {
        if (!m_asyncScanActive)
            return;
        FoundFiles found = m_findWatcher.result();
        adoptKnownGames(&found);
        m_lastScanCount = 0;
        m_lastUnsupportedCount = found.unsupported;
        m_lastError.clear();
        if (m_asyncHoldNewGames) {
            int newGames = 0;
            found = withoutNewGames(found, &newGames);
            if (newGames > 0) {
                m_heldNewGames.insert(found.platform, newGames);
                m_heldNewGameTotal += newGames;
            }
        }
        const int registered = registerFoundFiles(found);
        finishPlatformAsync(found.platform, registered);
    });

    connect(&m_fileWatcher, &QFileSystemWatcher::directoryChanged,
            this, [this](const QString &path) {
        scheduleAutomaticScan(path);
    });
    connect(&m_watchDebounceTimer, &QTimer::timeout, this, [this]() {
        if (!m_monitoringActive)
            return;

        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        const bool backToBack = now - m_lastWatchCheckMs < 4 * qMax(1, m_watchBaseInterval) + 2000;
        m_lastWatchCheckMs = now;
        m_watchDebounceTimer.setInterval(backToBack
            ? qMin(m_watchDebounceTimer.interval() * 2, m_watchBaseInterval * 8)
            : m_watchBaseInterval);

        qCInfo(lcLibrary) << "Filesystem changes settled; looking for new games.";
        if (!checkForNewGamesAsync())
            m_watchDebounceTimer.start();
    });

    if (m_platformManager) {
        connect(m_platformManager, &PlatformManager::libraryDirectoryChanged,
                this, [this]() {
            if (m_monitoringActive)
                refreshDirectoryWatches();
            else
                startMonitoring();

            // Selecting or changing the library root is an explicit request
            // to use that folder. Scan it immediately so existing games appear
            // without requiring a manual scan or an application restart.
            if (m_platformManager->libraryConfigured())
                scanAllAsync();
        });
        if (m_platformManager->libraryConfigured())
            startMonitoring();
    }
}

int LibraryScanner::lastScanCount() const
{
    return m_lastScanCount;
}

int LibraryScanner::lastUnsupportedCount() const
{
    return m_lastUnsupportedCount;
}

bool LibraryScanner::scanning() const
{
    return m_asyncScanActive || m_scanningAll;
}

QString LibraryScanner::lastError() const
{
    return m_lastError;
}

bool LibraryScanner::monitoringActive() const
{
    return m_monitoringActive;
}

bool LibraryScanner::startMonitoring()
{
    if (!m_platformManager || !m_platformManager->libraryConfigured()) {
        qCWarning(lcLibrary) << "Filesystem monitoring requires a configured library folder.";
        return false;
    }

    const bool wasActive = m_monitoringActive;
    m_monitoringActive = true;
    refreshDirectoryWatches();

    if (!wasActive)
        emit monitoringActiveChanged();
    qCInfo(lcLibrary) << "Filesystem monitoring enabled for"
                      << m_fileWatcher.directories().size() << "directories.";
    return true;
}

void LibraryScanner::stopMonitoring()
{
    m_watchDebounceTimer.stop();
    const QStringList watched = m_fileWatcher.directories();
    if (!watched.isEmpty())
        m_fileWatcher.removePaths(watched);

    m_watchesStarted = false;
    if (m_monitoringActive) {
        m_monitoringActive = false;
        emit monitoringActiveChanged();
        qCInfo(lcLibrary) << "Filesystem monitoring disabled.";
    }
}

void LibraryScanner::scheduleAutomaticScan(const QString &changedPath)
{
    if (!m_monitoringActive)
        return;

    qCDebug(lcLibrary) << "Library folder changed:" << changedPath;
    // Restarting the timer coalesces copy/extract bursts into one scan.
    m_watchDebounceTimer.start();
}

void LibraryScanner::refreshDirectoryWatches()
{
    if (!m_monitoringActive || !m_platformManager)
        return;

    QStringList directories;
    for (const QString &platform : m_platformManager->platforms()) {
        const QString root = m_platformManager->platformDirectory(platform);
        if (root.isEmpty() || !QDir(root).exists())
            continue;

        directories.append(QDir(root).absolutePath());
        QDirIterator iterator(root, QDir::Dirs | QDir::NoDotAndDotDot
                                      | QDir::Readable | QDir::NoSymLinks,
                              QDirIterator::Subdirectories);
        while (iterator.hasNext())
            directories.append(QDir(iterator.next()).absolutePath());
    }

    directories.removeDuplicates();
    QSet<QString> desired;
    for (const QString &path : directories)
        desired.insert(path);

    QStringList stale;
    for (const QString &path : m_fileWatcher.directories()) {
        if (!desired.contains(path))
            stale.append(path);
    }
    if (!stale.isEmpty())
        m_fileWatcher.removePaths(stale);

    QSet<QString> existing;
    for (const QString &path : m_fileWatcher.directories())
        existing.insert(path);

    QStringList missing;
    for (const QString &path : directories) {
        if (!existing.contains(path))
            missing.append(path);
    }

    if (!missing.isEmpty()) {
        const QStringList failed = m_fileWatcher.addPaths(missing);
        if (!failed.isEmpty())
            qCWarning(lcLibrary) << "Could not watch some library directories:" << failed;
        // Files can land in a new folder before its watch starts (Windows
        // starts watches on a separate thread): look once more after the
        // changes settle, so nothing copied in that moment is missed.
        if (m_watchesStarted && failed.size() < missing.size())
            m_watchDebounceTimer.start();
    }
    m_watchesStarted = true;
}

QStringList LibraryScanner::supportedExtensions(const QString &platform) const
{
    if (platform == "GB")
        return {"gb"};
    if (platform == "GBC")
        return {"gbc", "gb"};
    if (platform == "GBA")
        return {"gba"};
    if (platform == "DS")
        return {"nds"};
    // Decrypted 3DS games: cartridge images (.3ds/.cci), single programs
    // (.cxi), installable packages (.cia) and their compressed forms.
    if (platform == "3DS")
        return {"3ds", "cci", "cxi", "cia", "zcci", "zcxi"};
    if (platform == "SNES")
        return {"sfc", "smc"};
    if (platform == "N64")
        return {"z64", "n64", "v64"};
    if (platform == "PS1")
        return {"cue", "chd", "pbp", "iso", "bin", "img"};
    if (platform == "PS2")
        return {"iso", "chd", "cue", "bin"};
    if (platform == "GameCube")
        return {"iso", "gcm", "rvz", "ciso"};
    if (platform == "Wii")
        return {"iso", "wbfs", "rvz"};
    if (platform == "Wii U")
        return {"wua", "wud", "wux"};
    if (platform == "Xbox")
        return {"iso", "xiso"};
    if (platform == "Xbox 360")
        return {"iso"};

    return {};
}

bool LibraryScanner::isDiscCompanionFile(const QString &filePath)
{
    const QFileInfo info(filePath);
    const QString extension = info.suffix().toLower();

    if (extension != "bin" && extension != "img")
        return false;

    const QStringList files = info.dir().entryList(QDir::Files);
    for (const QString &fileName : files) {
        if (QFileInfo(fileName).suffix().compare(
                "cue", Qt::CaseInsensitive) == 0) {
            return true;
        }
    }

    return false;
}

bool LibraryScanner::isBiosFile(const QFileInfo &info)
{
    // A .bin or .img of exactly a console BIOS's size (PS1: 512 KB, PS2:
    // 4 MB) is the BIOS the player keeps beside the games, never a disc
    // image: those are tens or hundreds of megabytes.
    const QString extension = info.suffix().toLower();
    return (extension == QStringLiteral("bin") || extension == QStringLiteral("img"))
        && (info.size() == 512 * 1024 || info.size() == 4 * 1024 * 1024);
}

int LibraryScanner::scanAll()
{
    if (m_asyncScanActive)
        return m_lastScanCount;
    qCDebug(lcLibrary) << "Starting full library scan.";
    emit scanStateChanged();
    emit scanStarted();
    m_scanningAll = true;

    int totalFound = 0;
    int totalUnsupported = 0;
    QStringList errors;

    for (const QString &platform : m_platformManager->platforms()) {
        totalFound += scanPlatform(platform);
        totalUnsupported += m_lastUnsupportedCount;

        if (!m_lastError.isEmpty())
            errors.append(m_lastError);
    }

    m_scanningAll = false;
    emit scanStateChanged();
    m_lastScanCount = totalFound;
    m_lastUnsupportedCount = totalUnsupported;
    m_lastError = errors.join("\n");

    qCInfo(lcLibrary) << "Full library scan finished. Registered games:" << m_lastScanCount;
    if (!m_lastError.isEmpty())
        qCWarning(lcLibrary) << "Full library scan reported errors:" << m_lastError;

    refreshDirectoryWatches();
    emit scanCompleted(m_lastScanCount);
    return m_lastScanCount;
}

bool LibraryScanner::preparePlatformScan(const QString &platform, QString *directoryPath,
                                         QStringList *extensions)
{
    *directoryPath = m_platformManager->platformDirectory(platform);
    *extensions = supportedExtensions(platform);
    if (directoryPath->isEmpty() || extensions->isEmpty()) {
        m_lastError = "Unknown platform: " + platform;
        qCWarning(lcLibrary) << m_lastError;
        return false;
    }
    if (!QDir(*directoryPath).exists()) {
        m_lastError = "Game directory does not exist: " + *directoryPath;
        qCWarning(lcLibrary) << m_lastError;
        return false;
    }
    return true;
}

LibraryScanner::FoundFiles LibraryScanner::findGameFiles(const QString &platform,
                                                          const QString &directoryPath,
                                                          const QStringList &extensions)
{
    QElapsedTimer timer;
    timer.start();
    FoundFiles found;
    found.platform = platform;

    const QSet<QString> acceptedExtensions(extensions.cbegin(), extensions.cend());
    unpackArchivedRoms(platform, directoryPath, extensions);
    unpackArchivedDiscs(platform, directoryPath, extensions);
    const bool discs = isDiscPlatform(platform);

    QStringList images;
    QStringList playlists;
    QDirIterator iterator(
        directoryPath,
        QDir::Files | QDir::Readable | QDir::NoSymLinks,
        QDirIterator::Subdirectories
    );
    while (iterator.hasNext()) {
        const QString filePath = iterator.next();
        const QFileInfo info(filePath);
        const QString extension = info.suffix().toLower();
        if (discs && extension == QStringLiteral("m3u")) {
            playlists.append(info.absoluteFilePath());
            continue;
        }
        if (!acceptedExtensions.contains(extension)) {
            ++found.unsupported;
            continue;
        }
        if (isDiscCompanionFile(filePath))
            continue;
        if (discs && isBiosFile(info))
            continue;
        if (info.completeBaseName().trimmed().isEmpty())
            continue;
        images.append(info.absoluteFilePath());
    }

    QList<DiscSets::Game> games;
    if (discs) {
        // A playlist's discs belong to it, not to games of their own.
        QSet<QString> listed;
        for (const QString &playlist : std::as_const(playlists)) {
            QStringList entries;
            for (const QString &entry : DiscSets::playlistEntries(playlist)) {
                if (acceptedExtensions.contains(QFileInfo(entry).suffix().toLower()))
                    entries.append(entry);
            }
            if (entries.isEmpty())
                continue;
            for (const QString &entry : std::as_const(entries))
                listed.insert(entry);
            games.append(DiscSets::playlistGame(playlist, entries));
        }
        QStringList unlisted;
        for (const QString &image : std::as_const(images)) {
            if (!listed.contains(image))
                unlisted.append(image);
        }
        games += DiscSets::group(unlisted);
    } else {
        for (const QString &image : std::as_const(images))
            games.append({QFileInfo(image).completeBaseName().trimmed(), image, {}, 0});
    }

    for (const DiscSets::Game &game : std::as_const(games)) {
        if (game.title.isEmpty() || game.path.isEmpty())
            continue;
        found.titles.append(game.title);
        found.paths.append(game.path);
        found.discs.append(DiscSets::toJson(game));
    }
    found.elapsedMs = timer.elapsed();
    return found;
}

int LibraryScanner::registerFoundFiles(const FoundFiles &found)
{
    QElapsedTimer timer;
    timer.start();
    // One transaction for the whole system: each separate save waits for
    // the disk, and on Windows far longer than on Linux.
    const bool batched = m_databaseManager->beginBatch();
    for (int i = 0; i < found.paths.size(); ++i) {
        if (m_databaseManager->registerGame(found.titles.at(i), found.platform, found.paths.at(i),
                                            found.discs.value(i))) {
            ++m_lastScanCount;
        } else if (!m_databaseManager->lastError().isEmpty()) {
            m_lastError = m_databaseManager->lastError();
        }
    }
    // Reconcile only after a complete scan without database errors.
    if (m_lastError.isEmpty()
        && !m_databaseManager->reconcilePlatformGames(found.platform, found.paths)) {
        m_lastError = m_databaseManager->lastError();
    }
    if (batched && !m_databaseManager->endBatch() && m_lastError.isEmpty())
        m_lastError = m_databaseManager->lastError();

    qCDebug(lcLibrary) << "Platform scan finished:" << found.platform
                      << "registered:" << m_lastScanCount
                      << "discovered:" << found.paths.size()
                      << "files:" << found.elapsedMs << "ms database:" << timer.elapsed() << "ms";
    if (!m_lastError.isEmpty())
        qCWarning(lcLibrary) << "Platform scan error:" << found.platform << m_lastError;
    return m_lastScanCount;
}

int LibraryScanner::scanPlatform(const QString &platform)
{
    qCDebug(lcLibrary) << "Scanning platform:" << platform;
    m_lastScanCount = 0;
    m_lastUnsupportedCount = 0;
    m_lastError.clear();

    QString directoryPath;
    QStringList extensions;
    if (!preparePlatformScan(platform, &directoryPath, &extensions)) {
        if (!m_scanningAll)
            emit scanCompleted(m_lastScanCount);
        return m_lastScanCount;
    }

    FoundFiles found = findGameFiles(platform, directoryPath, extensions);
    adoptKnownGames(&found);
    m_lastUnsupportedCount = found.unsupported;
    registerFoundFiles(found);
    if (!m_scanningAll)
        emit scanCompleted(m_lastScanCount);
    return m_lastScanCount;
}

// Cartridge ROMs (and GameCube and Wii disc images) dropped into a system's
// folder inside a .zip or .7z are
// unpacked next to the archive, because launchers read the ROM itself. The
// archive goes to the trash once its only file is safely on disk.
void LibraryScanner::unpackArchivedRoms(const QString &platform, const QString &directoryPath,
                                        const QStringList &extensions)
{
    // Cartridges, and single-image discs (GameCube, Wii): one file each.
    static const QStringList cartridgePlatforms{
        QStringLiteral("GB"), QStringLiteral("GBC"), QStringLiteral("GBA"),
        QStringLiteral("DS"), QStringLiteral("3DS"), QStringLiteral("SNES"), QStringLiteral("N64"),
        QStringLiteral("GameCube"), QStringLiteral("Wii")};
    if (!cartridgePlatforms.contains(platform))
        return;

    QStringList archives;
    QDirIterator iterator(directoryPath, QDir::Files | QDir::Readable | QDir::NoSymLinks,
                          QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString path = iterator.next();
        if (RomArchiveUnpacker::isArchive(path))
            archives.append(path);
    }

    for (const QString &archivePath : std::as_const(archives)) {
        QString unpacked;
        QString error;
        switch (RomArchiveUnpacker::unpack(archivePath, extensions, &unpacked, &error)) {
        case RomArchiveUnpacker::Outcome::Unpacked:
            qCInfo(lcLibrary) << "Unpacked" << QFileInfo(unpacked).fileName()
                              << "and moved its archive to the trash" << QFileInfo(archivePath).fileName();
            break;
        case RomArchiveUnpacker::Outcome::UnpackedKept:
            qCInfo(lcLibrary) << "Unpacked" << QFileInfo(unpacked).fileName() << "from"
                              << QFileInfo(archivePath).fileName()
                              << (error.isEmpty() ? QStringLiteral("(archive kept: it holds other files)")
                                                  : QStringLiteral("(") + error + QStringLiteral(")"));
            break;
        case RomArchiveUnpacker::Outcome::SeveralRoms:
            qCInfo(lcLibrary) << "Archive holds several ROMs, left as is (use Add games):"
                              << QFileInfo(archivePath).fileName();
            break;
        case RomArchiveUnpacker::Outcome::Failed:
            qCWarning(lcLibrary) << "Could not unpack" << QFileInfo(archivePath).fileName() << error;
            break;
        case RomArchiveUnpacker::Outcome::AlreadyUnpacked:
        case RomArchiveUnpacker::Outcome::NoRom:
            break;
        }
    }
}

bool LibraryScanner::isDiscPlatform(const QString &platform)
{
    static const QStringList discPlatforms{
        QStringLiteral("PS1"), QStringLiteral("PS2"), QStringLiteral("GameCube"),
        QStringLiteral("Wii"), QStringLiteral("Xbox"), QStringLiteral("Xbox 360")};
    return discPlatforms.contains(platform);
}

// Disc games (PS1, PS2, GameCube, Wii, Xbox, Xbox 360) dropped into their
// folder as .zip or .7z, usually one archive per disc: each is unpacked into
// a folder named after the game, so a game's discs end up together, and the
// archive goes to the trash.
void LibraryScanner::unpackArchivedDiscs(const QString &platform, const QString &directoryPath,
                                         const QStringList &extensions)
{
    if (!isDiscPlatform(platform))
        return;
    QStringList discExtensions = extensions;
    discExtensions << QStringLiteral("sbi");
    discExtensions.removeDuplicates();

    QStringList archives;
    QDirIterator iterator(directoryPath, QDir::Files | QDir::Readable | QDir::NoSymLinks,
                          QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString path = iterator.next();
        if (RomArchiveUnpacker::isArchive(path))
            archives.append(path);
    }

    for (const QString &archivePath : std::as_const(archives)) {
        QString folder;
        QString error;
        switch (RomArchiveUnpacker::unpackDisc(archivePath, discExtensions, &folder, &error)) {
        case RomArchiveUnpacker::Outcome::Unpacked:
            qCInfo(lcLibrary) << "Unpacked" << QFileInfo(archivePath).fileName() << "into"
                              << QFileInfo(folder).fileName() << "and moved the archive to the trash";
            break;
        case RomArchiveUnpacker::Outcome::UnpackedKept:
            qCInfo(lcLibrary) << "Unpacked" << QFileInfo(archivePath).fileName() << "into"
                              << QFileInfo(folder).fileName()
                              << (error.isEmpty() ? QStringLiteral("(archive kept: it holds other files)")
                                                  : QStringLiteral("(") + error + QStringLiteral(")"));
            break;
        case RomArchiveUnpacker::Outcome::Failed:
            // A disc still being copied in can't be read yet; the scan after
            // the copy finishes tries again.
            qCWarning(lcLibrary) << "Could not unpack" << QFileInfo(archivePath).fileName() << error;
            break;
        default:
            break;
        }
    }
}

bool LibraryScanner::scanAllAsync()
{
    return startAsyncScan(false);
}

bool LibraryScanner::checkForNewGamesAsync()
{
    return startAsyncScan(true);
}

void LibraryScanner::adoptKnownGames(FoundFiles *found) const
{
    if (!m_databaseManager || found->discs.isEmpty())
        return;
    const QHash<QString, QString> known = m_databaseManager->knownGamePaths(found->platform);
    if (known.isEmpty())
        return;
    QSet<QString> taken(found->paths.cbegin(), found->paths.cend());
    for (int i = 0; i < found->paths.size(); ++i) {
        const QString discsJson = found->discs.value(i);
        // Already a game's own path: nothing to adopt. (A path that is only
        // known as another game's disc still is.)
        if (known.value(found->paths.at(i)) == found->paths.at(i) || discsJson.isEmpty())
            continue;
        const QJsonArray discs = QJsonDocument::fromJson(discsJson.toUtf8()).object()
                                     .value(QStringLiteral("discs")).toArray();
        for (const QJsonValue &value : discs) {
            const QString owner = known.value(value.toObject().value(QStringLiteral("path")).toString());
            if (owner.isEmpty() || taken.contains(owner))
                continue;
            qCInfo(lcLibrary) << "Disc set without its usual first disc kept as its game:"
                              << QFileInfo(owner).fileName();
            taken.remove(found->paths.at(i));
            found->paths[i] = owner;
            taken.insert(owner);
            break;
        }
    }
}

LibraryScanner::FoundFiles LibraryScanner::withoutNewGames(const FoundFiles &found, int *newGames) const
{
    // Games already in the library, present or not: one whose files come
    // back reappears by itself rather than being offered as new.
    QSet<QString> known;
    for (const QString &gamePath : m_databaseManager->knownGamePaths(found.platform))
        known.insert(gamePath);
    FoundFiles kept = found;
    kept.titles.clear();
    kept.paths.clear();
    kept.discs.clear();
    *newGames = 0;
    for (int i = 0; i < found.paths.size(); ++i) {
        if (!known.contains(found.paths.at(i))) {
            ++*newGames;
            continue;
        }
        kept.titles.append(found.titles.at(i));
        kept.paths.append(found.paths.at(i));
        kept.discs.append(found.discs.value(i));
    }
    return kept;
}

bool LibraryScanner::startAsyncScan(bool holdNewGames)
{
    if (m_asyncScanActive || m_scanningAll || !m_platformManager)
        return false;

    m_asyncHoldNewGames = holdNewGames;
    m_heldNewGames.clear();
    m_heldNewGameTotal = 0;

    m_asyncPlatforms = m_platformManager->platforms();
    m_asyncPlatformIndex = 0;
    m_asyncTotalFound = 0;
    m_asyncUnsupportedCount = 0;
    m_asyncErrors.clear();
    m_lastScanCount = 0;
    m_lastUnsupportedCount = 0;
    m_lastError.clear();
    m_asyncScanActive = true;

    qCDebug(lcLibrary) << "Starting asynchronous library scan across"
                      << m_asyncPlatforms.size() << "platforms.";
    emit scanStateChanged();
    emit scanStarted();
    QTimer::singleShot(0, this, &LibraryScanner::scanNextPlatformAsync);
    return true;
}

void LibraryScanner::scanNextPlatformAsync()
{
    if (!m_asyncScanActive)
        return;

    if (m_asyncPlatformIndex >= m_asyncPlatforms.size()) {
        m_lastScanCount = m_asyncTotalFound;
        m_lastUnsupportedCount = m_asyncUnsupportedCount;
        m_lastError = m_asyncErrors.join("\n");
        m_asyncScanActive = false;
        refreshDirectoryWatches();

        qCInfo(lcLibrary) << "Asynchronous library scan finished. Registered:"
                          << m_lastScanCount << "unsupported files:"
                          << m_lastUnsupportedCount;
        if (!m_lastError.isEmpty())
            qCWarning(lcLibrary) << "Asynchronous library scan errors:" << m_lastError;

        emit scanStateChanged();
        emit scanCompleted(m_lastScanCount);
        if (m_asyncHoldNewGames && m_heldNewGameTotal > 0) {
            qCInfo(lcLibrary) << "New games found, not added yet:" << m_heldNewGameTotal;
            emit newGamesFound(m_heldNewGames, m_heldNewGameTotal);
        }
        return;
    }

    const QString platform = m_asyncPlatforms.at(m_asyncPlatformIndex);
    const int platformCount = m_asyncPlatforms.size();
    const int platformIndex = m_asyncPlatformIndex + 1;
    emit platformScanStarted(platform, platformIndex, platformCount);
    qCDebug(lcLibrary) << "Scanning platform:" << platform;

    m_lastScanCount = 0;
    m_lastUnsupportedCount = 0;
    m_lastError.clear();
    QString directoryPath;
    QStringList extensions;
    if (!preparePlatformScan(platform, &directoryPath, &extensions)) {
        finishPlatformAsync(platform, 0);
        return;
    }
    // The folder is read (and archives unpacked) on a worker thread, so the
    // window keeps drawing; the results are saved when it finishes.
    m_findWatcher.setFuture(QtConcurrent::run(&LibraryScanner::findGameFiles,
                                              platform, directoryPath, extensions));
}

void LibraryScanner::finishPlatformAsync(const QString &platform, int found)
{
    m_asyncTotalFound += found;
    m_asyncUnsupportedCount += m_lastUnsupportedCount;
    if (!m_lastError.isEmpty())
        m_asyncErrors.append(platform + ": " + m_lastError);

    emit platformScanCompleted(platform, found, m_lastUnsupportedCount);
    ++m_asyncPlatformIndex;
    QTimer::singleShot(0, this, &LibraryScanner::scanNextPlatformAsync);
}

void LibraryScanner::setWatchDebounceInterval(int milliseconds)
{
    m_watchBaseInterval = qMax(0, milliseconds);
    m_watchDebounceTimer.setInterval(m_watchBaseInterval);
}
