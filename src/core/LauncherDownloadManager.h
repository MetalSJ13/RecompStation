#pragma once

#include <QFutureWatcher>
#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QString>
#include <QVariantList>

#include "ArchiveExtractor.h"

class PlatformManager;
class QNetworkReply;

class LauncherDownloadManager : public QObject
{
    Q_OBJECT

public:
    explicit LauncherDownloadManager(
        PlatformManager *platformManager,
        QObject *parent = nullptr
    );
    ~LauncherDownloadManager() override;

    // expectedSha256: the hex SHA-256 the release publishes for this asset
    // (GitHub's asset "digest"). When given, a download that doesn't match is
    // refused; without one the download is kept but counted as unverified.
    Q_INVOKABLE int downloadAsset(
        const QString &projectId,
        const QString &assetName,
        const QString &downloadUrl,
        qint64 expectedSize = -1,
        const QString &expectedSha256 = QString()
    );

    Q_INVOKABLE void cancelDownload(int requestId);

    // releaseTag is recorded so Game Details can show the installed version.
    // With replaceExisting, an installed launcher is updated: the new version
    // is unpacked beside it, the two folders are swapped, the player's own
    // files move across, and any failure puts the old version back.
    Q_INVOKABLE int installDownloadedAsset(
        const QString &projectId,
        const QString &assetName,
        const QString &packageFormat,
        const QString &expectedExecutable,
        const QString &releaseTag = QString(),
        bool replaceExisting = false,
        // "linux-x86_64" or "windows-x86_64": recorded with the install. A
        // Windows build may leave expectedExecutable empty: the download's
        // one main .exe is used.
        const QString &build = QString()
    );

    // A launcher published only as a Flatpak bundle (catalog packageFormat
    // "flatpak"): the downloaded .flatpak is installed for the player alone
    // with "flatpak install --user --reinstall" (no administrator rights,
    // nothing outside their home folder; Flatpak fetches the runtime the
    // bundle names, from the remote the bundle names), then its folder here
    // records the app ID and release like any other launcher. Flatpak must
    // already be installed: RecompStation never installs it.
    Q_INVOKABLE int installFlatpakBundle(
        const QString &projectId,
        const QString &assetName,
        const QString &appId,
        const QString &releaseTag = QString(),
        bool replaceExisting = false,
        const QString &build = QString(),
        // When the download is a zip: the bundle inside it.
        const QString &bundleInZip = QString()
    );
    // The flatpak program on the regular program path, or "" without one.
    QString flatpakProgram() const;
    Q_INVOKABLE bool flatpakAvailable() const { return !flatpakProgram().isEmpty(); }
    // For tests: use this program as flatpak ("" for none).
    void setFlatpakProgramForTesting(const QString &program);
    static bool isValidFlatpakAppId(const QString &appId);

    // SHA-256 of a file as lowercase hex, or an empty string if unreadable.
    static QString sha256OfFile(const QString &path);
    // Finishes or undoes an update that was interrupted mid-swap (run at
    // startup). Returns how many were recovered.
    int recoverInterruptedUpdates();

