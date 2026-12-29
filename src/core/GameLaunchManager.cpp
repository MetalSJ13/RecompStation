#include "GameLaunchManager.h"
#include "BiosLocator.h"
#include "PlatformManager.h"
#include "WineSupport.h"

#include "LauncherDownloadManager.h"
#include "Logging.h"
#include "SettingsManager.h"
#include "projects/ProjectCatalog.h"

#include <QDir>
#include <QFile>
#include <cstdio>
#include <QFileInfo>
#include <QProcess>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QProcessEnvironment>
#include <QSettings>
#include <QSysInfo>
#include <memory>
#include <QVariantMap>
#include <QDirIterator>

#ifdef Q_OS_WIN
#include <windows.h>
#include <tlhelp32.h>
#else
#include <QSocketNotifier>
#include <cerrno>
#include <fcntl.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace {
// A launcher's own output (stdout and stderr): written in full to
// logs/launchers/<project>.log (the previous run is kept as .previous.log),
// echoed to the terminal, and the last lines kept in memory so a crash can
// be explained in runtime.log.
struct LauncherOutput
{
    static constexpr int TailLines = 40;
    QFile file;
    QStringList tail;
    QByteArray partial;
    QElapsedTimer timer;
    // Unix: the read end of the pipe the launcher writes to. It is
    // RecompStation's own, not QProcess's, so it stays open after the
    // launcher exits: a game the launcher started writes to the same pipe,
    // and would be stopped by SIGPIPE if it were closed (RE:UC Recomp).
    int pipeFd = -1;

    // Reads what is there without waiting; false once every writer closed it.
    bool drain()
    {
#ifndef Q_OS_WIN
        if (pipeFd < 0)
            return false;
        char buffer[16384];
        for (;;) {
            const ssize_t count = ::read(pipeFd, buffer, sizeof buffer);
            if (count > 0) {
                append(QByteArray(buffer, int(count)));
                continue;
            }
            if (count < 0 && errno == EINTR)
                continue;
            if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
                return true;
            ::close(pipeFd);
            pipeFd = -1;
            finish();
            return false;
        }
#else
        return false;
#endif
    }

    void open(const QString &projectId, const QString &program)
    {
        timer.start();
        const QString directory = RecompLogging::logDirectory();
        if (directory.isEmpty())
            return;
        const QString folder = QDir(directory).filePath(QStringLiteral("launchers"));
        QDir().mkpath(folder);
        const QString path = QDir(folder).filePath(projectId + QStringLiteral(".log"));
        const QString previous = QDir(folder).filePath(projectId + QStringLiteral(".previous.log"));
        QFile::remove(previous);
        QFile::rename(path, previous);
        file.setFileName(path);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            file.write(RecompLogging::redactHome(
                QStringLiteral("# %1 started %2\n# %3\n")
                    .arg(projectId, QDateTime::currentDateTime().toString(Qt::ISODate), program)).toUtf8());
            file.flush();
        }
    }

    void append(const QByteArray &data)
    {
        fwrite(data.constData(), 1, size_t(data.size()), stderr);
        partial += data;
        int newline;
        while ((newline = partial.indexOf('\n')) >= 0) {
            addLine(QString::fromUtf8(partial.left(newline)));
            partial.remove(0, newline + 1);
        }
        // Very long output without newlines (progress bars) is cut into lines.
        if (partial.size() > 4096) {
            addLine(QString::fromUtf8(partial));
            partial.clear();
        }
    }

    void addLine(QString line)
    {
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        line = RecompLogging::redactHome(line);
        if (file.isOpen()) {
            file.write(line.toUtf8());
            file.write("\n");
            file.flush();
        }
        tail.append(line);
        if (tail.size() > TailLines)
            tail.removeFirst();
    }

    void finish()
    {
        if (!partial.isEmpty()) {
            addLine(QString::fromUtf8(partial));
            partial.clear();
        }
        file.close();
    }
};
}

GameLaunchManager::GameLaunchManager(
    LauncherDownloadManager *launcherDownloadManager,
    QObject *parent
)
    : QObject(parent)
    , m_launcherDownloadManager(launcherDownloadManager)
{
#ifdef Q_OS_LINUX
    // A program a launcher starts "detached" (Qt's startDetached, a double
    // fork with setsid: Mario Strikers' settings app starting the game)
    // leaves the launcher's session and would be handed to init. As a
    // subreaper RecompStation becomes its parent instead, so it can still
    // be waited for (sessionProgramsOf) and is reaped when it ends.
    ::prctl(PR_SET_CHILD_SUBREAPER, 1);
#endif
    m_preparer.setBackgroundReads(true);
}

GameLaunchManager::~GameLaunchManager()
{
    for (QProcess *process : m_processes) {
        if (process && process->state() != QProcess::NotRunning) {
            process->terminate();
            if (!process->waitForFinished(1500)) {
                process->kill();
                process->waitForFinished(1000);
            }
        }
    }
}

void GameLaunchManager::setProjectCatalog(ProjectCatalog *catalog)
{
    m_projectCatalog = catalog;
}

void GameLaunchManager::setSettingsManager(SettingsManager *settings)
{
    m_settingsManager = settings;
}

void GameLaunchManager::setWineSupport(WineSupport *wine)
{
    m_wine = wine;
}

bool GameLaunchManager::isWindowsLauncher(const QString &projectId) const
{
    if (!m_launcherDownloadManager)
        return false;
    for (const QVariant &entry : m_launcherDownloadManager->installedLaunchers()) {
        const QVariantMap installation = entry.toMap();
        if (installation.value(QStringLiteral("projectId")).toString() != projectId)
            continue;
        return installation.value(QStringLiteral("build")).toString().startsWith(QStringLiteral("windows-"))
            || installation.value(QStringLiteral("executablePath")).toString()
                   .endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive);
    }
    return false;
}

// Wine's %LOCALAPPDATA%: <prefix>/drive_c/users/<user>/AppData/Local, if
// Wine has made it (it does on its first start). The prefix is WINEPREFIX or
// ~/.wine, as with Open Wine's C: drive.
static QString wineLocalAppData(const WineSupport *wine)
{
    if (!wine)
        return {};
    QString user = qEnvironmentVariable("USER");
    if (user.isEmpty())
        user = QDir::home().dirName();
    const QString path = QDir(wine->cDrive()).filePath(QStringLiteral("users/%1/AppData/Local").arg(user));
    return QFileInfo(path).isDir() ? path : QString();
}

static QString wineRoamingAppData(const WineSupport *wine)
{
    const QString local = wineLocalAppData(wine);
    if (local.isEmpty())
        return {};
    const QString path = QDir(local).filePath(QStringLiteral("../Roaming"));
    return QFileInfo(path).isDir() ? QDir::cleanPath(path) : QString();
}

