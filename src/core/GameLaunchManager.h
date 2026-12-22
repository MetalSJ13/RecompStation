#pragma once

#include <QProcessEnvironment>

#include <memory>

#include "LaunchPreparer.h"

#include <QHash>
#include <QSet>
#include <QTimer>
#include <functional>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class LauncherDownloadManager;
class PlatformManager;
class ProjectCatalog;
class SettingsManager;
class WineSupport;
class QProcess;

class GameLaunchManager : public QObject
{
    Q_OBJECT

public:
    explicit GameLaunchManager(
        LauncherDownloadManager *launcherDownloadManager,
        QObject *parent = nullptr
    );
    ~GameLaunchManager() override;

    void setProjectCatalog(ProjectCatalog *catalog);
    void setSettingsManager(SettingsManager *settings);
    // Windows launchers run through this Wine (Linux only).
    void setWineSupport(WineSupport *wine);
    // Where the player's systems' folders are (for their BIOS files).
    void setPlatformManager(PlatformManager *platforms);

    Q_INVOKABLE bool launchProject(const QString &projectId);
    // Prepares the launcher with the player's game file (see LaunchPreparer)
    // and starts it.
    // Whether a project's own launch steps (recomplauncher.json) are kept
    // beside its install.
    Q_INVOKABLE bool hasLaunchManifest(const QString &projectId) const;
    // discPaths: a game on several discs, each disc's file in disc order
    // ("" for a missing one), for launchers that take every disc.
    Q_INVOKABLE bool launchGame(const QString &projectId, const QString &gamePath,
                                const QStringList &discPaths = QStringList());
    // A plain explanation for a launcher's last lines of output, when they
    // say why it couldn't start (empty otherwise).
    static QString explainLauncherOutput(const QStringList &lines);
    Q_INVOKABLE bool isRunning(const QString &projectId) const;
    // The status line under Play: whether Play will just work.
    Q_INVOKABLE QVariantMap launchReadiness(const QString &projectId, const QString &gamePath);
    // For a launcher that uses a BIOS: {needed, required, found, file,
    // folder}; {needed: false} for the others.
    Q_INVOKABLE QVariantMap biosStatus(const QString &projectId) const;
    // Before the player uninstalls a launcher that built the game outside
    // its own folder ("beforeUninstall"): runs the launcher's own cleanup,
    // which removes the built game and keeps the saves. False when there
    // is nothing to run.
    Q_INVOKABLE bool cleanUpBeforeUninstall(const QString &projectId);

signals:
    void launchPrepared(const QString &projectId, const QVariantList &steps);
    void launchStarted(const QString &projectId, qint64 processId);
    void launchFailed(const QString &projectId, const QString &message);
    void processFinished(const QString &projectId, int exitCode, bool crashed);
    // A game file finished being checked in the background: ask
    // launchReadiness() again for an up-to-date answer.
    void launchReadinessChanged();

private:
    // How the launcher's program is started: for the game, and for the step
    // that prepares it from the player's file first ("prepare" recipes).
    struct LaunchCommand
    {
        QString program;
        QString workingDirectory;
        QString executable;           // the launcher's program file (for the log)
        QStringList leadingArguments; // through Wine: the program itself
        QProcessEnvironment environment;
        QStringList afterPrepare;     // the game's arguments once prepared
        QString preparedFile;         // the file the step leaves when it's done
        std::shared_ptr<const LaunchCommand> next; // what starts once prepared
    };
    // Registry values a Windows launcher reads its game from: on Windows, or
    // in Wine's registry through "wine reg add".
    void writeRegistryValues(const QString &projectId, const QVariantList &values, bool throughWine);
    // A Flatpak-only launcher: its app ID, or "" for any other launcher.
    QString installedFlatpakApp(const QString &projectId) const;
    bool launchFlatpak(const QString &projectId, const QString &appId, const QString &gamePath,
                       const QStringList &discPaths);
    bool startsAtLowerPriority(const QString &projectId) const;
    void noteFirstStartDone(const QString &projectId) const;
    bool startLauncherProcess(const QString &projectId, const LaunchCommand &command,
                              const QStringList &arguments, bool preparing);

    QString installDirectory(const QString &projectId, QString *executablePath = nullptr) const;
    LaunchPreparer::Options preparationOptions(const QString &projectId) const;
    // Whether the installed launcher is a Windows build.
    bool isWindowsLauncher(const QString &projectId) const;
    // A Windows launcher on Linux, started through Wine (not on Windows).
    bool runsThroughWine(const QString &projectId) const;
    QString launcherFolder(const QString &projectId) const;
    // Through Wine, N64Recomp and HarbourMasters launchers can be given the
    // game file as on Windows: their folders inside Wine's C: drive.
    bool wineCanPrepare(const QString &projectId, LaunchPreparer::Options *options) const;
    // The line under Play for a Windows launcher, and why it can't start.
    QVariantMap wineReadiness(const QString &gamePath) const;

    LauncherDownloadManager *m_launcherDownloadManager = nullptr;
    ProjectCatalog *m_projectCatalog = nullptr;
    SettingsManager *m_settingsManager = nullptr;
    WineSupport *m_wine = nullptr;
    PlatformManager *m_platforms = nullptr;
    LaunchPreparer m_preparer;
    QHash<QString, QProcess *> m_processes;
    // Launchers that start the game as a program of its own and close
    // ("gameProcess" in the recipe): watched until that program closes.
    QHash<QString, QTimer *> m_gameWatches;
    // After the launcher closes: waits while programs it started still run
    // (sessionPrograms: their names, empty once none is left) or while the
    // recipe's gameProcess runs, then reports the session finished.
    void watchSession(const QString &projectId, std::function<QStringList()> sessionPrograms,
                      const QString &gameProcess, int exitCode, bool crashed);
    QSet<QString> m_inspecting;  // game files being read in the background
};
