#include "PlatformManager.h"

#include <QDir>
#include <QProcess>
#include <algorithm>
#include <QRegularExpression>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QDebug>
#include <QDirIterator>
#include <QVariantMap>

PlatformManager::PlatformManager(QObject *parent)
    : PlatformManager(QString(), parent)
{
}

PlatformManager::PlatformManager(const QString &dataDirectory, QObject *parent)
    : QObject(parent)
{
    // Nintendo, Sony, Microsoft; oldest first. The UI lists systems in
    // this order.
    m_platforms = {
        "GB", "GBC", "GBA", "DS", "3DS", "SNES", "N64", "GameCube", "Wii", "Wii U",
        "PS1", "PS2",
        "Xbox", "Xbox 360"
    };

    m_dataDirectory = dataDirectory.isEmpty()
        ? defaultDataDirectory()
        : QDir(dataDirectory).absolutePath();
}

// Where settings, the library database, covers and launchers live. Linux:
// Qt's application data folder (unchanged since 0.1.0). Windows: the local
// (not roaming) application data folder, %LOCALAPPDATA%\RecompStation,
// since installed launchers and covers are large and per machine.
QString PlatformManager::displayPath(const QString &path) const
{
#ifdef Q_OS_WIN
    return QDir::toNativeSeparators(path);
#else
    const QString home = QDir::homePath();
    if (path == home)
        return QStringLiteral("~");
    if (path.startsWith(home + QLatin1Char('/')))
        return QStringLiteral("~") + path.mid(home.size());
    return path;
#endif
}

void PlatformManager::pinToQuickAccess(const QString &directoryPath) const
{
#ifdef Q_OS_WIN
    const QFileInfo info(directoryPath);
    if (!info.isDir())
        return;
    // Explorer's own "Pin to Quick access" command, through the Shell
    // object; the path goes in as a single-quoted PowerShell string.
    QString path = QDir::toNativeSeparators(info.absoluteFilePath());
    path.replace(QLatin1Char('\''), QStringLiteral("''"));
    const QString script = QStringLiteral(
        "(New-Object -ComObject Shell.Application).Namespace('%1').Self.InvokeVerb('pintohome')").arg(path);
    if (!QProcess::startDetached(QStringLiteral("powershell.exe"),
                                 {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
                                  QStringLiteral("-WindowStyle"), QStringLiteral("Hidden"),
                                  QStringLiteral("-Command"), script}))
        qWarning() << "Could not pin the library folder to Quick access.";
#else
    Q_UNUSED(directoryPath);
#endif
}

QString PlatformManager::defaultDataDirectory()
{
#ifdef Q_OS_WIN
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation))
        .filePath(QStringLiteral("RecompStation"));
#else
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
#endif
}

bool PlatformManager::initialize()
{
    const QStringList defaultPlatforms = m_platforms;
    return initialize(defaultPlatforms);
}

bool PlatformManager::initialize(const QStringList &supportedPlatforms)
{
    m_platforms.clear();
    for (const QString &platform : supportedPlatforms) {
        const QString normalized = platform.trimmed();
        if (!normalized.isEmpty() && !m_platforms.contains(normalized))
            m_platforms.append(normalized);
    }
    if (m_dataDirectory.isEmpty())
        return false;

    if (!createDirectory(m_dataDirectory))
        return false;

    const QStringList directories = {
        "config",
        "launchers",
        "downloads/staging",
        "artwork",
        "database"
    };

    for (const QString &directory : directories) {
        if (!createDirectory(QDir(m_dataDirectory).filePath(directory)))
            return false;
    }

    m_settingsFilePath = QDir(m_dataDirectory).filePath(
        QStringLiteral("config/settings.ini"));

    // Migrate existing QSettings preferences into the application data directory
    // once. This preserves the library root and preferences from older versions.
    if (!QFileInfo::exists(m_settingsFilePath)) {
        QSettings legacySettings;
        QSettings migratedSettings(m_settingsFilePath, QSettings::IniFormat);
        for (const QString &key : legacySettings.allKeys())
            migratedSettings.setValue(key, legacySettings.value(key));
        migratedSettings.sync();
        if (migratedSettings.status() != QSettings::NoError) {
            qWarning() << "Could not migrate legacy settings to" << m_settingsFilePath;
            return false;
        }
        // Clear the old location after a successful migration. This prevents a
        // deleted settings.ini from being silently recreated from stale settings.
        legacySettings.clear();
        legacySettings.sync();
    }

    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    m_libraryDirectory = QDir::cleanPath(settings.value(
        QStringLiteral("library/root")).toString());
    if (!m_libraryDirectory.isEmpty()) {
        const QFileInfo rootInfo(m_libraryDirectory);
        if (!rootInfo.exists() || !rootInfo.isDir() || !rootInfo.isReadable())
            m_libraryDirectory.clear();
        else
            m_libraryDirectory = rootInfo.absoluteFilePath();
    }

    for (const QString &platform : m_platforms) {
        const QString launcherPath =
            QDir(m_dataDirectory).filePath("launchers/" + platform);

        if ((!m_libraryDirectory.isEmpty()
             && !createDirectory(QDir(m_libraryDirectory).filePath(platform)))
            || !createDirectory(launcherPath))
            return false;
    }

    return true;
}