namespace {
// Whether a program with this name is running: "brawl-engine" matches
// brawl-engine and, for a Windows game through Wine, brawl-engine.exe.
bool processRunning(const QString &name)
{
    const QString wanted = name.toLower();
    const QString wantedExe = wanted.endsWith(QStringLiteral(".exe")) ? wanted : wanted + QStringLiteral(".exe");
    const auto matches = [&](QString candidate) {
        candidate = candidate.toLower();
        return candidate == wanted || candidate == wantedExe;
    };
#ifdef Q_OS_WIN
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return false;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    for (BOOL more = Process32FirstW(snapshot, &entry); more && !found; more = Process32NextW(snapshot, &entry))
        found = matches(QString::fromWCharArray(entry.szExeFile));
    CloseHandle(snapshot);
    return found;
#else
    // /proc/<pid>/cmdline: the program as it was started (through Wine,
    // its Windows path, "Z:\...\brawl-engine.exe").
    const QDir proc(QStringLiteral("/proc"));
    const QStringList entries = proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &pid : entries) {
        bool numeric = false;
        pid.toLongLong(&numeric);
        if (!numeric)
            continue;
        QFile cmdline(proc.filePath(pid + QStringLiteral("/cmdline")));
        if (!cmdline.open(QIODevice::ReadOnly))
            continue;
        const QByteArray first = cmdline.read(4096).split('\0').value(0);
        QString program = QString::fromLocal8Bit(first);
        program = program.mid(qMax(program.lastIndexOf(QLatin1Char('/')), program.lastIndexOf(QLatin1Char('\\'))) + 1);
        if (!program.isEmpty() && matches(program))
            return true;
    }
    return false;
#endif
}
}

#ifndef Q_OS_WIN
// The programs still running in a launcher's session (it starts in one of
// its own: setsid), by name; zombies left out. Programs a launcher starts
// stay in it unless they start a session of their own.
// When a process started, in clock ticks since boot (/proc/<pid>/stat's
// 22nd field), 0 when unknown.
qint64 processStartTicks(qint64 pid)
{
    QFile stat(QStringLiteral("/proc/%1/stat").arg(pid));
    if (!stat.open(QIODevice::ReadOnly))
        return 0;
    const QByteArray line = stat.read(1024);
    const int close = line.lastIndexOf(')');
    const QList<QByteArray> fields = line.mid(close + 2).split(' ');
    return fields.size() > 19 ? fields.at(19).toLongLong() : 0;
}

QStringList sessionProgramsOf(qint64 sessionId, const QSet<qint64> &ownChildren, qint64 startedAfterTicks)
{
    QStringList names;
    if (sessionId <= 0)
        return names;
    const qint64 self = ::getpid();
    const qint64 ownSession = ::getsid(0);
    const QDir proc(QStringLiteral("/proc"));
    const QStringList entries = proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &pid : entries) {
        bool numeric = false;
        pid.toLongLong(&numeric);
        if (!numeric)
            continue;
        QFile stat(proc.filePath(pid + QStringLiteral("/stat")));
        if (!stat.open(QIODevice::ReadOnly))
            continue;
        const QByteArray line = stat.read(1024);
        const int open = line.indexOf('(');
        const int close = line.lastIndexOf(')');
        if (open < 0 || close < open)
            continue;
        // After the name: state, parent, process group, session.
        const QList<QByteArray> fields = line.mid(close + 2).split(' ');
        if (fields.size() < 4)
            continue;
        const qint64 parent = fields.at(1).toLongLong();
        const qint64 session = fields.at(3).toLongLong();
        // Handed to RecompStation after leaving a launcher's session: a
        // program of its own session that isn't one RecompStation started
        // (those are in `ownChildren`) and isn't in RecompStation's session.
        // Only programs started since the launcher: a file manager opened from
        // RecompStation earlier is adopted the same way, but isn't the game.
        const bool adopted = parent == self && session != ownSession && !ownChildren.contains(pid.toLongLong())
            && fields.size() > 19 && fields.at(19).toLongLong() >= startedAfterTicks;
        if (fields.at(0) == "Z") {
            if (adopted)
                ::waitpid(pid_t(pid.toLongLong()), nullptr, WNOHANG);  // reaped: it has ended
            continue;
        }
        if (session != sessionId && !adopted)
            continue;
        names << QString::fromLocal8Bit(line.mid(open + 1, close - open - 1));
    }
    return names;
}
#endif

void GameLaunchManager::watchSession(const QString &projectId, std::function<QStringList()> sessionPrograms,
                                     const QString &gameProcess, int exitCode, bool crashed)
{
    // The launcher has just closed. A game it named (gameProcess) may take a
    // moment to appear: it gets 10 s. Programs still running from the
    // launcher are waited for as long as they run.
    auto *timer = new QTimer(this);
    timer->setInterval(1000);
    auto seenGame = std::make_shared<bool>(false);
    auto announced = std::make_shared<bool>(false);
    auto waited = std::make_shared<QElapsedTimer>();
    waited->start();
    m_gameWatches.insert(projectId, timer);
    const auto check = [this, projectId, sessionPrograms, gameProcess, exitCode, crashed, timer, seenGame,
                        announced, waited]() {
        const QStringList programs = sessionPrograms ? sessionPrograms() : QStringList();
        const bool gameRunning = !gameProcess.isEmpty() && processRunning(gameProcess);
        if (gameRunning)
            *seenGame = true;
        const bool running = gameRunning || !programs.isEmpty();
        if (running && !*announced) {
            *announced = true;
            QStringList names = programs;
            if (gameRunning && !names.contains(gameProcess))
                names << gameProcess;
            names.removeDuplicates();
            qCInfo(lcGameLaunch).noquote() << projectId << "launcher closed; still running from it:"
                                           << names.join(QStringLiteral(", "))
                                           << "- waiting for them to close";
        }
        const bool waitingForGame = !gameProcess.isEmpty() && !*seenGame && waited->elapsed() < 10000;
        if (running || waitingForGame)
            return;
        timer->stop();
        m_gameWatches.remove(projectId);
        timer->deleteLater();
        if (*announced)
            qCInfo(lcGameLaunch).noquote() << projectId << "everything it started closed after"
                                           << waited->elapsed() / 1000 << "s";
        emit processFinished(projectId, exitCode, crashed && !*announced);
    };
    connect(timer, &QTimer::timeout, this, check);
    timer->start();
    check();
}