    Q_INVOKABLE QVariantList installedLaunchers() const;
    // Removes a managed launcher. Files the launcher or player created in its
    // folder (saves, settings, portable mode) are first moved to
    // keptFilesDirectory(), and put back when the launcher is installed again.
    //
    // keep says what of the files the launcher made is kept: "all" (the
    // default), "saves" (only files matching its save locations; refused
    // when none are known) or "nothing". Copies of the player's game in its
    // folder are deleted whatever keep says; the library is never touched.
    // savePatterns: the catalog's save locations for the launcher (paths in
    // its folder; a trailing / takes a whole folder, * and ? one level).
    // savesOutside: where the launcher keeps its saves outside its folder,
    // by build ("linux-x86_64": "~/.local/share/Name"); for the installed
    // build, its saves are known (none are in its folder) and are never
    // touched.
    Q_INVOKABLE bool uninstallLauncher(const QString &projectId, const QString &keep = QStringLiteral("all"),
                                       const QStringList &savePatterns = {},
                                       const QVariantMap &savesOutside = {});
    // What uninstalling would do with the launcher's files: savesKnown,
    // totalBytes (its whole folder), copiesBytes (copies of the player's
    // game), savesBytes, otherBytes (everything else it made) and
    // packagedBytes (the download itself), and savesElsewhere (where its
    // saves are kept outside its folder, or "").
    // Whether a launcher that builds the game on its first start has most
    // likely built it already, so installing needn't warn: RecompStation
    // started it before (noteStarted), its files from an earlier install are
    // kept in launcher-data, or one of the catalog's builtFiles for the build
    // ("~/…", "%APPDATA%\\…", "%LOCALAPPDATA%\\…"; * in the last part) is
    // there. Only patterns for this system's builds are looked at.
    Q_INVOKABLE bool looksAlreadyBuilt(const QString &projectId, const QString &build,
                                       const QVariantMap &builtFiles = {}) const;
    // Notes that RecompStation started a launcher (and so its first-start
    // build), for looksAlreadyBuilt.
    Q_INVOKABLE void noteStarted(const QString &projectId);
    Q_INVOKABLE QVariantMap uninstallSummary(const QString &projectId, const QStringList &savePatterns = {},
                                             const QVariantMap &savesOutside = {}) const;
    // Fetches a project's own recomplauncher.json (https, GitHub only, up to
    // 512 KB, format 1) into its installed launcher's folder; then
    // launchManifestFetched(projectId, ok).
    Q_INVOKABLE void fetchLaunchManifest(const QString &projectId, const QString &url);
    // Kept apart per build: a Windows launcher's files never end up in the
    // Linux launcher's folder, or the reverse.
    Q_INVOKABLE QString keptFilesDirectory(const QString &projectId, const QString &build = QString()) const;
    // The build recorded in an installed launcher's folder ("" for Linux
    // installs from before builds were recorded).
    static QString installedBuild(const QString &installDirectory);
    // At startup, before any download: removes what interrupted downloads
    // and installs left in the staging area (partial files, extraction
    // folders, archives that were never installed). Nothing there is reused
    // after a restart. Returns how many entries were removed, or -1 when the
    // staging area isn't where it should be (then nothing is touched).
    int cleanUpStaging();

signals:
    void downloadProgress(
        int requestId,
        qint64 bytesReceived,
        qint64 bytesTotal
    );
    void downloadCompleted(
        int requestId,
        const QString &projectId,
        const QString &assetName,
        const QString &filePath
    );
    void downloadFailed(int requestId, const QString &message);
    void installationCompleted(
        int requestId,
        const QString &projectId,
        const QString &executablePath
    );
    void installationFailed(int requestId, const QString &message);
    void launchManifestFetched(const QString &projectId, bool ok);

private:
    // Returns how many files were moved, or -1 when one couldn't be.
    int setAsideUserFiles(const QString &projectId, const QString &installDirectory);
    int setAsideFiles(const QString &projectId, const QString &installDirectory, const QStringList &files);
    struct LauncherFiles {
        QStringList copies, saves, other;
        qint64 copiesBytes = 0, savesBytes = 0, otherBytes = 0, totalBytes = 0;
        bool savesKnown = false;
    };
    // Sorts the files a launcher made in its folder into copies of the
    // player's game, saves and the rest.
    LauncherFiles sortLauncherFiles(const QString &installDirectory, const QStringList &savePatterns,
                                    bool savesElsewhere = false) const;
    static QString savesElsewhereFor(const QString &installDirectory, const QVariantMap &savesOutside);
    QString managedInstallDirectory(const QString &projectId) const;
    int restoreKeptFiles(const QString &projectId, const QString &installDirectory);
    // Files the player or launcher created in an install (not in its package).
    static QStringList playerFiles(const QString &installDirectory);
    // Swaps a freshly unpacked version in for the installed one.
    bool replaceInstallation(const QString &projectId, const QString &newDirectory,
                             const QString &destination, const QString &executableRelative,
                             QString *error);
    QString launcherRoot() const;
    // What downloads verified, by staged file path, until it is installed.
    struct Checksum { QString sha256; bool verified = false; };
    QHash<QString, Checksum> m_checksums;

    struct Download;

    PlatformManager *m_platformManager = nullptr;
    QNetworkAccessManager m_network;
    QHash<int, Download *> m_downloads;
    QHash<int, QFutureWatcher<ArchiveExtractor::Result> *> m_installations;
    QSet<QString> m_activeTargets;
    QSet<QString> m_activeInstallProjects;
    int m_nextRequestId = 1;
    bool m_flatpakOverridden = false;
    QString m_flatpakOverride;
    // Moves the files of a launcher folder RecompStation no longer
    // recognises (an incomplete install) to the kept files, and removes it.
    bool setAsideIncompleteFolder(const QString &projectId, const QString &build,
                                  const QString &destination, QString *error);

    void receiveDownloadData(int requestId);
    void finishDownload(int requestId);
    void failDownload(int requestId, const QString &message);

    static bool isValidProjectId(const QString &projectId);
    static bool isValidAssetName(const QString &assetName);
    static bool isValidHttpsUrl(const QString &url);
    static bool isSafeRelativePath(const QString &path);
};