QString PlatformManager::dataDirectory() const
{
    return m_dataDirectory;
}

QString PlatformManager::settingsFilePath() const
{
    return m_settingsFilePath;
}

QString PlatformManager::libraryDirectory() const
{
    return m_libraryDirectory;
}

bool PlatformManager::libraryConfigured() const
{
    return !m_libraryDirectory.isEmpty();
}

QString PlatformManager::stagingDirectory() const
{
    if (m_dataDirectory.isEmpty())
        return {};

    return QDir(m_dataDirectory).filePath("downloads/staging");
}

QStringList PlatformManager::platforms() const
{
    return m_platforms;
}

bool PlatformManager::setLibraryDirectory(const QUrl &directoryUrl)
{
    if (!directoryUrl.isLocalFile())
        return false;

    const QFileInfo selectedInfo(QDir::cleanPath(directoryUrl.toLocalFile()));
    if (!selectedInfo.exists() || !selectedInfo.isDir() || !selectedInfo.isReadable())
        return false;

    const QString selectedPath = selectedInfo.absoluteFilePath();
    for (const QString &platform : m_platforms) {
        if (!createDirectory(QDir(selectedPath).filePath(platform)))
            return false;
    }

    QSettings settings(m_settingsFilePath, QSettings::IniFormat);
    settings.setValue(QStringLiteral("library/root"), selectedPath);
    settings.sync();
    if (settings.status() != QSettings::NoError)
        return false;

    m_libraryDirectory = selectedPath;
    emit libraryDirectoryChanged();
    return true;
}

bool PlatformManager::setLibraryDirectoryPath(const QString &directoryPath)
{
    if (directoryPath.trimmed().isEmpty())
        return false;

    return setLibraryDirectory(QUrl::fromLocalFile(directoryPath));
}

QString PlatformManager::homeDirectory() const
{
    return QDir::homePath();
}

QVariantMap PlatformManager::suggestedLibraryLocation() const
{
    const QDir home(QDir::homePath());
    const QString games = home.filePath(QStringLiteral("Games"));
    const QString path = QFileInfo(games).isDir()
        ? QDir(games).filePath(QStringLiteral("RecompStation"))
        : home.filePath(QStringLiteral("RecompStation"));
    QString existing = path;
    while (!QFileInfo::exists(existing) && existing != QDir::rootPath())
        existing = QFileInfo(existing).absolutePath();
    return QVariantMap{
        {QStringLiteral("path"), path},
        {QStringLiteral("exists"), QFileInfo(path).isDir()},
        {QStringLiteral("freeBytes"), QStorageInfo(existing).bytesAvailable()},
    };
}

bool PlatformManager::useLibraryLocation(const QString &directoryPath)
{
    const QString path = QDir::cleanPath(directoryPath.trimmed());
    if (path.isEmpty() || !QDir().mkpath(path))
        return false;
    return setLibraryDirectoryPath(path);
}

QString PlatformManager::parentDirectory(const QString &directoryPath) const
{
    const QFileInfo info(directoryPath);
    if (!info.exists() || !info.isDir())
        return {};

    QDir parent(info.absoluteFilePath());
    if (!parent.cdUp())
        return info.absoluteFilePath();

    return parent.absolutePath();
}

QVariantList PlatformManager::libraryDirectories(const QString &directoryPath) const
{
    QVariantList result;
    const QFileInfo directoryInfo(directoryPath);
    if (!directoryInfo.exists() || !directoryInfo.isDir() || !directoryInfo.isReadable())
        return result;

    const QDir directory(directoryInfo.absoluteFilePath());
    // Hidden (dot) folders are settings and caches, not where games are kept.
    const QFileInfoList entries = directory.entryInfoList(
        QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable,
        QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);

    for (const QFileInfo &entry : entries) {
        if (!entry.isDir() || !entry.isReadable()
                || entry.fileName().startsWith(QLatin1Char('.')))
            continue;

        QVariantMap item;
        item.insert(QStringLiteral("name"), entry.fileName());
        item.insert(QStringLiteral("path"), entry.absoluteFilePath());
        result.append(item);
    }

    return result;
}