bool GameLaunchManager::wineCanPrepare(const QString &projectId, LaunchPreparer::Options *options) const
{
    if (!m_projectCatalog)
        return false;
    const QString method = m_projectCatalog->project(projectId).value(QStringLiteral("launch")).toMap()
                               .value(QStringLiteral("method")).toString();
    LaunchPreparer::Options result = preparationOptions(projectId);
    result.system = QStringLiteral("windows");
    if (method == QStringLiteral("n64recomp")) {
        result.localAppData = wineLocalAppData(m_wine);
        if (result.localAppData.isEmpty())
            return false; // Wine hasn't made its folders yet: the launcher asks this once.
    } else if (method == QStringLiteral("manual")) {
        // Only its fixed options (Kirby Setup's folder, inside its own).
    } else if (method == QStringLiteral("selectfile") || method == QStringLiteral("fileargument")
               || method == QStringLiteral("discargument") || method == QStringLiteral("placefile")
               || method == QStringLiteral("recomplauncher")) {
        // The game file's path as Wine shows it to the launcher (Z:\...).
        result.winePaths = true;
        result.appData = wineRoamingAppData(m_wine);
        result.localAppData = wineLocalAppData(m_wine);
        const QVariantMap recipe = m_projectCatalog->project(projectId).value(QStringLiteral("launch")).toMap();
        QVariantList entries = recipe.value(QStringLiteral("selectFiles")).toList();
        if (recipe.contains(QStringLiteral("placeFile")))
            entries.append(recipe.value(QStringLiteral("placeFile")));
        bool needsAppData = false;
        for (const QVariant &item : std::as_const(entries)) {
            const QVariantMap entry = item.toMap();
            if (entry.value(QStringLiteral("folder")).toString() == QStringLiteral("userdata")
                && entry.value(QStringLiteral("windowsBase")).toString() != QStringLiteral("launcher")) {
                const bool local = entry.value(QStringLiteral("windowsBase")).toString() == QStringLiteral("local");
                needsAppData = needsAppData || (local ? result.localAppData.isEmpty() : result.appData.isEmpty());
            }
        }
        if (needsAppData)
            return false; // Wine hasn't made its folders yet: the launcher asks this once.
    } else if (method != QStringLiteral("harbourmasters")) {
        return false; // folders set by variables stay as they are
    }
    if (options)
        *options = result;
    return true;
}

bool GameLaunchManager::hasLaunchManifest(const QString &projectId) const
{
    const QString directory = installDirectory(projectId);
    return !directory.isEmpty()
        && QFileInfo::exists(QDir(directory).filePath(QStringLiteral(".recompstation-launch.json")));
}

bool GameLaunchManager::runsThroughWine(const QString &projectId) const
{
    return isWindowsLauncher(projectId)
        && ProjectCatalog::systemForKernelType(QSysInfo::kernelType()) != QStringLiteral("windows");
}

QVariantMap GameLaunchManager::wineReadiness(const QString &gamePath) const
{
    const bool hasGame = !gamePath.isEmpty() && QFileInfo(gamePath).isFile();
    QVariantMap result{
        {QStringLiteral("method"), QStringLiteral("wine")},
        {QStringLiteral("gameFile"), hasGame ? gamePath : QString()},
        {QStringLiteral("dataFolder"), QString()},
        {QStringLiteral("savesFolder"), QString()},
        {QStringLiteral("wineDrive"), m_wine ? m_wine->cDrive() : QString()}
    };
    auto set = [&result](const QString &state, const QString &tone,
                         const QString &title, const QString &detail) {
        result.insert(QStringLiteral("state"), state);
        result.insert(QStringLiteral("tone"), tone);
        result.insert(QStringLiteral("title"), title);
        result.insert(QStringLiteral("detail"), detail);
        return result;
    };
    if (!m_settingsManager || !m_settingsManager->windowsLaunchersThroughWine())
        return set(QStringLiteral("wine_off"), QStringLiteral("warn"),
                   QStringLiteral("Turn on Windows launchers through Wine to play"),
                   QStringLiteral("It's off in Settings › Library. The launcher stays installed."));
    if (!m_wine || !m_wine->isAvailable())
        return set(QStringLiteral("wine_missing"), QStringLiteral("warn"),
                   QStringLiteral("Wine isn't installed"),
                   QStringLiteral("Install Wine with your system's package manager to play. The launcher stays installed."));
    if (!hasGame)
        return set(QStringLiteral("no_game"), QStringLiteral("warn"),
                   QStringLiteral("Add your copy of the game"),
                   QStringLiteral("RecompStation doesn't supply games. Add the file from your own copy."));
    return set(QStringLiteral("wine"), QStringLiteral("ok"),
               QStringLiteral("Ready to play through Wine %1").arg(m_wine->version()),
               QStringLiteral("The Windows launcher opens to its own menu, where you pick your game file."));
}

// The folder a launcher starts in: the folder of its program (an archive
// can keep it in a subfolder), or its install folder for a start script.
QString GameLaunchManager::launcherFolder(const QString &projectId) const
{
    QString executablePath;
    const QString directory = installDirectory(projectId, &executablePath);
    if (executablePath.isEmpty()
        || (!isWindowsLauncher(projectId)
            && QFileInfo(executablePath).suffix().compare(QStringLiteral("sh"), Qt::CaseInsensitive) == 0))
        return directory;
    return QFileInfo(executablePath).absolutePath();
}

QString GameLaunchManager::installDirectory(const QString &projectId, QString *executablePath) const
{
    if (!m_launcherDownloadManager)
        return {};
    for (const QVariant &entry : m_launcherDownloadManager->installedLaunchers()) {
        const QVariantMap installation = entry.toMap();
        if (installation.value(QStringLiteral("projectId")).toString() == projectId) {
            if (executablePath)
                *executablePath = installation.value(QStringLiteral("executablePath")).toString();
            return installation.value(QStringLiteral("directory")).toString();
        }
    }
    return {};
}

LaunchPreparer::Options GameLaunchManager::preparationOptions(const QString &projectId) const
{
    LaunchPreparer::Options options;
    (void)installDirectory(projectId, &options.executablePath);
    if (m_projectCatalog && m_platforms) {
        const QVariantMap launch = m_projectCatalog->project(projectId).value(QStringLiteral("launch")).toMap();
        if (launch.contains(QStringLiteral("bios"))) {
            const QString system = launch.value(QStringLiteral("bios")).toMap().value(QStringLiteral("system")).toString();
            options.biosPath = BiosLocator::findBios(system,
                                                     m_platforms->platformDirectory(BiosLocator::libraryFolder(system)));
        }
    }
    if (m_settingsManager) {
        options.prepareFiles = m_settingsManager->prepareGameFiles();
        options.fullscreen = m_settingsManager->startGamesFullscreen();
        options.windowMode = m_settingsManager->launchWindowMode(projectId);
        options.defaultFullscreenApplied = m_settingsManager->defaultFullscreenApplied(projectId);
    }
    return options;
}

