#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>
#include <QVariantList>

class DatabaseManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString lastError READ lastError NOTIFY errorChanged)

public:
    explicit DatabaseManager(QObject *parent = nullptr);
    ~DatabaseManager();

    bool initialize(const QString &path);
    QString lastError() const;

    bool reconcilePlatformGames(const QString &platform,
                                const QStringList &discoveredPaths);
    // Several changes saved as one transaction: one write to disk instead
    // of one per call (each waits for the disk). registerGame and
    // reconcilePlatformGames called in between join it.
    bool beginBatch();
    bool endBatch();
    // `discsJson`: a multi-disc game's discs (DiscSets::toJson), stored with
    // it; gamePath is then its lowest disc. Empty for other games.
    Q_INVOKABLE bool registerGame(const QString &title,
                                  const QString &platform,
                                  const QString &gamePath,
                                  const QString &discsJson = QString());
    Q_INVOKABLE QVariantList games(const QString &platform = QString()) const;
    // Every path the library knows for a system's games, present or not:
    // each game's own path, and each of its discs' paths, to the game's path.
    // A scan uses it so a multi-disc game missing its first disc keeps its
    // place, and a game whose files come back isn't taken for a new one.
    QHash<QString, QString> knownGamePaths(const QString &platform) const;
    Q_INVOKABLE bool associateMetadata(int gameId,
                                       const QString &provider,
                                       int providerGameId,
                                       const QString &metadataTitle,
                                       const QString &overview,
                                       const QString &releaseDate,
                                       int providerPlatformId,
                                       const QString &rating,
                                       const QString &artworkUrl);
    // Inserts metadata only when the local game has no provider association.
    // Existing metadata is never replaced by this fallback-safe operation.
    bool associateMetadataIfMissing(int gameId,
                                    const QString &provider,
                                    int providerGameId,
                                    const QString &metadataTitle,
                                    const QString &overview,
                                    const QString &releaseDate,
                                    int providerPlatformId,
                                    const QString &rating,
                                    const QString &artworkUrl);
    Q_INVOKABLE bool setArtworkPath(int gameId, const QString &artworkPath);
    Q_INVOKABLE QVariantList gamesWithMetadata() const;
    Q_INVOKABLE bool addGameScreenshot(int gameId, const QString &localPath);
    // Records that TheGamesDB was asked for this game's screenshots.
    bool markScreenshotsChecked(int gameId, int providerGameId);
    Q_INVOKABLE bool clearGameScreenshots(int gameId);
    Q_INVOKABLE QVariantList gameScreenshots(int gameId) const;
    Q_INVOKABLE QVariantList gamesNeedingMetadata(bool includePreviouslyChecked = false) const;
    Q_INVOKABLE bool markMetadataLookupAttempt(int gameId, const QString &status);

signals:
    void errorChanged();

private:
    QSqlDatabase m_database;
    // Screenshot files already found on disk. games() runs on every Library
    // change, and checking every screenshot each time slowed it down; a
    // file is checked once per session.
    mutable QSet<QString> m_screenshotsFound;
    QString m_lastError;
    bool m_batchActive = false;
    bool createTables();
    bool associateMetadataInternal(int gameId,
                                   const QString &provider,
                                   int providerGameId,
                                   const QString &metadataTitle,
                                   const QString &overview,
                                   const QString &releaseDate,
                                   int providerPlatformId,
                                   const QString &rating,
                                   const QString &artworkUrl,
                                   bool onlyIfMissing);
};