// Places for the folder browser: the usual user folders that exist, the
// library folder, and mounted drives (removable media and other disks).
QVariantList PlatformManager::browserPlaces() const
{
    QVariantList places;
    QStringList seen;
    const auto add = [&places, &seen](const QString &name, const QString &path, const QString &kind) {
        const QFileInfo info(path);
        const QString absolute = info.absoluteFilePath();
        if (path.isEmpty() || !info.isDir() || !info.isReadable() || seen.contains(absolute))
            return;
        seen.append(absolute);
        places.append(QVariantMap{{QStringLiteral("name"), name},
                                  {QStringLiteral("path"), absolute},
                                  {QStringLiteral("kind"), kind}});
    };
    add(QStringLiteral("Home"), QDir::homePath(), QStringLiteral("home"));
    add(QStringLiteral("Downloads"),
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation), QStringLiteral("downloads"));
    add(QStringLiteral("Documents"),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation), QStringLiteral("documents"));
    add(QStringLiteral("RecompStation library"), m_libraryDirectory, QStringLiteral("library"));

    // Mounted drives: anything under the usual mount roots.
    static const QStringList mountRoots{QStringLiteral("/run/media/"), QStringLiteral("/media/"),
                                        QStringLiteral("/mnt/")};
    for (const QStorageInfo &volume : QStorageInfo::mountedVolumes()) {
        if (!volume.isValid() || !volume.isReady())
            continue;
        const QString root = volume.rootPath();
#ifdef Q_OS_WIN
        // Windows: every drive letter ("C:/", "D:/").
        const bool underMountRoot = root.size() == 3 && root.at(1) == QLatin1Char(':');
#else
        const bool underMountRoot = std::any_of(mountRoots.cbegin(), mountRoots.cend(),
            [&root](const QString &prefix) { return root.startsWith(prefix); });
#endif
        if (!underMountRoot)
            continue;
        const QString name = volume.displayName().isEmpty() || volume.displayName() == root
            ? QFileInfo(root).fileName() : volume.displayName();
#ifdef Q_OS_WIN
        add(name.isEmpty() || name == root ? root.left(2) : QStringLiteral("%1 (%2)").arg(name, root.left(2)),
            root, QStringLiteral("drive"));
#else
        add(name.isEmpty() ? root : name, root, QStringLiteral("drive"));
#endif
    }
    return places;
}

bool PlatformManager::createLibraryFolder(
    const QString &parentPath,
    const QString &folderName)
{
    const QString name = folderName.trimmed();
    if (name.isEmpty() || name == QStringLiteral(".")
        || name == QStringLiteral("..")
        || name.contains(QLatin1Char('/'))
        || name.contains(QLatin1Char('\\'))
        || name.contains(QChar::Null))
        return false;

    const QFileInfo parentInfo(parentPath);
    if (!parentInfo.exists() || !parentInfo.isDir() || !parentInfo.isWritable())
        return false;

    QDir parent(parentInfo.absoluteFilePath());
    if (parent.exists(name))
        return false;

    return parent.mkdir(name);
}

QString PlatformManager::platformDirectory(const QString &platform) const
{
    if (!m_platforms.contains(platform) || m_libraryDirectory.isEmpty())
        return {};

    return QDir(m_libraryDirectory).filePath(platform);
}

QString PlatformManager::launcherDirectory(const QString &projectId) const
{
    if (m_dataDirectory.isEmpty() || !isValidProjectId(projectId))
        return {};

    return QDir(m_dataDirectory).filePath("launchers/" + projectId);
}

bool PlatformManager::createLauncherDirectory(const QString &projectId)
{
    const QString path = launcherDirectory(projectId);
    if (path.isEmpty())
        return false;

    return createDirectory(path);
}

bool PlatformManager::createDirectory(const QString &path)
{
    QDir directory;
    return directory.mkpath(path);
}

bool PlatformManager::isValidProjectId(const QString &projectId)
{
    static const QRegularExpression projectIdPattern(
        QStringLiteral("^[a-z0-9][a-z0-9-]*$")
    );

    return projectIdPattern.match(projectId).hasMatch();
}

bool PlatformManager::pathExists(const QString &path) const
{
    return !path.isEmpty() && QFileInfo::exists(path);
}