void GameLaunchManager::setPlatformManager(PlatformManager *platforms)
{
    m_platforms = platforms;
}

bool GameLaunchManager::cleanUpBeforeUninstall(const QString &projectId)
{
    if (!m_projectCatalog)
        return false;
    const QVariantMap project = m_projectCatalog->project(projectId);
    if (project.value(QStringLiteral("launch")).toMap().contains(QStringLiteral("menuEntries"))) {
        LaunchPreparer::Options menuOptions = preparationOptions(projectId);
        menuOptions.winePaths = runsThroughWine(projectId);
        const int removed = LaunchPreparer::removeMenuEntries(project, installDirectory(projectId), menuOptions);
        qCInfo(lcGameLaunch) << "Removed" << removed << "application-menu entry(ies) of" << projectId;
    }
    if (!project.value(QStringLiteral("launch")).toMap().contains(QStringLiteral("beforeUninstall")))
        return false;
    LaunchPreparer::Options options = preparationOptions(projectId);
    options.winePaths = runsThroughWine(projectId);
    const LaunchPreparer::Cleanup cleanup =
        LaunchPreparer::uninstallCleanup(project, installDirectory(projectId), options);
    if (cleanup.program.isEmpty()) {
        qCInfo(lcGameLaunch) << "Nothing to clean up before uninstalling" << projectId
                             << (options.winePaths ? "(through Wine it is left as it is)" : "");
        return false;
    }
    // In the background, and logged: the launcher's own folder is removed
    // meanwhile, and the program isn't in it.
    auto *process = new QProcess(this);
    process->setProgram(cleanup.program);
    process->setArguments(cleanup.arguments);
    process->setWorkingDirectory(QFileInfo(cleanup.program).absolutePath());
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (auto it = cleanup.environment.cbegin(); it != cleanup.environment.cend(); ++it)
        environment.insert(it.key(), it.value());
    process->setProcessEnvironment(environment);
    process->setProcessChannelMode(QProcess::MergedChannels);
    connect(process, &QProcess::finished, this, [process, projectId](int exitCode, QProcess::ExitStatus status) {
        const QByteArray output = process->readAll().right(400);
        process->deleteLater();
        if (status == QProcess::NormalExit && exitCode == 0)
            qCInfo(lcGameLaunch) << "Removed the game" << projectId << "built; its saves are kept";
        else
            qCWarning(lcGameLaunch).noquote() << "Couldn't remove the game" << projectId << "built:"
                                              << QString::fromUtf8(output).trimmed();
    });
    connect(process, &QProcess::errorOccurred, this, [process, projectId](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        qCWarning(lcGameLaunch) << "Couldn't start the cleanup before uninstalling" << projectId;
        process->deleteLater();
    });
    qCInfo(lcGameLaunch) << "Removing the game" << projectId << "built, before uninstalling it";
    process->start();
    return true;
}

QVariantMap GameLaunchManager::biosStatus(const QString &projectId) const
{
    const QVariantMap bios = m_projectCatalog
        ? m_projectCatalog->project(projectId).value(QStringLiteral("launch")).toMap()
              .value(QStringLiteral("bios")).toMap()
        : QVariantMap();
    if (bios.isEmpty() || !m_platforms)
        return {{QStringLiteral("needed"), false}};
    const QString system = bios.value(QStringLiteral("system")).toString();
    const QString folder = m_platforms->platformDirectory(BiosLocator::libraryFolder(system));
    const QString found = BiosLocator::findBios(system, folder);
    return {{QStringLiteral("needed"), true},
            {QStringLiteral("name"), BiosLocator::displayName(system)},
            {QStringLiteral("system"), BiosLocator::libraryFolder(system)},
            {QStringLiteral("required"), bios.value(QStringLiteral("required")).toBool()},
            {QStringLiteral("found"), !found.isEmpty()},
            {QStringLiteral("file"), QFileInfo(found).fileName()},
            {QStringLiteral("folder"), m_platforms->displayPath(folder)}};
}

QVariantMap GameLaunchManager::launchReadiness(const QString &projectId, const QString &gamePath)
{
    if (!m_projectCatalog)
        return {};
    const QVariantMap project = m_projectCatalog->project(projectId);
    if (project.isEmpty())
        return {};
    LaunchPreparer::Options options = preparationOptions(projectId);
    if (runsThroughWine(projectId)) {
        QVariantMap wine = wineReadiness(gamePath);
        const QString state = wine.value(QStringLiteral("state")).toString();
        if (state != QStringLiteral("wine") || !wineCanPrepare(projectId, &options))
            return wine;
    }
    QVariantMap readiness = m_preparer.readiness(project, gamePath, launcherFolder(projectId), options);
    if (runsThroughWine(projectId) && m_wine) {
        readiness.insert(QStringLiteral("detail"), readiness.value(QStringLiteral("detail")).toString()
                             + QStringLiteral(" Runs through Wine %1.").arg(m_wine->version()));
        readiness.insert(QStringLiteral("wineDrive"), m_wine->cDrive());
    }
    // Read new game files off the UI thread (up to 64 MB each); the answer
    // arrives through launchReadinessChanged().
    for (const QString &path : m_preparer.takePendingReads()) {
        if (m_inspecting.contains(path))
            continue;
        m_inspecting.insert(path);
        auto *watcher = new QFutureWatcher<N64RomInfo>(this);
        connect(watcher, &QFutureWatcher<N64RomInfo>::finished, this, [this, watcher, path]() {
            m_preparer.storeInspection(path, watcher->result());
            m_inspecting.remove(path);
            watcher->deleteLater();
            emit launchReadinessChanged();
        });
        watcher->setFuture(QtConcurrent::run([path]() { return RomInspector::inspectN64File(path); }));
    }
    return readiness;
}

bool GameLaunchManager::launchProject(const QString &projectId)
{
    return launchGame(projectId, QString());
}

