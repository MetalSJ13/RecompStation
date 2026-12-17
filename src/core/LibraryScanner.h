#pragma once

#include <QFileInfo>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QTimer>
#include <QVariantMap>

class PlatformManager;
class DatabaseManager;

class LibraryScanner : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int lastScanCount READ lastScanCount NOTIFY scanCompleted)
    Q_PROPERTY(int lastUnsupportedCount READ lastUnsupportedCount NOTIFY scanCompleted)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanStateChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY scanCompleted)
    Q_PROPERTY(bool monitoringActive READ monitoringActive NOTIFY monitoringActiveChanged)

public:
    explicit LibraryScanner(
        PlatformManager *platformManager,
        DatabaseManager *databaseManager,
        QObject *parent = nullptr
    );

    int lastScanCount() const;
    int lastUnsupportedCount() const;
    bool scanning() const;
    QString lastError() const;
    bool monitoringActive() const;

    Q_INVOKABLE int scanAll();
    Q_INVOKABLE bool scanAllAsync();
    // An automatic look (at startup, and when the games folder changes):
    // like scanAllAsync, but games that aren't in the library yet are only
    // counted, not added; newGamesFound says how many. Removed games still
    // leave the library, and games already in it are updated.
    Q_INVOKABLE bool checkForNewGamesAsync();
    Q_INVOKABLE int scanPlatform(const QString &platform);
    Q_INVOKABLE bool startMonitoring();
    Q_INVOKABLE void stopMonitoring();
    // How long file changes settle before a rescan (default WatchDebounceMs).
    // Tests shorten it.
    void setWatchDebounceInterval(int milliseconds);

signals:
    void scanStarted();
    void platformScanStarted(const QString &platform, int platformIndex, int platformCount);
    void platformScanCompleted(const QString &platform, int gamesFound, int unsupportedFiles);
    void scanCompleted(int gamesFound);
    // After checkForNewGamesAsync, when it found games not in the library:
    // { "<platform>": count } and the total.
    void newGamesFound(const QVariantMap &countsByPlatform, int total);
    void scanStateChanged();
    void monitoringActiveChanged();

public:
    // What a system's folder holds, found without touching the database, so
    // it can run on a worker thread (unpacking .zip/.7z ROMs included).
    struct FoundFiles {
        QString platform;
        QStringList titles;
        QStringList paths;
        // Per game, parallel to paths: its discs as JSON (DiscSets), or
        // empty for a single-disc game.
        QStringList discs;
        int unsupported = 0;
        qint64 elapsedMs = 0;
    };
    static FoundFiles findGameFiles(const QString &platform, const QString &directoryPath,
                                    const QStringList &extensions);

private:
    static void unpackArchivedRoms(const QString &platform, const QString &directoryPath,
                                   const QStringList &extensions);
    static void unpackArchivedDiscs(const QString &platform, const QString &directoryPath,
                                    const QStringList &extensions);
    static bool isDiscCompanionFile(const QString &filePath);
    static bool isBiosFile(const QFileInfo &info);
    // The checks before a system is scanned; false (with m_lastError) when
    // its folder can't be scanned.
    bool startAsyncScan(bool holdNewGames);
    // Takes out of what was found the games not in the library yet, and
    // counts them (checkForNewGamesAsync).
    // A disc set found without its usual first disc keeps the path of the
    // game it belongs to (by any of its discs), so it isn't a new game.
    void adoptKnownGames(FoundFiles *found) const;
    FoundFiles withoutNewGames(const FoundFiles &found, int *newGames) const;
    bool preparePlatformScan(const QString &platform, QString *directoryPath,
                             QStringList *extensions);
    // Saves what findGameFiles found, as one database transaction.
    int registerFoundFiles(const FoundFiles &found);
    void finishPlatformAsync(const QString &platform, int found);
    static constexpr int WatchDebounceMs = 750;

    PlatformManager *m_platformManager;
    DatabaseManager *m_databaseManager;
    QFileSystemWatcher m_fileWatcher;
    QTimer m_watchDebounceTimer;
    // While a folder keeps changing (a large copy on Windows reports every
    // few seconds), checks back to back wait longer, up to 8× the usual.
    int m_watchBaseInterval = 0;
    qint64 m_lastWatchCheckMs = 0;
    int m_lastScanCount = 0;
    int m_lastUnsupportedCount = 0;
    int m_asyncPlatformIndex = 0;
    int m_asyncTotalFound = 0;
    bool m_asyncHoldNewGames = false;
    QVariantMap m_heldNewGames;
    int m_heldNewGameTotal = 0;
    int m_asyncUnsupportedCount = 0;
    QStringList m_asyncErrors;
    QStringList m_asyncPlatforms;
    bool m_asyncScanActive = false;
    QString m_lastError;
    bool m_scanningAll = false;
    bool m_monitoringActive = false;
    // Set after the first watches of a monitoring session are in place.
    bool m_watchesStarted = false;

public:
    // Systems whose games come on discs, grouped into multi-disc games.
    static bool isDiscPlatform(const QString &platform);
private:
    QStringList supportedExtensions(const QString &platform) const;
    QFutureWatcher<FoundFiles> m_findWatcher;
    void scheduleAutomaticScan(const QString &changedPath);
    void refreshDirectoryWatches();
    void scanNextPlatformAsync();
};