bool GameLaunchManager::launchGame(const QString &projectId, const QString &gamePath,
                                   const QStringList &discPaths)
{
    qCInfo(lcGameLaunch).noquote() << "Play" << projectId << "· game file"
        << (gamePath.isEmpty() ? QStringLiteral("none") : RecompLogging::redactHome(gamePath));
    if (!m_launcherDownloadManager || projectId.trimmed().isEmpty())
        return false;

    if (isRunning(projectId))
        return false;

    if (QProcess *previous = m_processes.take(projectId))
        previous->deleteLater();

    const QString flatpakApp = installedFlatpakApp(projectId);
    if (!flatpakApp.isEmpty())
        return launchFlatpak(projectId, flatpakApp, gamePath, discPaths);

    QString executablePath;
    QString workingDirectory = installDirectory(projectId, &executablePath);
    const bool throughWine = runsThroughWine(projectId);
    const bool nativeWindows = !throughWine && isWindowsLauncher(projectId);
    if (throughWine) {
        if (m_wine)
            m_wine->refresh();
        const QVariantMap readiness = wineReadiness(gamePath);
        const QString state = readiness.value(QStringLiteral("state")).toString();
        if (state == QStringLiteral("wine_off") || state == QStringLiteral("wine_missing")) {
            qCWarning(lcGameLaunch) << "Windows launcher not started:" << projectId << state;
            emit launchFailed(projectId, readiness.value(QStringLiteral("title")).toString() + QStringLiteral(". ")
                                             + readiness.value(QStringLiteral("detail")).toString());
            return false;
        }
    }

    const QFileInfo executableInfo(executablePath);
    if (executablePath.isEmpty() || !executableInfo.isFile()
        || executableInfo.isSymLink() || (!throughWine && !executableInfo.isExecutable())) {
        qCWarning(lcGameLaunch) << "Launcher executable validation failed for:" << projectId;
        emit launchFailed(projectId,
                          QStringLiteral("The installed launcher is missing or is not executable."));
        return false;
    }

    // "installedStart": once the launcher has set the game up, the program
    // it leaves in its own folder starts instead (Kirby Setup's
    // Game/Play Kirby.sh opens the game's launcher, with its settings).
    QString installedStart;
    if (!throughWine && m_projectCatalog) {
        const QString relative = m_projectCatalog->project(projectId).value(QStringLiteral("launch")).toMap()
                                     .value(QStringLiteral("installedStart")).toMap()
                                     .value(nativeWindows ? QStringLiteral("windows") : QStringLiteral("linux")).toString();
        if (!relative.isEmpty()) {
            const QString root = QFileInfo(executableInfo.absolutePath()).canonicalFilePath();
            const QFileInfo candidate(QDir(executableInfo.absolutePath()).filePath(relative));
            const QString canonical = candidate.canonicalFilePath();
            if (candidate.isFile() && !candidate.isSymLink() && !canonical.isEmpty()
                && canonical.startsWith(root + QLatin1Char('/'))) {
                installedStart = canonical;
                qCInfo(lcGameLaunch).noquote() << projectId << "is set up; starts"
                                               << RecompLogging::redactHome(canonical);
            }
        }
    }

    LaunchPreparer::Plan plan;
    // Windows launchers get their game file like on Linux, on Windows and
    // through Wine (N64Recomp and HarbourMasters ones, in Wine's C: drive or
    // their own folder; file arguments and selected files as Z:\ paths);
    // other Windows launchers through Wine pick it themselves.
    LaunchPreparer::Options wineOptions;
    const bool prepareThroughWine = throughWine && wineCanPrepare(projectId, &wineOptions);
    if (m_projectCatalog && (!throughWine || prepareThroughWine)) {
        const QVariantMap project = m_projectCatalog->project(projectId);
        LaunchPreparer::Options options = throughWine ? wineOptions : preparationOptions(projectId);
        options.discPaths = discPaths;
        if (!project.isEmpty())
            plan = m_preparer.prepare(project, gamePath, launcherFolder(projectId), options);
        if (plan.defaultFullscreenApplied && m_settingsManager)
            m_settingsManager->markDefaultFullscreenApplied(projectId);
    }
    if (!plan.steps.isEmpty()) {
        QStringList titles;
        for (const QVariant &step : std::as_const(plan.steps))
            titles << step.toMap().value(QStringLiteral("title")).toString();
        qCInfo(lcGameLaunch).noquote() << projectId << "prepared:" << titles.join(QStringLiteral("; "));
    }
    if (!installedStart.isEmpty())
        plan.arguments.clear();
    if (!plan.registryValues.isEmpty())
        writeRegistryValues(projectId, plan.registryValues, throughWine);
    emit launchPrepared(projectId, plan.steps);

    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    {
        // Set by the AppImage runtime for RecompStation itself; a launcher
        // that is (or checks for) an AppImage would otherwise think it is
        // running from RecompStation's.
        for (const char *name : {"APPDIR", "APPIMAGE", "ARGV0", "OWD", "APPIMAGE_UUID"})
            environment.remove(QString::fromLatin1(name));
        for (auto it = plan.environment.cbegin(); it != plan.environment.cend(); ++it)
            environment.insert(it.key(), it.value());
        // Settings a Windows launcher needs only through Wine (from a fixed
        // list the catalog checks), such as how it reads controllers.
        if (throughWine && m_projectCatalog) {
            const QVariantMap wineSettings =
                m_projectCatalog->project(projectId).value(QStringLiteral("wineSettings")).toMap();
            for (auto it = wineSettings.cbegin(); it != wineSettings.cend(); ++it)
                environment.insert(it.key(), it.value().toString());
            if (!wineSettings.isEmpty())
                qCInfo(lcGameLaunch).noquote() << projectId << "Wine settings:"
                                               << wineSettings.keys().join(QStringLiteral(", "));
        }
        // Launchers that build the game first find RecompStation's copy of
        // their build tools (RetroPorting's cmake-clang pack) through
        // RETCOMM_TOOLCHAIN_DIR, as the path the launcher reads: Wine's Z:
        // drive through Wine, backslashes on Windows.
        QString toolchain = m_projectCatalog
            ? m_projectCatalog->project(projectId).value(QStringLiteral("toolchain")).toString()
            : QString();
        // Through Wine, the Windows launcher needs the Windows tools (it
        // looks for bin/cmake.exe): their own copy, "<id>-windows".
        if (throughWine && !toolchain.isEmpty()
            && !m_projectCatalog->project(toolchain + QStringLiteral("-windows")).isEmpty())
            toolchain += QStringLiteral("-windows");
        if (!toolchain.isEmpty()) {
            const QString toolDirectory = installDirectory(toolchain);
            if (!toolDirectory.isEmpty()) {
                QString value = QDir::cleanPath(toolDirectory);
                if (throughWine)
                    value = QStringLiteral("Z:") + value.replace(QLatin1Char('/'), QLatin1Char('\\'));
                else if (nativeWindows)
                    value = QDir::toNativeSeparators(value);
                environment.insert(QStringLiteral("RETCOMM_TOOLCHAIN_DIR"), value);
                qCInfo(lcGameLaunch) << projectId << "uses the build tools from" << toolchain;
            } else {
                qCWarning(lcGameLaunch) << projectId << "needs" << toolchain << "which isn't installed";
            }
        }
    }

    // Startup scripts often rely on being invoked from their installation
    // directory (for example, "./run.sh") so their relative asset paths work.
    LaunchCommand command;
    command.environment = environment;
    command.executable = executableInfo.absoluteFilePath();
    command.workingDirectory = executableInfo.absolutePath();
    if (throughWine) {
        // wine <program>.exe, from the program's own folder, with the
        // player's environment (and WINEPREFIX) unchanged.
        command.program = m_wine->program();
        command.leadingArguments << executableInfo.absoluteFilePath();
        qCInfo(lcGameLaunch).noquote() << projectId << "starts through Wine" << m_wine->version();
    } else if (nativeWindows) {
        // <program>.exe from its own folder, where it looks for its files.
        command.program = executableInfo.absoluteFilePath();
    } else if (executableInfo.suffix().compare(QStringLiteral("sh"), Qt::CaseInsensitive) == 0) {
        const QString relativePath =
            QDir(workingDirectory).relativeFilePath(executableInfo.absoluteFilePath());
        if (relativePath == QStringLiteral("..")
            || relativePath.startsWith(QStringLiteral("../"))) {
            qCWarning(lcGameLaunch) << "Launcher script is outside its installation directory:"
                                    << projectId;
            emit launchFailed(projectId,
                              QStringLiteral("The launcher script is outside its installation directory."));
            return false;
        }
        command.workingDirectory = workingDirectory;
        command.program = QStringLiteral("./") + relativePath;
    } else {
        // A program from its own folder, like on Windows: an archive often
        // keeps it in a subfolder, beside the files it looks for.
        command.program = executableInfo.absoluteFilePath();
    }
    if (!installedStart.isEmpty()) {
        const QFileInfo start(installedStart);
        command.executable = start.absoluteFilePath();
        command.workingDirectory = start.absolutePath();
        command.leadingArguments.clear();
        if (start.suffix().compare(QStringLiteral("cmd"), Qt::CaseInsensitive) == 0) {
            command.program = QStringLiteral("cmd.exe");
            command.leadingArguments << QStringLiteral("/c") << QDir::toNativeSeparators(start.absoluteFilePath());
        } else {
            command.program = start.absoluteFilePath();
        }
    }

    // A launcher that prepares the game from the player's file first (once,
    // or every time when it has no "done" file) runs that step, then starts.
    // A project's own launch steps can name other programs in the install
    // for preparing and for starting (Scooby-Doo: the game beside its
    // launcher); they run like the launcher, from their own folder.
    const auto commandFor = [&](const QString &path) {
        LaunchCommand result = command;
        if (path.isEmpty())
            return result;
        const QFileInfo info(path);
        result.executable = info.absoluteFilePath();
        result.workingDirectory = info.absolutePath();
        if (throughWine) {
            result.leadingArguments = QStringList{info.absoluteFilePath()};
        } else {
            result.program = info.absoluteFilePath();
            if (!info.isExecutable() && !nativeWindows) {
                QFile::setPermissions(info.absoluteFilePath(),
                                      QFile::permissions(info.absoluteFilePath()) | QFileDevice::ExeOwner);
            }
        }
        return result;
    };
    const LaunchCommand startCommand = commandFor(plan.startProgram);
    if (plan.prepareFirst) {
        qCInfo(lcGameLaunch).noquote() << projectId << "prepares the game first";
        LaunchCommand prepareCommand = commandFor(plan.prepareProgram);
        prepareCommand.afterPrepare = plan.arguments;
        prepareCommand.preparedFile = plan.preparedFile;
        prepareCommand.next = std::make_shared<LaunchCommand>(startCommand);
        return startLauncherProcess(projectId, prepareCommand, plan.prepareArguments, true);
    }
    return startLauncherProcess(projectId, startCommand, plan.arguments, false);
}

QString GameLaunchManager::installedFlatpakApp(const QString &projectId) const
{
    if (!m_launcherDownloadManager)
        return {};
    for (const QVariant &entry : m_launcherDownloadManager->installedLaunchers()) {
        const QVariantMap installation = entry.toMap();
        if (installation.value(QStringLiteral("projectId")).toString() == projectId)
            return installation.value(QStringLiteral("flatpakAppId")).toString();
    }
    return {};
}

// flatpak run <app> <the game's arguments>. The app is sandboxed with no
// access to the player's files, so the folder holding the game file (and
// each disc) is shared with it read-only for this one run; nothing is
// granted permanently.
bool GameLaunchManager::launchFlatpak(const QString &projectId, const QString &appId,
                                      const QString &gamePath, const QStringList &discPaths)
{
    const QString flatpak = m_launcherDownloadManager->flatpakProgram();
    if (flatpak.isEmpty()) {
        qCWarning(lcGameLaunch) << "Flatpak launcher not started, Flatpak is missing:" << projectId;
        emit launchFailed(projectId, QStringLiteral("This launcher is a Flatpak, and Flatpak isn't installed any more. "
                                                    "Install Flatpak with your system's software manager to play it."));
        return false;
    }

    LaunchPreparer::Plan plan;
    if (m_projectCatalog) {
        const QVariantMap project = m_projectCatalog->project(projectId);
        LaunchPreparer::Options options = preparationOptions(projectId);
        options.discPaths = discPaths;
        if (!project.isEmpty())
            plan = m_preparer.prepare(project, gamePath, launcherFolder(projectId), options);
    }
    emit launchPrepared(projectId, plan.steps);

    QStringList arguments{QStringLiteral("run")};
    QStringList folders;
    for (const QString &path : QStringList{gamePath} + discPaths) {
        if (path.isEmpty())
            continue;
        const QString folder = QFileInfo(path).absolutePath();
        // Flatpak reads "path:ro"; a folder with a colon in its name can't
        // be shared that way (the game's own file picker still works).
        if (folder.contains(QLatin1Char(':'))) {
            qCWarning(lcGameLaunch) << projectId << "game folder has a colon; not shared with the Flatpak";
            continue;
        }
        if (!folders.contains(folder))
            folders << folder;
    }
    for (const QString &folder : std::as_const(folders))
        arguments << QStringLiteral("--filesystem=%1:ro").arg(folder);
    for (auto it = plan.environment.cbegin(); it != plan.environment.cend(); ++it)
        arguments << QStringLiteral("--env=%1=%2").arg(it.key(), it.value());
    arguments << appId;

    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const char *name : {"APPDIR", "APPIMAGE", "ARGV0", "OWD", "APPIMAGE_UUID"})
        environment.remove(QString::fromLatin1(name));

    LaunchCommand command;
    command.program = flatpak;
    command.executable = flatpak;
    command.workingDirectory = QDir::homePath();
    command.leadingArguments = arguments;
    command.environment = environment;
    qCInfo(lcGameLaunch).noquote() << projectId << "starts through Flatpak as" << appId
                                   << QStringLiteral("(%1 folder(s) shared read-only)").arg(folders.size());
    return startLauncherProcess(projectId, command, plan.arguments, false);
}

void GameLaunchManager::writeRegistryValues(const QString &projectId, const QVariantList &values,
                                             bool throughWine)
{
    for (const QVariant &item : values) {
        const QVariantMap entry = item.toMap();
        const QString key = entry.value(QStringLiteral("key")).toString();
        const QString name = entry.value(QStringLiteral("value")).toString();
        const QString data = entry.value(QStringLiteral("data")).toString();
        bool ok = false;
        if (throughWine) {
            // In the Wine prefix the launcher runs in (WINEPREFIX unchanged).
            QProcess reg;
            reg.setProgram(m_wine->program());
            reg.setArguments({QStringLiteral("reg"), QStringLiteral("add"),
                              QStringLiteral("HKEY_CURRENT_USER\\") + key,
                              QStringLiteral("/v"), name, QStringLiteral("/t"), QStringLiteral("REG_SZ"),
                              QStringLiteral("/d"), data, QStringLiteral("/f")});
            reg.setProcessChannelMode(QProcess::MergedChannels);
            reg.start();
            ok = reg.waitForFinished(30000) && reg.exitStatus() == QProcess::NormalExit
                && reg.exitCode() == 0;
            if (reg.state() != QProcess::NotRunning) {
                reg.kill();
                reg.waitForFinished(2000);
            }
        } else {
            QSettings settings(QStringLiteral("HKEY_CURRENT_USER\\") + key, QSettings::NativeFormat);
            settings.setValue(name, data);
            settings.sync();
            ok = settings.status() == QSettings::NoError;
        }
        if (ok)
            qCInfo(lcGameLaunch).noquote() << projectId << "selected the game in its registry value" << name;
        else
            qCWarning(lcGameLaunch).noquote() << projectId << "couldn't set its registry value" << name;
    }
}

namespace {
// Noted in the launcher's folder once its first start has finished: until
// then a launcher that builds the game runs at a lower priority. The folder
// goes with an uninstall, so a new install builds at the lower priority again.
const QString kFirstStartDone = QStringLiteral(".recompstation-first-start-done");
}

bool GameLaunchManager::startsAtLowerPriority(const QString &projectId) const
{
    if (!m_projectCatalog || !m_projectCatalog->project(projectId).value(QStringLiteral("buildsOnFirstStart")).toBool())
        return false;
    const QString install = installDirectory(projectId);
    return !install.isEmpty() && !QFileInfo::exists(QDir(install).filePath(kFirstStartDone));
}

void GameLaunchManager::noteFirstStartDone(const QString &projectId) const
{
    const QString install = installDirectory(projectId);
    if (install.isEmpty())
        return;
    QFile marker(QDir(install).filePath(kFirstStartDone));
    if (!marker.exists() && marker.open(QIODevice::WriteOnly)) {
        marker.close();
        qCInfo(lcGameLaunch).noquote() << projectId << "finished its first start; later starts run at normal priority";
    }
}

bool GameLaunchManager::startLauncherProcess(const QString &projectId, const LaunchCommand &command,
                                             const QStringList &arguments, bool preparing)
{
    auto *process = new QProcess(this);
    // A launcher that builds the game on its first start: a lower priority
    // until that start has finished, so the build gives way to everything
    // else and the computer stays responsive (what it starts inherits it).
    const bool lowerPriority = startsAtLowerPriority(projectId);
    if (lowerPriority)
        qCInfo(lcGameLaunch).noquote() << projectId << "starts at a lower priority until its first start has finished";
#ifdef Q_OS_WIN
    if (lowerPriority) {
        process->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
            args->flags |= BELOW_NORMAL_PRIORITY_CLASS;
        });
    }
#endif
    process->setWorkingDirectory(command.workingDirectory);
    process->setProcessEnvironment(command.environment);
    process->setProgram(command.program);
    process->setArguments(command.leadingArguments + arguments);
    process->setProcessChannelMode(QProcess::MergedChannels);
    m_processes.insert(projectId, process);

    auto output = std::make_shared<LauncherOutput>();
    output->open(preparing ? projectId + QStringLiteral(".prepare") : projectId, command.executable);
    int pipeWriteEnd = -1;
#ifndef Q_OS_WIN
    // The launcher's output through a pipe of RecompStation's own (see
    // LauncherOutput::pipeFd): read until the launcher and every program it
    // started have closed it.
    int fds[2] = {-1, -1};
    if (::pipe2(fds, O_CLOEXEC) == 0) {
        ::fcntl(fds[0], F_SETFL, ::fcntl(fds[0], F_GETFL) | O_NONBLOCK);
        output->pipeFd = fds[0];
        pipeWriteEnd = fds[1];
        process->setProcessChannelMode(QProcess::ForwardedChannels);
        process->setChildProcessModifier([writeEnd = fds[1], lowerPriority]() {
            ::setsid();  // a session of its own: what it starts can be followed
            ::dup2(writeEnd, STDOUT_FILENO);
            ::dup2(writeEnd, STDERR_FILENO);
            if (lowerPriority)
                ::setpriority(PRIO_PROCESS, 0, 10);
        });
        auto *notifier = new QSocketNotifier(fds[0], QSocketNotifier::Read, this);
        connect(notifier, &QSocketNotifier::activated, this, [notifier, output]() {
            if (!output->drain()) {
                notifier->setEnabled(false);
                notifier->deleteLater();
            }
        });
    }
#endif
#ifndef Q_OS_WIN
    if (pipeWriteEnd < 0)
        process->setChildProcessModifier([lowerPriority]() {
            ::setsid();
            if (lowerPriority)
                ::setpriority(PRIO_PROCESS, 0, 10);
        });
#endif
    // What the launcher starts, to wait for after it closes: on Linux its
    // session (its process ID once started), on Windows a job object, which
    // the programs it starts join too.
    auto sessionId = std::make_shared<qint64>(0);
    auto sessionStart = std::make_shared<qint64>(0);
#ifdef Q_OS_WIN
    std::shared_ptr<void> job(CreateJobObjectW(nullptr, nullptr), [](void *handle) {
        if (handle)
            CloseHandle(handle);
    });
#endif
    if (pipeWriteEnd < 0) {
        connect(process, &QProcess::readyReadStandardOutput, this, [process, output]() {
            output->append(process->readAllStandardOutput());
        });
    }

    connect(process, &QProcess::started, this, [process, sessionId, sessionStart
#ifdef Q_OS_WIN
                                                 , job
#endif
    ]() {
        *sessionId = process->processId();
#ifndef Q_OS_WIN
        *sessionStart = processStartTicks(process->processId());
#endif
#ifdef Q_OS_WIN
        if (job) {
            HANDLE handle = OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE, DWORD(process->processId()));
            if (handle) {
                AssignProcessToJobObject(job.get(), handle);
                CloseHandle(handle);
            }
        }
#endif
    });
    connect(process, &QProcess::started, this, [this, projectId, process, preparing]() {
        qCInfo(lcGameLaunch).noquote() << projectId << (preparing ? "preparing, process" : "started, process")
                                       << process->processId();
        emit launchStarted(projectId, process->processId());
    });

    connect(process, &QProcess::errorOccurred, this,
            [this, projectId, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;

        const QString message = process->errorString();
        qCCritical(lcGameLaunch) << "Could not start" << projectId << ":" << message;
        m_processes.remove(projectId);
        emit launchFailed(projectId, message);
        process->deleteLater();
    });

    connect(process,
            qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this,
            [this, projectId, process, output, command, preparing, sessionId, sessionStart
#ifdef Q_OS_WIN
             , job
#endif
            ](int exitCode, QProcess::ExitStatus exitStatus) {
        if (m_processes.value(projectId) == process)
            m_processes.remove(projectId);
        if (output->pipeFd >= 0) {
            output->drain();  // the rest arrives while programs it started still write
        } else {
            output->append(process->readAllStandardOutput());
            output->finish();
        }
        const qint64 seconds = output->timer.elapsed() / 1000;
        const bool crashed = exitStatus == QProcess::CrashExit;
        if (crashed || exitCode != 0) {
            // The launcher's last words are usually the explanation.
            qCWarning(lcGameLaunch).noquote()
                << projectId << (preparing ? QStringLiteral("preparing:") : QString())
                << (crashed ? QStringLiteral("crashed") : QStringLiteral("exited with code %1").arg(exitCode))
                << QStringLiteral("after %1 s; its last %2 lines of output (full output in %3):")
                       .arg(seconds).arg(output->tail.size())
                       .arg(RecompLogging::redactHome(output->file.fileName()));
            QStringList excerpt;
            for (const QString &line : std::as_const(output->tail))
                excerpt << QStringLiteral("    | ") + line;
            RecompLogging::writeBlock(excerpt);
        } else {
            qCInfo(lcGameLaunch).noquote() << projectId << (preparing ? "prepared the game in" : "closed normally after")
                                           << seconds << "s";
        }
        // The first start (the build, then the game) is over once the
        // launcher itself has closed without crashing.
        if (!preparing && !crashed)
            noteFirstStartDone(projectId);
        process->deleteLater();
        if (preparing) {
            // The game is ready when the step ended well and left the file
            // that shows it (if the recipe names one): then it starts.
            const bool ready = !crashed && exitCode == 0
                && (command.preparedFile.isEmpty() || QFileInfo::exists(command.preparedFile));
            if (ready) {
                startLauncherProcess(projectId, command.next ? *command.next : command,
                                     command.afterPrepare, false);
                return;
            }
            // A step that stopped part-way may have left the file that
            // shows it finished; without it, the next Play tries again.
            if (!command.preparedFile.isEmpty() && QFileInfo::exists(command.preparedFile)) {
                QFile::remove(command.preparedFile);
                qCInfo(lcGameLaunch).noquote() << projectId << "will prepare again on the next Play";
            }
            const QString explained = GameLaunchManager::explainLauncherOutput(output->tail);
            emit launchFailed(projectId, !explained.isEmpty()
                                             ? explained
                                             : QStringLiteral("Preparing the game from your file didn't finish. "
                                                              "The launcher's log has the details."));
            return;
        }
        if (crashed || exitCode != 0) {
            const QString explained = GameLaunchManager::explainLauncherOutput(output->tail);
            if (!explained.isEmpty()) {
                emit processFinished(projectId, exitCode, crashed);
                emit launchFailed(projectId, explained);
                return;
            }
        }
        const QString gameProcess = m_projectCatalog
            ? m_projectCatalog->project(projectId).value(QStringLiteral("launch")).toMap()
                  .value(QStringLiteral("gameProcess")).toString()
            : QString();
        std::function<QStringList()> sessionPrograms;
#ifdef Q_OS_WIN
        sessionPrograms = [job]() {
            JOBOBJECT_BASIC_ACCOUNTING_INFORMATION info{};
            if (!job || !QueryInformationJobObject(job.get(), JobObjectBasicAccountingInformation, &info,
                                                   sizeof(info), nullptr)
                || info.ActiveProcesses == 0)
                return QStringList();
            return QStringList{QStringLiteral("%1 program(s)").arg(info.ActiveProcesses)};
        };
#else
        const qint64 session = *sessionId;
        const qint64 startedTicks = *sessionStart;
        sessionPrograms = [this, session, startedTicks]() {
            QSet<qint64> started;
            for (const QProcess *running : std::as_const(m_processes))
                started.insert(running->processId());
            return sessionProgramsOf(session, started, startedTicks);
        };
#endif
        if (!gameProcess.isEmpty() || !sessionPrograms().isEmpty()) {
            watchSession(projectId, sessionPrograms, gameProcess, exitCode, crashed);
            return;
        }
        emit processFinished(projectId, exitCode, crashed);
    });

    process->start();
#ifndef Q_OS_WIN
    if (pipeWriteEnd >= 0)
        ::close(pipeWriteEnd);  // the launcher has its copy
#endif
    return true;
}

// A launcher that couldn't start at all says why in words the system gives;
// some of those have a plain explanation.
QString GameLaunchManager::explainLauncherOutput(const QStringList &lines)
{
    for (const QString &line : lines) {
        // glibc refuses a program built for a newer x86-64 level (v2, v3:
        // AVX2 and others) than the processor has.
        if (line.contains(QStringLiteral("CPU ISA level is lower than required")))
            return QStringLiteral("This launcher was built for newer processors than this computer's, so it can't "
                                  "start here. Its author may offer a build for older processors; its Windows "
                                  "build through Wine may work too.");
    }
    return {};
}

bool GameLaunchManager::isRunning(const QString &projectId) const
{
    if (m_gameWatches.contains(projectId))
        return true;
    const QProcess *process = m_processes.value(projectId, nullptr);
    return process && process->state() != QProcess::NotRunning;
}
