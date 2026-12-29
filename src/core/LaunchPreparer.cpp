#include "LaunchPreparer.h"

#include "BiosLocator.h"
#include "DiscSets.h"

#include <filesystem>

#include "Logging.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QHash>
#include <QMutex>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSysInfo>

namespace {
QString homeDirectory(const LaunchPreparer::Options &options)
{
    return options.homeDirectory.isEmpty() ? QDir::homePath() : options.homeDirectory;
}

QString dataHome(const LaunchPreparer::Options &options)
{
    if (!options.dataHome.isEmpty())
        return options.dataHome;
    const QString xdg = qEnvironmentVariable("XDG_DATA_HOME");
    if (!xdg.isEmpty() && QDir::isAbsolutePath(xdg))
        return xdg;
    return QDir(homeDirectory(options)).filePath(QStringLiteral(".local/share"));
}

// $XDG_CONFIG_HOME or ~/.config.
QString configHome(const LaunchPreparer::Options &options)
{
    if (!options.configHome.isEmpty())
        return options.configHome;
    const QString xdg = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (options.homeDirectory.isEmpty() && !xdg.isEmpty() && QDir::isAbsolutePath(xdg))
        return xdg;
    return QDir(homeDirectory(options)).filePath(QStringLiteral(".config"));
}

bool onWindows(const LaunchPreparer::Options &options)
{
    if (!options.system.isEmpty())
        return options.system == QStringLiteral("windows");
    return QSysInfo::kernelType() == QStringLiteral("winnt");
}

// %LOCALAPPDATA%, where Windows launchers keep their settings and saves.
QString localAppData(const LaunchPreparer::Options &options)
{
    if (!options.localAppData.isEmpty())
        return options.localAppData;
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
}

QString shortPath(const QString &path, const LaunchPreparer::Options &options)
{
    // Windows: the full path with backslashes, as File Explorer shows it.
    if (onWindows(options))
        return QDir::toNativeSeparators(path);
    const QString home = homeDirectory(options);
    if (path == home)
        return QStringLiteral("~");
    if (path.startsWith(home + QLatin1Char('/')))
        return QStringLiteral("~") + path.mid(home.size());
    return path;
}

QVariantMap step(const QString &title, const QString &detail = {}, bool warning = false)
{
    return QVariantMap{{QStringLiteral("title"), title}, {QStringLiteral("detail"), detail},
                       {QStringLiteral("warning"), warning}};
}

bool folderHasArchive(const QString &folder)
{
    return !QDir(folder).entryList({QStringLiteral("*.o2r")}, QDir::Files).isEmpty();
}

bool writeFileOnce(const QString &path, const QByteArray &data, QString *error)
{
    if (QFileInfo::exists(path)) {
        *error = QStringLiteral("A file is already there.");
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        *error = file.errorString();
        return false;
    }
    if (file.write(data) != data.size() || !file.commit()) {
        *error = file.errorString();
        return false;
    }
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                    | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    return true;
}

// Copies a file or folder without following links, and without replacing
// anything at the destination. Returns how many files were copied.
int copyWithoutReplacing(const QString &source, const QString &destination)
{
    const QFileInfo info(source);
    if (info.isSymLink())
        return 0;
    if (info.isFile()) {
        if (QFileInfo::exists(destination))
            return 0;
        return QFile::copy(source, destination) ? 1 : 0;
    }
    if (!info.isDir() || !QDir().mkpath(destination))
        return 0;
    int copied = 0;
    const QFileInfoList entries = QDir(source).entryInfoList(
        QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    for (const QFileInfo &entry : entries)
        copied += copyWithoutReplacing(entry.filePath(), QDir(destination).filePath(entry.fileName()));
    return copied;
}

// Fills {dataFolder}, {romPath}, {gamePath} and {gameFolder} in recipe strings.
QString fillIn(QString text, const QHash<QString, QString> &values)
{
    for (auto it = values.cbegin(); it != values.cend(); ++it)
        text.replace(QLatin1Char('{') + it.key() + QLatin1Char('}'), it.value());
    return text;
}

QStringList filledArguments(const QVariantMap &recipe, const QHash<QString, QString> &values)
{
    QStringList arguments;
    for (const QVariant &argument : recipe.value(QStringLiteral("arguments")).toList())
        arguments << fillIn(argument.toString(), values);
    return arguments;
}

// A path as the launcher will read it: backslashes on Windows, and Wine's
// Z: drive (the whole Linux file system) for a launcher running through Wine.
// A recipe's "handOverSha1": whether this game file is one of the versions
// the launcher takes as it is. Read once per file (32 MB for a GBA ROM),
// then remembered while the file stays the same.
bool handsOverThisVersion(const QVariantMap &recipe, const QString &gamePath)
{
    const QStringList accepted = recipe.value(QStringLiteral("handOverSha1")).toStringList();
    if (accepted.isEmpty())
        return true;
    struct Read { qint64 size; QDateTime modified; QString sha1; };
    static QHash<QString, Read> reads;
    static QMutex mutex;
    const QFileInfo info(gamePath);
    if (!info.isFile() || info.size() > 512LL * 1024 * 1024)
        return false;
    QMutexLocker lock(&mutex);
    auto found = reads.constFind(info.absoluteFilePath());
    if (found == reads.constEnd() || found->size != info.size() || found->modified != info.lastModified()) {
        QFile file(info.absoluteFilePath());
        QCryptographicHash hash(QCryptographicHash::Sha1);
        if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file))
            return false;
        found = reads.insert(info.absoluteFilePath(),
                             Read{info.size(), info.lastModified(), QString::fromLatin1(hash.result().toHex())});
    }
    return accepted.contains(found->sha1);
}

QString launcherPath(const QString &path, const LaunchPreparer::Options &options)
{
    if (options.winePaths)
        return QStringLiteral("Z:") + QString(path).replace(QLatin1Char('/'), QLatin1Char('\\'));
    return onWindows(options) ? QDir::toNativeSeparators(path) : path;
}

// %APPDATA%, where SDL keeps a Windows program's settings (SDL_GetPrefPath).
QString roamingAppData(const LaunchPreparer::Options &options)
{
    if (!options.appData.isEmpty())
        return options.appData;
    const QString value = qEnvironmentVariable("APPDATA");
    if (!value.isEmpty())
        return QDir::fromNativeSeparators(value);
    return QDir(homeDirectory(options)).filePath(QStringLiteral("AppData/Roaming"));
}

QString launcherFolderOf(const QString &installDirectory, const LaunchPreparer::Options &options)
{
    return options.executablePath.isEmpty() ? installDirectory
                                            : QFileInfo(options.executablePath).absolutePath();
}

// The folder a "selectfile" entry's file is in, the way the launcher finds it.
QString selectFileFolder(const QVariantMap &entry, const QString &installDirectory,
                         const LaunchPreparer::Options &options)
{
    const QString launcherFolder = launcherFolderOf(installDirectory, options);
    const QString variable = entry.value(QStringLiteral("folderVariable")).toString();
    if (!variable.isEmpty() && !options.winePaths) {
        const QString value = qEnvironmentVariable(variable.toUtf8().constData());
        if (!value.isEmpty() && QDir::isAbsolutePath(value))
            return QDir::fromNativeSeparators(value);
    }
    if (entry.value(QStringLiteral("folder")).toString() == QStringLiteral("launcher"))
        return launcherFolder;
    // Portable copies keep it beside the program (in a subfolder, or right
    // there). Most launchers look for the marker beside their own program,
    // which for an AppImage is inside its mount, so there it is looked for
    // only when the launcher checks beside the AppImage file itself.
    const QString marker = entry.value(QStringLiteral("portableMarker")).toString();
    const bool appImage = options.executablePath.endsWith(QStringLiteral(".AppImage"), Qt::CaseInsensitive);
    if (!marker.isEmpty() && !launcherFolder.isEmpty()
        && (!appImage || entry.value(QStringLiteral("markerBesideAppImage")).toBool())
        && QFileInfo(QDir(launcherFolder).filePath(marker)).isFile()) {
        const QString subfolder = entry.value(QStringLiteral("portableSubfolder")).toString();
        return subfolder.isEmpty() ? launcherFolder : QDir(launcherFolder).filePath(subfolder);
    }
    const QString app = entry.value(QStringLiteral("appName")).toString();
    // SDL_GetPrefPath: <data home>/<app> on Linux (the organization is left
    // out there), %APPDATA%\<organization>\<app> on Windows. Some launchers
    // use ~/.config on Linux, or %LOCALAPPDATA% or their own folder on Windows.
    if (onWindows(options)) {
        const QString base = entry.value(QStringLiteral("windowsBase")).toString();
        if (base == QStringLiteral("launcher"))
            return launcherFolder;
        const QString organization = entry.value(QStringLiteral("appOrg")).toString();
        return QDir(base == QStringLiteral("local") ? localAppData(options) : roamingAppData(options))
            .filePath(organization.isEmpty() ? app : organization + QLatin1Char('/') + app);
    }
    // SDL leaves the organization out on Linux; a launcher with its own
    // folders may keep it (Wario Land 4: ~/.local/share/biorhythmicstudios/
    // warioland4): "linuxUsesOrg".
    const QString organization = entry.value(QStringLiteral("appOrg")).toString();
    const QString linuxApp = entry.value(QStringLiteral("linuxUsesOrg")).toBool() && !organization.isEmpty()
        ? organization + QLatin1Char('/') + app
        : app;
    if (entry.value(QStringLiteral("linuxBase")).toString() == QStringLiteral("config"))
        return QDir(configHome(options)).filePath(linuxApp);
    return QDir(dataHome(options)).filePath(linuxApp);
}

// std::quoted's way of writing a value: in double quotes, with " and \ escaped.
QString quoted(const QString &value)
{
    QString text = value;
    text.replace(QLatin1Char('\\'), QStringLiteral("\\\\")).replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return QLatin1Char('"') + text + QLatin1Char('"');
}

// A top-level `key = value` line of a TOML file (before its first [table]):
// the line's number, or -1.
int tomlKeyLine(const QStringList &lines, const QString &key)
{
    static const QRegularExpression assignment(QStringLiteral(R"(^\s*([A-Za-z0-9_-]+)\s*=)"));
    for (int i = 0; i < lines.size(); ++i) {
        const QString trimmed = lines.at(i).trimmed();
        if (trimmed.startsWith(QLatin1Char('[')))
            return -1;
        const QRegularExpressionMatch match = assignment.match(lines.at(i));
        if (match.hasMatch() && match.captured(1) == key)
            return i;
    }
    return -1;
}

// Whether a launcher's TOML settings file already has the key: a tomlkey
// is only ever changed, never added (RecompStation doesn't write a setting
// the launcher hasn't).
bool tomlFileHasKey(const QString &path, const QString &key)
{
    QFile file(path);
    if (file.size() > 1024 * 1024 || !file.open(QIODevice::ReadOnly))
        return false;
    return tomlKeyLine(QString::fromUtf8(file.readAll()).split(QLatin1Char('\n')), key) >= 0;
}

// Puts the game file in one of the launcher's own files, in its format:
// whole (the file is the path), firstline (the path and a line break),
// listline (one path per line, added when missing), quotedkey (a
// `key "value"` line replaced, other lines kept), keyvalue (a `key=value`
// line with \\, \n and \r escaped, replaced, other lines kept), inikey (a
// `key=value` line as it is, in [section] when one is given, other lines
// kept), jsonkey (a "key" of a JSON object, or of its "section" object, other keys kept) or
// jsonlist (the path put first in a top-level list of recent paths) or
// tomlkey (a top-level `key = "value"` line of a TOML file replaced, only
// when it is there).
// False when it can't be written; *changed says whether the file changed.
bool writeSelectFile(const QString &path, const QString &format, const QString &key,
                     const QString &section, const QString &value, bool *changed)
{
    QString existing;
    {
        QFile file(path);
        if (file.exists()) {
            if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024)
                return false;
            existing = QString::fromUtf8(file.readAll());
            // A byte-order mark (Windows tools write one) isn't part of the text.
            if (existing.startsWith(QChar(0xFEFF)))
                existing.remove(0, 1);
        }
    }
    QString text;
    if (format == QStringLiteral("whole")) {
        text = value;
    } else if (format == QStringLiteral("jsonkey")) {
        // A file that isn't a plain JSON object (comments, say) is left alone.
        QJsonObject object;
        if (!existing.trimmed().isEmpty()) {
            QJsonParseError error;
            const QJsonDocument document = QJsonDocument::fromJson(existing.toUtf8(), &error);
            if (error.error != QJsonParseError::NoError || !document.isObject())
                return false;
            object = document.object();
        }
        // With a section, the key is in that object (made when missing),
        // the object's other keys kept.
        QJsonObject target = section.isEmpty() ? object : object.value(section).toObject();
        if (!section.isEmpty() && object.contains(section) && !object.value(section).isObject())
            return false;
        if (target.value(key).toString() == value && target.value(key).isString()) {
            *changed = false;
            return true;
        }
        target.insert(key, value);
        if (section.isEmpty())
            object = target;
        else
            object.insert(section, target);
        text = QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Indented));
    } else if (format == QStringLiteral("jsonlist")) {
        // A top-level list of paths, most recent first ("recent_roms"): the
        // game goes first; entries for it, as a path or as {"path": …},
        // are taken out; the rest stay. Not a plain JSON object, or the key
        // isn't a list: left alone.
        QJsonObject object;
        if (!existing.trimmed().isEmpty()) {
            QJsonParseError error;
            const QJsonDocument document = QJsonDocument::fromJson(existing.toUtf8(), &error);
            if (error.error != QJsonParseError::NoError || !document.isObject())
                return false;
            object = document.object();
        }
        const QJsonValue current = object.value(key);
        if (!current.isUndefined() && !current.isArray())
            return false;
        const QJsonArray list = current.toArray();
        if (!list.isEmpty() && (list.first().toString() == value
                                || list.first().toObject().value(QStringLiteral("path")).toString() == value)) {
            *changed = false;
            return true;
        }
        QJsonArray updated{value};
        for (const QJsonValue &entry : list) {
            if (entry.toString() != value && entry.toObject().value(QStringLiteral("path")).toString() != value)
                updated.append(entry);
        }
        object.insert(key, updated);
        text = QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Indented));
    } else if (format == QStringLiteral("inikey")) {
        QStringList lines = existing.split(QLatin1Char('\n'));
        if (!lines.isEmpty() && lines.last().isEmpty())
            lines.removeLast();
        const QString entry = key + QLatin1Char('=') + value;
        // Where the section's lines are: [first, end). Without a section,
        // the lines before the first section.
        int first = 0, end = lines.size();
        bool found = section.isEmpty();
        for (int i = 0; i < lines.size(); ++i) {
            const QString trimmed = lines.at(i).trimmed();
            if (!trimmed.startsWith(QLatin1Char('[')) || !trimmed.endsWith(QLatin1Char(']')))
                continue;
            if (found) {
                if (i >= first) {
                    end = i;
                    break;
                }
            } else if (trimmed.mid(1, trimmed.size() - 2).trimmed() == section) {
                found = true;
                first = i + 1;
            }
        }
        if (!found) {
            if (!lines.isEmpty() && !lines.last().trimmed().isEmpty())
                lines.append(QString());
            lines.append(QLatin1Char('[') + section + QLatin1Char(']'));
            lines.append(entry);
        } else {
            int placed = -1;
            for (int i = end - 1; i >= first; --i) {
                const QString line = lines.at(i);
                if (line.contains(QLatin1Char('=')) && line.section(QLatin1Char('='), 0, 0).trimmed() == key) {
                    if (placed >= 0)
                        lines.removeAt(placed);
                    lines[i] = entry;
                    placed = i;
                }
            }
            if (placed < 0) {
                // After the section's last line that isn't blank.
                int at = end;
                while (at > first && lines.at(at - 1).trimmed().isEmpty())
                    --at;
                lines.insert(at, entry);
            }
        }
        text = lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
    } else if (format == QStringLiteral("tomlkey")) {
        QStringList lines = existing.split(QLatin1Char('\n'));
        const int at = tomlKeyLine(lines, key);
        if (at < 0)
            return false;
        // A TOML basic string: backslashes, quotes and control characters escaped.
        QString escaped;
        for (const QChar character : value) {
            if (character == QLatin1Char('\\') || character == QLatin1Char('"'))
                escaped += QLatin1Char('\\') + QString(character);
            else if (character.unicode() < 0x20 || character.unicode() == 0x7f)
                escaped += QStringLiteral("\\u%1").arg(int(character.unicode()), 4, 16, QLatin1Char('0'));
            else
                escaped += character;
        }
        lines[at] = key + QStringLiteral(" = \"") + escaped + QLatin1Char('"');
        text = lines.join(QLatin1Char('\n'));
    } else if (format == QStringLiteral("firstline")) {
        text = value + QLatin1Char('\n');
    } else {
        QStringList lines = existing.split(QLatin1Char('\n'));
        if (!lines.isEmpty() && lines.last().isEmpty())
            lines.removeLast();
        if (format == QStringLiteral("listline")) {
            bool listed = false;
            for (const QString &line : std::as_const(lines)) {
                QString trimmed = line;
                while (trimmed.endsWith(QLatin1Char('\r')) || trimmed.endsWith(QLatin1Char(' ')))
                    trimmed.chop(1);
                listed = listed || trimmed == value;
            }
            if (!listed)
                lines.append(value);
        } else { // quotedkey, keyvalue
            const bool keyValue = format == QStringLiteral("keyvalue");
            QString escaped = value;
            escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"))
                .replace(QLatin1Char('\n'), QStringLiteral("\\n")).replace(QLatin1Char('\r'), QStringLiteral("\\r"));
            const QString entry = keyValue ? key + QLatin1Char('=') + escaped : key + QLatin1Char(' ') + quoted(value);
            bool placed = false;
            QStringList kept;
            for (const QString &line : std::as_const(lines)) {
                const QString first = keyValue ? line.section(QLatin1Char('='), 0, 0)
                                               : line.trimmed().section(QLatin1Char(' '), 0, 0);
                if (first == key) {
                    if (!placed)
                        kept.append(entry);
                    placed = true;
                } else {
                    kept.append(line);
                }
            }
            if (!placed)
                kept.append(entry);
            lines = kept;
        }
        text = lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
    }
    *changed = text != existing;
    if (!*changed)
        return true;
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(text.toUtf8());
    return file.commit();
}

// Whether two files hold the same game: the same file (a hard link), or
// the same size with the same first and last megabyte. Disc images of one
// system all have one size, so size alone can't tell them apart.
// The file a launcher leaves once it has set the game up from the
// player's copy ("setUpFile"); empty when the recipe has none.
QString setUpFileOf(const QVariantMap &recipe, const QString &installDirectory,
                    const LaunchPreparer::Options &options)
{
    const QVariantMap entry = recipe.value(QStringLiteral("setUpFile")).toMap();
    if (entry.isEmpty())
        return {};
    return QDir(selectFileFolder(entry, installDirectory, options)).filePath(entry.value(QStringLiteral("file")).toString());
}

bool sameGameFile(const QString &first, const QString &second)
{
    if (QFileInfo(first).size() != QFileInfo(second).size())
        return false;
    std::error_code error;
    if (std::filesystem::equivalent(std::filesystem::path(first.toStdU16String()),
                                    std::filesystem::path(second.toStdU16String()), error))
        return true;
    QFile a(first), b(second);
    if (!a.open(QIODevice::ReadOnly) || !b.open(QIODevice::ReadOnly))
        return false;
    constexpr qint64 chunk = 1024 * 1024;
    if (a.read(chunk) != b.read(chunk))
        return false;
    const qint64 tail = qMax<qint64>(0, a.size() - chunk);
    return a.seek(tail) && b.seek(tail) && a.read(chunk) == b.read(chunk);
}

// Puts the game file at target: a hard link where the file system allows
// one (no second copy of a disc image), else a copy; always a copy when
// copyOnly is set (a launcher that rewrites the file it is given must never
// reach the library's file through a link). The same game already there is
// left as it is; a different file under that name is replaced, nothing else
// is touched.
using DiscSets::cueTrackFiles;

// Notes a copy of the player's game placed in the launcher's own folder,
// in .recompstation-placed, so uninstalling removes it (the game in the
// library stays). Places outside that folder aren't noted.
void notePlacedCopy(const QString &installDirectory, const QString &target)
{
    if (installDirectory.isEmpty())
        return;
    const QString relative = QDir(installDirectory).relativeFilePath(QFileInfo(target).absoluteFilePath());
    if (relative.isEmpty() || relative.startsWith(QStringLiteral("..")) || QDir::isAbsolutePath(relative))
        return;
    const QString listPath = QDir(installDirectory).filePath(QStringLiteral(".recompstation-placed"));
    QFile list(listPath);
    if (list.size() > 1024 * 1024)
        return;
    if (list.open(QIODevice::ReadOnly)) {
        for (const QByteArray &line : list.readAll().split('\n')) {
            if (QString::fromUtf8(line.trimmed()) == relative)
                return;
        }
        list.close();
    }
    if (list.open(QIODevice::Append))
        list.write(relative.toUtf8() + '\n');
}

bool placeGameFile(const QString &source, const QString &target, QString *detail, bool copyOnly = false)
{
    const QFileInfo existing(target);
    if (existing.isSymLink() || existing.isDir()) {
        *detail = QStringLiteral("Something else is already there");
        return false;
    }
    if (existing.isFile() && sameGameFile(source, target)) {
        std::error_code linked;
        const bool isLink = std::filesystem::equivalent(std::filesystem::path(source.toStdU16String()),
                                                        std::filesystem::path(target.toStdU16String()), linked);
        if (!copyOnly || !isLink)
            return true;
        // A link left by an earlier version: replaced by a copy below.
    }
    if (!QDir().mkpath(existing.absolutePath())) {
        *detail = QStringLiteral("Its folder can't be created");
        return false;
    }
    const QString partial = target + QStringLiteral(".part");
    QFile::remove(partial);
    std::error_code error;
    if (copyOnly)
        error = std::make_error_code(std::errc::operation_not_supported);
    else
        std::filesystem::create_hard_link(std::filesystem::path(source.toStdU16String()),
                                          std::filesystem::path(partial.toStdU16String()), error);
    if (error && !QFile::copy(source, partial)) {
        QFile::remove(partial);
        *detail = QStringLiteral("There may not be enough free space");
        return false;
    }
    if (existing.isFile() && !QFile::remove(target)) {
        QFile::remove(partial);
        *detail = QStringLiteral("The file already there can't be replaced");
        return false;
    }
    if (!QFile::rename(partial, target)) {
        QFile::remove(partial);
        *detail = QStringLiteral("It can't be written there");
        return false;
    }
    return true;
}

// The launcher's own checksum: XXH3-64 (N64Recomp launchers) or, for ports
// that publish only a SHA-1 of the ROM, that.
bool romMatches(const N64RomInfo &info, const QVariantMap &recipe)
{
    const QString xxh3 = recipe.value(QStringLiteral("romXxh3")).toString();
    if (!xxh3.isEmpty())
        return info.xxh3Hex() == xxh3;
    const QString sha1 = recipe.value(QStringLiteral("romSha1")).toString();
    return !sha1.isEmpty() && info.sha1 == sha1;
}

bool usesRomChecksum(const QString &method)
{
    return method == QStringLiteral("n64recomp") || method == QStringLiteral("romfolder");
}

QString gameName(const QVariantMap &project)
{
    const QVariantList titles = project.value(QStringLiteral("gameTitles")).toList();
    return titles.isEmpty() ? project.value(QStringLiteral("name")).toString()
                            : titles.first().toString();
}
}

QString LaunchPreparer::dataFolder(const QVariantMap &recipe,
                                   const QString &installDirectory,
                                   const Options &options)
{
    const QString method = recipe.value(QStringLiteral("method")).toString();
    const QString folder = recipe.value(QStringLiteral("dataFolder")).toString();
    if (method == QStringLiteral("n64recomp")) {
        // A launcher in portable mode keeps everything next to its executable
        // (it checks its working directory: the folder it starts in).
        if (!installDirectory.isEmpty()
            && QFileInfo::exists(QDir(installDirectory).filePath(QStringLiteral("portable.txt"))))
            return installDirectory;
        // Windows: %LOCALAPPDATA%\<program id>; Linux: ~/.config/<program id>.
        if (onWindows(options))
            return QDir(localAppData(options)).filePath(folder);
        return QDir(homeDirectory(options)).filePath(QStringLiteral(".config/") + folder);
    }
    if (method == QStringLiteral("romfolder")) {
        if (recipe.value(QStringLiteral("installFolder")).toBool())
            return installDirectory;
        return QDir(onWindows(options) ? localAppData(options) : dataHome(options)).filePath(folder);
    }
    if (method == QStringLiteral("harbourmasters")) {
        // On Windows, HarbourMasters launchers keep everything in the folder
        // they start from (their own); SHIP_HOME is read only on Linux.
        if (onWindows(options))
            return installDirectory;
        const QString shipHome = qEnvironmentVariable("SHIP_HOME");
        if (!shipHome.isEmpty() && QDir::isAbsolutePath(shipHome))
            return shipHome;
        return QDir(dataHome(options)).filePath(folder);
    }
    return {};
}

QString LaunchPreparer::savesFolder(const QVariantMap &recipe,
                                    const QString &installDirectory,
                                    const Options &options)
{
    const QString folder = dataFolder(recipe, installDirectory, options);
    if (folder.isEmpty())
        return {};
    const QString method = recipe.value(QStringLiteral("method")).toString();
    if (method == QStringLiteral("n64recomp"))
        return QDir(folder).filePath(QStringLiteral("saves"));
    if (method == QStringLiteral("romfolder"))
        return QDir(folder).filePath(recipe.value(QStringLiteral("savesSubfolder"), QStringLiteral("saves")).toString());
    return folder;
}

bool LaunchPreparer::isInspected(const QString &path) const
{
    const QFileInfo info(path);
    auto it = m_cache.constFind(path);
    return it != m_cache.constEnd() && it->size == info.size() && it->modified == info.lastModified();
}

QStringList LaunchPreparer::takePendingReads()
{
    QStringList pending;
    pending.swap(m_pendingReads);
    return pending;
}

void LaunchPreparer::storeInspection(const QString &path, const N64RomInfo &info)
{
    const QFileInfo file(path);
    CacheEntry entry;
    entry.size = file.size();
    entry.modified = file.lastModified();
    entry.info = info;
    if (m_cache.size() > 64)
        m_cache.clear();
    m_cache.insert(path, entry);
}

N64RomInfo LaunchPreparer::inspect(const QString &path)
{
    const QFileInfo info(path);
    auto it = m_cache.constFind(path);
    if (it != m_cache.constEnd() && it->size == info.size() && it->modified == info.lastModified())
        return it->info;

    CacheEntry entry;
    entry.size = info.size();
    entry.modified = info.lastModified();
    entry.info = RomInspector::inspectN64File(path);
    if (m_cache.size() > 64)
        m_cache.clear();
    m_cache.insert(path, entry);
    return entry.info;
}

QVariantMap LaunchPreparer::readiness(const QVariantMap &project,
                                      const QString &gamePath,
                                      const QString &installDirectory,
                                      const Options &options)
{
    const QVariantMap recipe = project.value(QStringLiteral("launch")).toMap();
    const QString method = recipe.value(QStringLiteral("method"), QStringLiteral("manual")).toString();
    const QString name = project.value(QStringLiteral("name")).toString();
    const QString romVersion = recipe.value(QStringLiteral("romVersion")).toString();
    const bool hasGame = !gamePath.isEmpty() && QFileInfo(gamePath).isFile();

    QVariantMap result{
        {QStringLiteral("method"), method},
        {QStringLiteral("gameFile"), hasGame ? gamePath : QString()},
        {QStringLiteral("dataFolder"), dataFolder(recipe, installDirectory, options)},
        {QStringLiteral("savesFolder"), savesFolder(recipe, installDirectory, options)}
    };
    auto set = [&result](const QString &state, const QString &tone,
                         const QString &title, const QString &detail) {
        result.insert(QStringLiteral("state"), state);
        result.insert(QStringLiteral("tone"), tone);
        result.insert(QStringLiteral("title"), title);
        result.insert(QStringLiteral("detail"), detail);
        return result;
    };
    const auto noGame = [&]() {
        return set(QStringLiteral("no_game"), QStringLiteral("warn"),
                   QStringLiteral("Add your copy of %1").arg(gameName(project)),
                   QStringLiteral("RecompStation doesn't supply games. Add the file from your own copy."));
    };

    if (method == QStringLiteral("manual")) {
        if (!hasGame)
            return noGame();
        // A project's own note says what its launcher asks for (Unleashed
        // Recompiled: the game and its title update).
        const QString note = recipe.value(QStringLiteral("firstStartNote")).toString();
        return set(QStringLiteral("manual"), QStringLiteral("info"),
                   note.isEmpty() ? QStringLiteral("Pick the file once in the launcher")
                                  : QStringLiteral("Pick your files once in the launcher"),
                   (note.isEmpty() ? QStringLiteral("%1 asks for your game file the first time it starts.").arg(name)
                                   : note)
                       + QStringLiteral(" Show file opens its folder."));
    }
    if (!options.prepareFiles) {
        return set(QStringLiteral("disabled"), QStringLiteral("info"),
                   QStringLiteral("The launcher asks for the file itself"),
                   QStringLiteral("Preparing games for launchers is off in Settings › Library."));
    }

    const QString folder = result.value(QStringLiteral("dataFolder")).toString();
    const QString romName = recipe.value(QStringLiteral("romName")).toString();

    if (method == QStringLiteral("discargument") || method == QStringLiteral("fileargument")
        || method == QStringLiteral("selectfile") || method == QStringLiteral("placefile")
        || method == QStringLiteral("recomplauncher")) {
        if (!hasGame)
            return noGame();
        const QStringList extensions = recipe.value(QStringLiteral("fileExtensions")).toStringList();
        const QString suffix = QFileInfo(gamePath).suffix().toLower();
        if (!extensions.isEmpty() && !extensions.contains(suffix)) {
            const QString otherFileNote = recipe.value(QStringLiteral("otherFileNote")).toString();
            return set(QStringLiteral("wrong_file"), QStringLiteral("warn"),
                       QStringLiteral("%1 can't read this file").arg(name),
                       (method == QStringLiteral("discargument") ? QStringLiteral("It reads %1 disc images.")
                                                                    : QStringLiteral("It reads %1 files."))
                           .arg(extensions.join(QStringLiteral(", ")))
                           + (otherFileNote.isEmpty() ? QString() : QLatin1Char(' ') + otherFileNote));
        }
        if (method == QStringLiteral("selectfile") && !handsOverThisVersion(recipe, gamePath)) {
            return set(QStringLiteral("other_version"), QStringLiteral("info"),
                       QStringLiteral("Pick your copy in the launcher"),
                       recipe.value(QStringLiteral("otherVersionNote")).toString());
        }
        const QString note = recipe.value(QStringLiteral("firstStartNote")).toString();
        return set(QStringLiteral("ready"), QStringLiteral("ok"), QStringLiteral("Ready to play"),
                   (method == QStringLiteral("selectfile")
                        ? QStringLiteral("Play opens %1 with your copy already selected. Start the game from there.")
                        : method == QStringLiteral("placefile")
                        ? QStringLiteral("Play puts your copy where %1 looks for it, then starts it.")
                        : method == QStringLiteral("recomplauncher")
                        ? QStringLiteral("Play sets the game up from your copy when it needs to, then starts %1.")
                        : QStringLiteral("Play starts %1 with your copy.")).arg(name)
                       + (note.isEmpty() ? QString() : QLatin1Char(' ') + note));
    }

    if (usesRomChecksum(method)) {
        if (QFileInfo::exists(QDir(folder).filePath(recipe.value(QStringLiteral("romFileName")).toString()))) {
            return set(QStringLiteral("has_copy"), QStringLiteral("ok"), QStringLiteral("Ready to play"),
                       QStringLiteral("The launcher already has a copy from an earlier start. RecompStation leaves it as it is."));
        }
        if (!hasGame)
            return noGame();
        if (m_backgroundReads && !isInspected(gamePath)) {
            if (!m_pendingReads.contains(gamePath))
                m_pendingReads.append(gamePath);
            return set(QStringLiteral("checking"), QStringLiteral("info"),
                       QStringLiteral("Checking your copy…"),
                       QStringLiteral("Reading the game file once to see if it's the version %1 needs.").arg(name));
        }
        const N64RomInfo info = inspect(gamePath);
        if (!info.valid) {
            return set(QStringLiteral("wrong_file"), QStringLiteral("warn"),
                       QStringLiteral("This file isn't an N64 ROM"),
                       info.error + QStringLiteral(" Choose another file."));
        }
        if (romMatches(info, recipe)) {
            return set(QStringLiteral("ready"), QStringLiteral("ok"), QStringLiteral("Ready to play"),
                       method == QStringLiteral("n64recomp")
                           // N64Recomp launchers open their own menu (settings,
                           // mods), with the game file already found.
                           ? QStringLiteral("Your copy is %1, the version this launcher needs. Play opens the launcher with it already found; start the game from its menu.").arg(romVersion)
                           : QStringLiteral("Your copy is %1, the version this launcher needs. Play opens straight to the game.").arg(romVersion));
        }
        // No name in the recipe: the launcher reads it from the ROM, so a
        // mismatch is most likely the same game in another version.
        if (romName.isEmpty() || info.internalName.compare(romName, Qt::CaseInsensitive) == 0) {
            if (info.versionLabel() == romVersion || romVersion.isEmpty()) {
                return set(QStringLiteral("wrong_version"), QStringLiteral("warn"),
                           QStringLiteral("Your copy doesn't match"),
                           QStringLiteral("It differs from the copy %1 needs. It may be modified or a bad dump, so the launcher won't start with it.").arg(name));
            }
            return set(QStringLiteral("wrong_version"), QStringLiteral("warn"),
                       QStringLiteral("Your copy is %1").arg(info.versionLabel()),
                       QStringLiteral("%1 needs %2. It won't start with this copy.").arg(name, romVersion));
        }
        return set(QStringLiteral("wrong_game"), QStringLiteral("warn"),
                   QStringLiteral("This file is a different game"),
                   QStringLiteral("It is %1 (%2). %3 needs %4.")
                       .arg(info.internalName.isEmpty() ? QStringLiteral("untitled") : info.internalName,
                            info.regionName(), name, gameName(project)));
    }

    // harbourmasters
    if (folderHasArchive(folder)) {
        return set(QStringLiteral("has_copy"), QStringLiteral("ok"), QStringLiteral("Ready to play"),
                   QStringLiteral("Game files were already extracted from your copy."));
    }
    if (!hasGame)
        return noGame();
    // Some HarbourMasters launchers only take the game file from their own
    // file picker: nothing is placed for them, only their folder is set.
    if (recipe.value(QStringLiteral("picksGameFile")).toBool()) {
        return set(QStringLiteral("manual"), QStringLiteral("info"),
                   QStringLiteral("Pick the file once in the launcher"),
                   QStringLiteral("%1 asks for your game file the first time it starts and extracts its game files from it. Show file opens its folder.").arg(name));
    }
    if (m_backgroundReads && !isInspected(gamePath)) {
        if (!m_pendingReads.contains(gamePath))
            m_pendingReads.append(gamePath);
        return set(QStringLiteral("checking"), QStringLiteral("info"),
                   QStringLiteral("Checking your copy…"),
                   QStringLiteral("Reading the game file once."));
    }
    const N64RomInfo info = inspect(gamePath);
    if (!info.valid) {
        return set(QStringLiteral("wrong_file"), QStringLiteral("warn"),
                   QStringLiteral("This file isn't an N64 ROM"),
                   info.error + QStringLiteral(" Choose another file."));
    }
    if (info.internalName.compare(romName, Qt::CaseInsensitive) != 0) {
        return set(QStringLiteral("wrong_game"), QStringLiteral("warn"),
                   QStringLiteral("This file is a different game"),
                   QStringLiteral("It is %1. %2 needs %3.")
                       .arg(info.internalName.isEmpty() ? QStringLiteral("untitled") : info.internalName,
                            name, gameName(project)));
    }
    return set(QStringLiteral("ready_extract"), QStringLiteral("ok"),
               QStringLiteral("Ready: one question on first start"),
               QStringLiteral("%1 asks once to extract game files from your copy. After that, Play opens straight to the game.").arg(name));
}

LaunchPreparer::WindowModeResult LaunchPreparer::applyWindowMode(const QString &graphicsPath,
                                                                const Options &options,
                                                                QString *summary)
{
    if (!QFileInfo::exists(graphicsPath)) {
        // Never create the file: launchers expect every option in it (a
        // missing number makes RecompFrontend launchers abort while loading).
        // They write a complete one on their first start; set it from then.
        const bool wanted = options.windowMode != QStringLiteral("default")
            || (options.fullscreen && !options.defaultFullscreenApplied);
        return wanted ? WindowModeResult::Pending : WindowModeResult::Unchanged;
    }

    QFile file(graphicsPath);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024)
        return WindowModeResult::Unchanged;
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    file.close();
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return WindowModeResult::Unchanged;
    QJsonObject object = document.object();

    // An earlier RecompStation build wrote a file with only this key, which
    // stops the launcher from starting. Remove it so the launcher writes its own.
    if (object.size() == 1 && object.contains(QStringLiteral("wm_option"))) {
        QFile::remove(graphicsPath);
        qCInfo(lcGameLaunch) << "Removed an incomplete launcher graphics file:" << graphicsPath;
        return applyWindowMode(graphicsPath, options, summary);
    }

    QString value;
    if (options.windowMode == QStringLiteral("fullscreen"))
        value = QStringLiteral("Fullscreen");
    else if (options.windowMode == QStringLiteral("windowed"))
        value = QStringLiteral("Windowed");
    else if (options.fullscreen && !options.defaultFullscreenApplied)
        value = QStringLiteral("Fullscreen");
    else
        return WindowModeResult::Unchanged;

    if (object.value(QStringLiteral("wm_option")).toString() == value)
        return options.windowMode == QStringLiteral("default") ? WindowModeResult::DefaultApplied
                                                               : WindowModeResult::Unchanged;
    object.insert(QStringLiteral("wm_option"), value);

    QSaveFile output(graphicsPath);
    const QByteArray data = QJsonDocument(object).toJson(QJsonDocument::Indented);
    if (!output.open(QIODevice::WriteOnly) || output.write(data) != data.size() || !output.commit())
        return WindowModeResult::Unchanged;
    if (summary) {
        *summary = options.windowMode == QStringLiteral("default")
            ? QStringLiteral("Set to fullscreen")
            : (value == QStringLiteral("Fullscreen") ? QStringLiteral("Fullscreen, as chosen for this game")
                                                     : QStringLiteral("Windowed, as chosen for this game"));
    }
    return options.windowMode == QStringLiteral("default") ? WindowModeResult::DefaultApplied
                                                           : WindowModeResult::Changed;
}

// A project's own recomplauncher.json (kept beside the install as
// .recompstation-launch.json): its "prepare" step, run until one of its
// "done" files exists, and its "start" step, each with its own program.
// Only {game}, {install} and the game's own input ({input:game}, ...) are
// filled in; an argument that names another input is left out, and one that
// needs anything else makes the steps unusable (the launcher then starts on
// its own, where the player picks the game).
LaunchPreparer::Plan LaunchPreparer::prepareFromManifest(const QVariantMap &recipe,
                                                         const QString &gamePath,
                                                         const QString &installDirectory,
                                                         const Options &options)
{
    Plan plan;
    plan.ok = true;
    const QStringList extensions = recipe.value(QStringLiteral("fileExtensions")).toStringList();
    const QFileInfo game(gamePath);
    if (!options.prepareFiles || installDirectory.isEmpty() || gamePath.isEmpty() || !game.isFile()
        || (!extensions.isEmpty() && !extensions.contains(game.suffix().toLower())))
        return plan;
    // The steps are kept in the install's own folder. The folder given may be
    // the launcher's, inside it, when a release keeps its program in a
    // folder of its own (Billy Hatcher's tar.gz): look up to the install,
    // which its .recompstation-install file marks.
    QString installRoot = QDir(installDirectory).absolutePath();
    {
        QDir folder(installRoot);
        for (int level = 0; level < 3; ++level) {
            if (QFileInfo::exists(folder.filePath(QStringLiteral(".recompstation-launch.json")))
                || QFileInfo::exists(folder.filePath(QStringLiteral(".recompstation-install")))) {
                installRoot = folder.absolutePath();
                break;
            }
            if (!folder.cdUp())
                break;
        }
    }
    QFile file(QDir(installRoot).filePath(QStringLiteral(".recompstation-launch.json")));
    if (QFileInfo(file.fileName()).isSymLink() || file.size() > 512 * 1024 || !file.open(QIODevice::ReadOnly)) {
        plan.steps.append(step(QStringLiteral("Pick your copy in the launcher"),
                               QStringLiteral("Its launch steps aren't here yet."), true));
        return plan;
    }
    const QJsonObject manifest = QJsonDocument::fromJson(file.readAll()).object();
    const bool windows = onWindows(options);
    // {install}: the install's own folder, or the launcher's when a release
    // keeps it in a folder of its own (Sonic Colors' Windows zip has
    // SonicColorsRecomp/SonicColorsRecomp.exe) and the steps' programs are
    // only found there.
    QString root = installRoot;
    {
        const QString launcherFolder = QDir(launcherFolderOf(installDirectory, options)).absolutePath();
        const auto hasProgram = [&](const QString &folder) {
            for (const QString &key : {QStringLiteral("start"), QStringLiteral("prepare")}) {
                for (const QJsonValue &value : manifest.value(key).toObject().value(QStringLiteral("program")).toArray()) {
                    const QString relative = value.toString();
                    if (relative.isEmpty() || QDir::isAbsolutePath(relative) || relative.contains(QStringLiteral("..")))
                        continue;
                    if (QFileInfo(QDir(folder).filePath(relative)).isFile()
                        || (!windows && QFileInfo(QDir(folder).filePath(QFileInfo(relative).fileName()
                                                                       + QStringLiteral(".AppImage"))).isFile()))
                        return true;
                }
            }
            return false;
        };
        if (launcherFolder != root && launcherFolder.startsWith(root + QLatin1Char('/'))
            && !hasProgram(root) && hasProgram(launcherFolder))
            root = launcherFolder;
    }
    static const QRegularExpression placeholder(QStringLiteral(R"(\{([A-Za-z0-9_:-]+)\})"));
    static const QStringList gameInputs{QStringLiteral("game"), QStringLiteral("rom"), QStringLiteral("disc"),
                                        QStringLiteral("iso"), QStringLiteral("disc1")};
    bool usable = true;
    // {data}: the folder a frontend gives the launcher for its game and data
    // (RECOMPLAUNCHER_DATA), here a folder in the install, so what it builds
    // and the file that says so stay with it (Billy Hatcher, Fire Emblem).
    // Only steps that name it get the variable.
    const QString dataFolder = QDir(root).filePath(QStringLiteral("player-data"));
    bool usesData = false;
    // {local}: the per-user folder the launcher keeps its data in on its own
    // (~/.local/share, or %LOCALAPPDATA%, Wine's for a Windows launcher), for
    // a "done" file kept there (Harvest Moon: Magical Melody).
    const QString localFolder = onWindows(options) ? localAppData(options) : dataHome(options);
    // nativePaths: for RecompStation's own checks ("done" files); otherwise
    // the paths as the launcher sees them (Wine's Z: drive).
    const auto fill = [&](const QString &text, bool nativePaths, bool *leaveOut) -> QString {
        QString result;
        int last = 0;
        auto it = placeholder.globalMatch(text);
        while (it.hasNext()) {
            const QRegularExpressionMatch match = it.next();
            result += text.mid(last, match.capturedStart() - last);
            last = match.capturedEnd();
            const QString name = match.captured(1);
            if (name == QStringLiteral("game")
                || (name.startsWith(QStringLiteral("input:")) && gameInputs.contains(name.mid(6)))) {
                result += nativePaths ? game.absoluteFilePath() : launcherPath(game.absoluteFilePath(), options);
            } else if (name == QStringLiteral("install")) {
                result += nativePaths ? root : launcherPath(root, options);
            } else if (name == QStringLiteral("data")) {
                usesData = true;
                result += nativePaths ? dataFolder : launcherPath(dataFolder, options);
            } else if (name == QStringLiteral("local") && nativePaths && !localFolder.isEmpty()) {
                result += QDir(localFolder).absolutePath();
            } else if (name.startsWith(QStringLiteral("input:")) && leaveOut) {
                *leaveOut = true; // another input (a second disc, another region's ROM)
            } else {
                usable = false;
            }
        }
        return result + text.mid(last);
    };
    const auto arguments = [&](const QJsonObject &stepObject) {
        QStringList list;
        for (const QJsonValue &value : stepObject.value(QStringLiteral("args")).toArray()) {
            bool leaveOut = false;
            const QString filled = fill(value.toString(), false, &leaveOut);
            if (!leaveOut)
                list.append(filled);
        }
        return list;
    };
    // The first of a step's programs that is in the install, for this
    // system (a .exe or .bat for Windows, anything else for Linux).
    const auto program = [&](const QJsonObject &stepObject) -> QString {
        for (const QJsonValue &value : stepObject.value(QStringLiteral("program")).toArray()) {
            const QString relative = value.toString();
            const QString suffix = QFileInfo(relative).suffix().toLower();
            const bool windowsProgram = suffix == QStringLiteral("exe") || suffix == QStringLiteral("bat");
            if (relative.isEmpty() || QDir::isAbsolutePath(relative) || relative.contains(QStringLiteral(".."))
                || relative.contains(QLatin1Char('\\')) || windowsProgram != windows)
                continue;
            QFileInfo candidate(QDir(root).filePath(relative));
            // On Linux, a program the steps name inside an AppImage
            // ("SonicColorsRecomp", "usr/bin/...") is the AppImage itself.
            if (!candidate.isFile() && !windows)
                candidate = QFileInfo(QDir(root).filePath(QFileInfo(relative).fileName() + QStringLiteral(".AppImage")));
            if (candidate.isFile() && candidate.absoluteFilePath().startsWith(root + QLatin1Char('/')))
                return candidate.absoluteFilePath();
        }
        return {};
    };

    const QJsonObject start = manifest.value(QStringLiteral("start")).toObject();
    const QJsonObject prepareStep = manifest.value(QStringLiteral("prepare")).toObject();
    plan.arguments = arguments(start);
    // Arguments the recipe leaves out (Sonic Colors' --skip-launcher: its
    // launcher window, with its settings, opens first).
    for (const QString &argument : recipe.value(QStringLiteral("leaveOutArguments")).toStringList())
        plan.arguments.removeAll(argument);
    plan.startProgram = program(start);
    // Programs named, none of them for this system: the steps aren't for it.
    if (plan.startProgram.isEmpty() && !start.value(QStringLiteral("program")).toArray().isEmpty())
        usable = false;
    static const QRegularExpression variableName(QStringLiteral("^[A-Z][A-Z0-9_]{1,40}$"));
    const QJsonObject environment = start.value(QStringLiteral("env")).toObject();
    for (auto it = environment.constBegin(); it != environment.constEnd(); ++it) {
        if (!variableName.match(it.key()).hasMatch() || it.key().startsWith(QStringLiteral("LD_"))
            || it.key() == QStringLiteral("PATH")) {
            usable = false;
            continue;
        }
        plan.environment.insert(it.key(), fill(it.value().toString(), false, nullptr));
    }
    if (!prepareStep.isEmpty() && !prepareStep.value(QStringLiteral("args")).toArray().isEmpty()) {
        bool done = false;
        for (const QJsonValue &value : prepareStep.value(QStringLiteral("done")).toArray()) {
            const QString path = QDir::cleanPath(fill(value.toString(), true, nullptr));
            // Only files in the install count, or in the launcher's own
            // per-user folder ({local}).
            const QString local = localFolder.isEmpty() ? QString() : QDir(localFolder).absolutePath();
            if (!path.startsWith(root + QLatin1Char('/'))
                && (local.isEmpty() || !value.toString().startsWith(QStringLiteral("{local}/"))
                    || !path.startsWith(local + QLatin1Char('/'))))
                continue;
            if (plan.preparedFile.isEmpty())
                plan.preparedFile = path;
            done = done || QFileInfo::exists(path);
        }
        if (!done) {
            plan.prepareFirst = true;
            plan.prepareArguments = arguments(prepareStep);
            plan.prepareProgram = program(prepareStep);
            if (plan.prepareProgram.isEmpty())
                usable = false;
        }
    }
    if (usable && usesData) {
        if (QDir().mkpath(dataFolder))
            plan.environment.insert(QStringLiteral("RECOMPLAUNCHER_DATA"), launcherPath(dataFolder, options));
        else
            usable = false;
    }
    if (!usable || plan.arguments.size() > 40 || plan.prepareArguments.size() > 40) {
        qCWarning(lcGameLaunch) << "The project's launch steps ask for something RecompStation can't fill in";
        Plan manual;
        manual.ok = true;
        manual.steps.append(step(QStringLiteral("Pick your copy in the launcher"),
                                 QStringLiteral("Its launch steps need more than RecompStation knows."), true));
        return manual;
    }
    if (plan.prepareFirst) {
        const QString label = prepareStep.value(QStringLiteral("label")).toString().left(120);
        plan.steps.append(step(QStringLiteral("Setting up the game from your copy"),
                               label.isEmpty() ? QStringLiteral("The first time only; this can take a while.") : label));
    }
    plan.steps.append(step(QStringLiteral("Starting with your copy"), game.fileName()));
    return plan;
}

LaunchPreparer::Plan LaunchPreparer::prepare(const QVariantMap &project,
                                             const QString &gamePath,
                                             const QString &installDirectory,
                                             const Options &options)
{
    Plan plan = prepareGame(project, gamePath, installDirectory, options);
    const QVariantMap recipe = project.value(QStringLiteral("launch")).toMap();
    if (plan.ok && options.prepareFiles && recipe.contains(QStringLiteral("bios")))
        handOverBios(recipe, installDirectory, options, &plan);
    return plan;
}

void LaunchPreparer::handOverBios(const QVariantMap &recipe, const QString &installDirectory,
                                  const Options &options, Plan *plan)
{
    const QVariantMap bios = recipe.value(QStringLiteral("bios")).toMap();
    const bool required = bios.value(QStringLiteral("required")).toBool();
    const QString system = bios.value(QStringLiteral("system")).toString();
    const QString name = BiosLocator::displayName(system);
    const QFileInfo found(options.biosPath);
    if (options.biosPath.isEmpty() || !found.isFile()) {
        if (required)
            plan->steps.append(step(QStringLiteral("No %1 found").arg(name),
                                    QStringLiteral("Put your own %1 in your %2 folder, or pick it in the launcher").arg(name, BiosLocator::libraryFolder(system)),
                                    true));
        return;
    }
    if (bios.contains(QStringLiteral("placeFile"))) {
        const QVariantMap entry = bios.value(QStringLiteral("placeFile")).toMap();
        const QString target = QDir(selectFileFolder(entry, installDirectory, options))
                                   .filePath(entry.value(QStringLiteral("file")).toString());
        QString detail;
        if (placeGameFile(found.absoluteFilePath(), target, &detail))
            plan->steps.append(step(QStringLiteral("Gave your %1 to the launcher").arg(name), found.fileName()));
        else
            plan->steps.append(step(QStringLiteral("Couldn't give your %1 to the launcher").arg(name), detail, true));
        return;
    }
    const QVariantMap entry = bios.value(QStringLiteral("selectFile")).toMap();
    const QString file = QDir(selectFileFolder(entry, installDirectory, options))
                             .filePath(entry.value(QStringLiteral("file")).toString());
    bool changed = false;
    if (writeSelectFile(file, entry.value(QStringLiteral("format")).toString(),
                        entry.value(QStringLiteral("key")).toString(),
                        entry.value(QStringLiteral("section")).toString(),
                        launcherPath(found.absoluteFilePath(), options), &changed)) {
        plan->steps.append(step(QStringLiteral("Selected your %1 in the launcher").arg(name), found.fileName()));
    } else {
        qCWarning(lcGameLaunch) << "Could not select the BIOS in the launcher's file" << file;
        plan->steps.append(step(QStringLiteral("Couldn't select your %1 in the launcher").arg(name),
                                QStringLiteral("Pick it in the launcher instead"), true));
    }
}

LaunchPreparer::Plan LaunchPreparer::prepareGame(const QVariantMap &project,
                                                 const QString &gamePath,
                                                 const QString &installDirectory,
                                                 const Options &options)
{
    Plan plan;
    plan.ok = true;
    const QVariantMap recipe = project.value(QStringLiteral("launch")).toMap();
    const QString method = recipe.value(QStringLiteral("method"), QStringLiteral("manual")).toString();
    if (method == QStringLiteral("manual")) {
        // Fixed options the launcher always starts with (Kirby Setup's
        // --external-launcher and the folder it installs the game in).
        plan.arguments = recipe.value(QStringLiteral("arguments")).toStringList();
        return plan;
    }
    if (method == QStringLiteral("recomplauncher"))
        return prepareFromManifest(recipe, gamePath, installDirectory, options);
    if (method == QStringLiteral("discargument") || method == QStringLiteral("fileargument")) {
        const QStringList extensions = recipe.value(QStringLiteral("fileExtensions")).toStringList();
        const QFileInfo game(gamePath);
        if (!options.prepareFiles || gamePath.isEmpty() || !game.isFile()
            || (!extensions.isEmpty() && !extensions.contains(game.suffix().toLower())))
            return plan;
        // Set up from the player's copy before: it starts on its own (given
        // the file again, it would install it all over again).
        const QString setUp = setUpFileOf(recipe, installDirectory, options);
        if (!setUp.isEmpty() && QFileInfo::exists(setUp)) {
            plan.arguments.clear();
            plan.steps.append(step(QStringLiteral("Already set up from your copy"), shortPath(setUp, options)));
            return plan;
        }
        const QString path = launcherPath(game.absoluteFilePath(), options);
        // {gameFolder}: the folder that holds the game, for a launcher that
        // looks for its disc files in a folder (Silent Hill's -data).
        QVariantMap ownArguments = recipe;
        if (onWindows(options) && recipe.contains(QStringLiteral("windowsArguments")))
            ownArguments.insert(QStringLiteral("arguments"), recipe.value(QStringLiteral("windowsArguments")));
        plan.arguments = filledArguments(ownArguments, {{QStringLiteral("gamePath"), path},
                                                  {QStringLiteral("gameFolder"),
                                                   launcherPath(game.absolutePath(), options)}});
        const QString variable = recipe.value(QStringLiteral("gameVariable")).toString();
        if (!variable.isEmpty())
            plan.environment.insert(variable, path);
        // "dataFolder": the launcher's data folder, in its own folder.
        const QVariantMap dataEntry = recipe.value(QStringLiteral("dataFolder")).toMap();
        if (!dataEntry.isEmpty() && !installDirectory.isEmpty()) {
            const QString folder = QDir(launcherFolderOf(installDirectory, options))
                                       .filePath(dataEntry.value(QStringLiteral("folder")).toString());
            if (QDir().mkpath(folder))
                plan.environment.insert(dataEntry.value(QStringLiteral("variable")).toString(),
                                        launcherPath(folder, options));
            else
                qCWarning(lcGameLaunch) << "Could not create the launcher's data folder" << folder;
        }
        // "prepare": a step the launcher runs with the game first (setting
        // the game up from the disc), until the "done" file it leaves exists;
        // without one, every time (it finds its earlier work and is quick).
        const QVariantMap prepareStep = recipe.value(QStringLiteral("prepare")).toMap();
        if (!prepareStep.isEmpty()) {
            const QString done = prepareStep.value(QStringLiteral("done")).toString();
            const QString doneFile = done.isEmpty()
                ? QString()
                : QDir(launcherFolderOf(installDirectory, options)).filePath(done);
            if (doneFile.isEmpty() || !QFileInfo::exists(doneFile)) {
                plan.prepareFirst = true;
                plan.preparedFile = doneFile;
                plan.prepareArguments = filledArguments(prepareStep, {{QStringLiteral("gamePath"), path},
                                                                      {QStringLiteral("gameFolder"),
                                                                       launcherPath(game.absolutePath(), options)}});
                if (!done.isEmpty())
                    plan.steps.append(step(QStringLiteral("Setting up the game from your copy"),
                                           QStringLiteral("The first time only; this can take a while.")));
            }
        }
        plan.steps.append(step(QStringLiteral("Starting with your copy"), game.fileName()));
        return plan;
    }
    if (method == QStringLiteral("placefile")) {
        // The launcher finds the game where it looks for it: a link to the
        // file in the library (or a copy, where a link can't be made).
        const QStringList extensions = recipe.value(QStringLiteral("fileExtensions")).toStringList();
        const QFileInfo game(gamePath);
        if (!options.prepareFiles || gamePath.isEmpty() || !game.isFile()
            || !extensions.contains(game.suffix().toLower()))
            return plan;
        const QVariantMap entry = recipe.value(QStringLiteral("placeFile")).toMap();
        const QString pattern = entry.value(QStringLiteral("file")).toString();
        if (pattern.contains(QStringLiteral("{n}"))) {
            // Every disc where the launcher looks for it, numbered; a .cue's
            // track files beside it under the names it gives them.
            const QStringList discs = options.discPaths.isEmpty() ? QStringList{game.absoluteFilePath()}
                                                                   : options.discPaths;
            const QString folder = selectFileFolder(entry, installDirectory, options);
            int placed = 0;
            QString detail;
            for (int index = 0; index < discs.size(); ++index) {
                const QFileInfo disc(discs.at(index));
                if (discs.at(index).isEmpty() || !disc.isFile()
                    || !extensions.contains(disc.suffix().toLower()))
                    continue;
                QString name = pattern;
                name.replace(QStringLiteral("{n}"), QString::number(index + 1))
                    .replace(QStringLiteral("{ext}"), disc.suffix().toLower());
                const QString target = QDir(folder).filePath(name);
                if (!placeGameFile(disc.absoluteFilePath(), target, &detail))
                    continue;
                ++placed;
                notePlacedCopy(installDirectory, target);
                if (disc.suffix().compare(QStringLiteral("cue"), Qt::CaseInsensitive) == 0) {
                    for (const QString &track : cueTrackFiles(disc.absoluteFilePath())) {
                        const QString trackTarget = QDir(QFileInfo(target).absolutePath()).filePath(track);
                        if (placeGameFile(QDir(disc.absolutePath()).filePath(track), trackTarget, &detail))
                            notePlacedCopy(installDirectory, trackTarget);
                    }
                }
            }
            if (placed > 0)
                plan.steps.append(step(placed > 1 ? QStringLiteral("Gave your %1 discs to the launcher").arg(placed)
                                                  : QStringLiteral("Gave your copy to the launcher"),
                                       shortPath(folder, options)));
            else
                plan.steps.append(step(QStringLiteral("Couldn't give your copy to the launcher"), detail, true));
            plan.arguments = filledArguments(recipe, {});
            return plan;
        }
        QString name = pattern;
        name.replace(QStringLiteral("{name}"), game.fileName())
            .replace(QStringLiteral("{ext}"), game.suffix().toLower());
        const QString target = QDir(selectFileFolder(entry, installDirectory, options)).filePath(name);
        // Set up from the player's copy before (Halo's maps folder copied out
        // of the disc): the file placed for that is taken away, if it is
        // still the same game, and nothing is placed again.
        const QString setUp = setUpFileOf(recipe, installDirectory, options);
        if (!setUp.isEmpty() && QFileInfo::exists(setUp)) {
            const QFileInfo placed(target);
            if (placed.isFile() && !placed.isSymLink() && sameGameFile(game.absoluteFilePath(), target)
                && QFile::remove(target))
                qCInfo(lcGameLaunch) << "Set up from the game file; removed the copy placed for it" << target;
            const bool windowsLauncher = onWindows(options) && recipe.contains(QStringLiteral("windowsArguments"));
            plan.arguments = recipe.value(windowsLauncher ? QStringLiteral("windowsArguments")
                                                          : QStringLiteral("arguments")).toStringList();
            plan.steps.append(step(QStringLiteral("Already set up from your copy"), shortPath(setUp, options)));
            return plan;
        }
        QString detail;
        const bool copy = entry.value(QStringLiteral("copy")).toBool();
        if (placeGameFile(game.absoluteFilePath(), target, &detail, copy)) {
            notePlacedCopy(installDirectory, target);
            // A .cue comes with the track files it names, beside it (RE3's
            // setup looks for the .bin).
            if (game.suffix().compare(QStringLiteral("cue"), Qt::CaseInsensitive) == 0) {
                for (const QString &track : cueTrackFiles(game.absoluteFilePath())) {
                    QString trackDetail;
                    const QString trackTarget = QDir(QFileInfo(target).absolutePath()).filePath(track);
                    if (!placeGameFile(QDir(game.absolutePath()).filePath(track), trackTarget, &trackDetail, copy))
                        qCWarning(lcGameLaunch) << "Could not place the track file" << track << trackDetail;
                    else
                        notePlacedCopy(installDirectory, trackTarget);
                }
            }
            plan.steps.append(step(QStringLiteral("Gave your copy to the launcher"), shortPath(target, options)));
            const bool windowsLauncher = onWindows(options) && recipe.contains(QStringLiteral("windowsArguments"));
            plan.arguments.clear();
            for (const QVariant &argument : recipe.value(windowsLauncher ? QStringLiteral("windowsArguments")
                                                                          : QStringLiteral("arguments")).toList())
                plan.arguments << fillIn(argument.toString(), {{QStringLiteral("placedPath"), launcherPath(target, options)}});
        } else {
            qCWarning(lcGameLaunch) << "Could not place the game file at" << target << detail;
            plan.steps.append(step(QStringLiteral("Couldn't give your copy to the launcher"), detail, true));
        }
        return plan;
    }
    if (method == QStringLiteral("selectfile")) {
        // The launcher opens with the game already chosen, and starts it
        // only when the player presses its own Play.
        const QStringList extensions = recipe.value(QStringLiteral("fileExtensions")).toStringList();
        const QFileInfo game(gamePath);
        plan.arguments = filledArguments(recipe, {});
        if (!options.prepareFiles || gamePath.isEmpty() || !game.isFile()
            || (!extensions.isEmpty() && !extensions.contains(game.suffix().toLower())))
            return plan;
        const QString value = launcherPath(game.absoluteFilePath(), options);
        if (!handsOverThisVersion(recipe, game.absoluteFilePath())) {
            // Another version: the launcher's own picker makes it playable
            // (MOTHER 3 patches the Japanese ROM into a copy of its own).
            // A file RecompStation wrote with this game before goes, so the
            // launcher asks; one naming the launcher's own copy stays.
            for (const QVariant &item : recipe.value(QStringLiteral("selectFiles")).toList()) {
                const QVariantMap entry = item.toMap();
                const QString format = entry.value(QStringLiteral("format")).toString();
                if (format != QStringLiteral("firstline") && format != QStringLiteral("whole"))
                    continue;
                const QString file = QDir(selectFileFolder(entry, installDirectory, options))
                                         .filePath(entry.value(QStringLiteral("file")).toString());
                QFile current(file);
                if (current.size() < 4096 && current.open(QIODevice::ReadOnly)
                    && QString::fromUtf8(current.readAll()).trimmed() == value) {
                    current.close();
                    if (QFile::remove(file))
                        qCInfo(lcGameLaunch) << "Removed the earlier selection of another version from" << file;
                }
            }
            plan.steps.append(step(QStringLiteral("Pick your copy in the launcher"),
                                   recipe.value(QStringLiteral("otherVersionNote")).toString()));
            return plan;
        }
        bool written = true;
        // "setOnce": the launcher's own setting changed the first time only
        // (its language, say), once its file has the key; a mark in the
        // install says it is done, so the player's later choice stays.
        const QVariantList setOnce = recipe.value(QStringLiteral("setOnce")).toList();
        const QString setOnceMark = QDir(installDirectory).filePath(QStringLiteral(".recompstation-settings-set"));
        if (!setOnce.isEmpty() && !installDirectory.isEmpty() && !QFileInfo::exists(setOnceMark)) {
            bool allSet = true;
            for (const QVariant &item : setOnce) {
                const QVariantMap entry = item.toMap();
                const QString file = QDir(selectFileFolder(entry, installDirectory, options))
                                         .filePath(entry.value(QStringLiteral("file")).toString());
                const QString key = entry.value(QStringLiteral("key")).toString();
                const QString section = entry.value(QStringLiteral("section")).toString();
                QFile current(file);
                QJsonObject object;
                if (current.size() <= 1024 * 1024 && current.open(QIODevice::ReadOnly)) {
                    QByteArray bytes = current.readAll();
                    if (bytes.startsWith("\xEF\xBB\xBF"))
                        bytes.remove(0, 3);
                    object = QJsonDocument::fromJson(bytes).object();
                }
                current.close();
                const QJsonObject target = section.isEmpty() ? object : object.value(section).toObject();
                bool changed = false;
                if (!target.contains(key)) {
                    allSet = false; // not written by the launcher yet: next time
                } else if (!writeSelectFile(file, QStringLiteral("jsonkey"), key, section,
                                            entry.value(QStringLiteral("set")).toString(), &changed)) {
                    qCWarning(lcGameLaunch) << "Could not change the launcher's setting in" << file;
                }
            }
            QFile mark(setOnceMark);
            if (allSet && mark.open(QIODevice::WriteOnly))
                mark.close();
        }
        const QVariantMap registry = recipe.value(QStringLiteral("windowsRegistry")).toMap();
        if (!registry.isEmpty() && onWindows(options)) {
            // Set by the caller just before the launcher starts (on Windows,
            // or in Wine's registry through Wine).
            plan.registryValues.append(QVariantMap{
                {QStringLiteral("key"), registry.value(QStringLiteral("key"))},
                {QStringLiteral("value"), registry.value(QStringLiteral("value"))},
                {QStringLiteral("data"), value}});
        } else if (!registry.isEmpty() && recipe.value(QStringLiteral("selectFiles")).toList().isEmpty()) {
            return plan; // a Linux build of a launcher that only reads the registry
        }
        bool waiting = false;
        bool folders = false;
        for (const QVariant &item : recipe.value(QStringLiteral("selectFiles")).toList()) {
            const QVariantMap entry = item.toMap();
            const QString file = QDir(selectFileFolder(entry, installDirectory, options))
                                     .filePath(entry.value(QStringLiteral("file")).toString());
            const QString format = entry.value(QStringLiteral("format")).toString();
            // "value": "folder": the launcher lists the games in a folder
            // (the nvd123-YT 3DS launchers' library), so the game's folder
            // is what is written.
            const bool folder = entry.value(QStringLiteral("value")).toString() == QStringLiteral("folder");
            folders = folders || folder;
            // A file the launcher writes on its first start, or a TOML key
            // it writes once the player has chosen: left alone until then
            // (the player picks the game, or its folder, in it that once).
            if ((entry.value(QStringLiteral("existingOnly")).toBool() && !QFileInfo(file).isFile())
                || (format == QStringLiteral("tomlkey")
                    && !tomlFileHasKey(file, entry.value(QStringLiteral("key")).toString()))) {
                waiting = true;
                continue;
            }
            bool changed = false;
            if (!writeSelectFile(file, format,
                                 entry.value(QStringLiteral("key")).toString(),
                                 entry.value(QStringLiteral("section")).toString(),
                                 folder ? launcherPath(game.absolutePath(), options) : value, &changed)) {
                qCWarning(lcGameLaunch) << "Could not select the game in the launcher's file" << file;
                written = false;
            }
        }
        if (written && waiting && folders)
            plan.steps.append(step(QStringLiteral("Choose the folder with your copy in the launcher this first time"),
                                   QStringLiteral("From then on, RecompStation keeps it pointed there")));
        else if (written && waiting)
            plan.steps.append(step(QStringLiteral("Pick your copy in the launcher this first time"),
                                   QStringLiteral("From then on, RecompStation selects it for you")));
        else if (written && folders)
            plan.steps.append(step(QStringLiteral("Pointed the launcher at your copy's folder"), game.dir().dirName()));
        else if (written)
            plan.steps.append(step(QStringLiteral("Selected your copy in the launcher"), game.fileName()));
        else
            plan.steps.append(step(QStringLiteral("Couldn't select your copy in the launcher"),
                                   QStringLiteral("Pick it in the launcher instead"), true));
        return plan;
    }
    // Pointing a launcher at a folder outside its install folder is about
    // keeping saves, so it happens even when preparing files is off.
    const bool keepsSavesOutside = method == QStringLiteral("harbourmasters")
        || (method == QStringLiteral("romfolder")
            && !recipe.value(QStringLiteral("environment")).toMap().isEmpty());
    if (!options.prepareFiles && !keepsSavesOutside)
        return plan;

    const QString folder = dataFolder(recipe, installDirectory, options);
    if (folder.isEmpty())
        return plan;
    const bool newFolder = !QFileInfo::exists(folder) || QDir(folder).isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
    if (!QDir().mkpath(folder)) {
        qCWarning(lcGameLaunch) << "Could not create the launcher data folder" << folder;
        return plan;
    }

    const QString romFileName = recipe.value(QStringLiteral("romFileName")).toString();
    const QString romPath = QDir(folder).filePath(romFileName);
    const QString romName = recipe.value(QStringLiteral("romName")).toString();

    if (method == QStringLiteral("harbourmasters") || method == QStringLiteral("romfolder")) {
        if (method == QStringLiteral("harbourmasters")) {
            if (!onWindows(options))
                plan.environment.insert(QStringLiteral("SHIP_HOME"), folder);
        } else {
            const QVariantMap environment = recipe.value(QStringLiteral("environment")).toMap();
            for (auto it = environment.cbegin(); it != environment.cend(); ++it)
                plan.environment.insert(it.key(), fillIn(it.value().toString(), {{QStringLiteral("dataFolder"), folder}}));
        }
        // Earlier starts kept saves and settings in the install folder. Copy
        // them over the first time, so nothing is lost when switching.
        if (newFolder && !installDirectory.isEmpty() && QDir(folder) != QDir(installDirectory)) {
            int copied = 0;
            const QStringList patterns = recipe.value(QStringLiteral("dataFiles")).toStringList();
            for (const QString &pattern : patterns) {
                const QFileInfoList matches = QDir(installDirectory).entryInfoList(
                    {pattern}, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden);
                for (const QFileInfo &match : matches)
                    copied += copyWithoutReplacing(match.filePath(), QDir(folder).filePath(match.fileName()));
            }
            if (copied > 0) {
                plan.steps.append(step(QStringLiteral("Copied your saves and settings"),
                                       QStringLiteral("To %1, outside the launcher's install folder").arg(shortPath(folder, options))));
            }
        }
        if (method == QStringLiteral("harbourmasters")
            && (!options.prepareFiles || folderHasArchive(folder) || QFileInfo::exists(romPath)
                || gamePath.isEmpty() || recipe.value(QStringLiteral("picksGameFile")).toBool()))
            return plan;
        if (!options.prepareFiles)
            return plan;
        if (method == QStringLiteral("romfolder") && QFileInfo::exists(romPath))
            plan.steps.append(step(QStringLiteral("The launcher already has your copy"), shortPath(romPath, options)));
    } else if (QFileInfo::exists(romPath)) {
        plan.steps.append(step(QStringLiteral("The launcher already has your copy"), shortPath(romPath, options)));
    }

    if (!QFileInfo::exists(romPath) && !gamePath.isEmpty()) {
        QFile source(gamePath);
        const QFileInfo sourceInfo(gamePath);
        if (sourceInfo.isFile() && sourceInfo.size() <= RomInspector::MaximumN64RomSize
            && source.open(QIODevice::ReadOnly)) {
            QString error;
            const QByteArray canonical = RomInspector::canonicalN64(source.readAll(), &error);
            const N64RomInfo info = RomInspector::inspectN64(canonical);
            const bool matches = usesRomChecksum(method)
                ? info.valid && romMatches(info, recipe)
                : info.valid && info.internalName.compare(romName, Qt::CaseInsensitive) == 0;
            if (matches) {
                plan.steps.append(step(QStringLiteral("Checked your copy"),
                                       sourceInfo.fileName() + QStringLiteral(" · ")
                                           + (usesRomChecksum(method)
                                                  ? recipe.value(QStringLiteral("romVersion")).toString()
                                                  : info.versionLabel())));
                QDir().mkpath(QFileInfo(romPath).absolutePath());
                if (writeFileOnce(romPath, canonical, &error)) {
                    plan.steps.append(step(QStringLiteral("Gave it to the launcher"), shortPath(romPath, options)));
                    qCInfo(lcGameLaunch) << "Placed the game file for the launcher at" << romPath;
                } else {
                    qCWarning(lcGameLaunch) << "Could not place the game file at" << romPath << error;
                    plan.steps.append(step(QStringLiteral("Couldn't give your copy to the launcher"),
                                           QStringLiteral("It will ask for the file instead"), true));
                }
            } else {
                plan.steps.append(step(QStringLiteral("Your copy isn't the one this launcher needs"),
                                       QStringLiteral("It will ask for a file instead"), true));
            }
        }
    }

    // Launchers that take the ROM on the command line get it only once it is
    // in place; otherwise they ask for a file as usual.
    if (method == QStringLiteral("romfolder") && QFileInfo::exists(romPath))
        plan.arguments = filledArguments(recipe, {{QStringLiteral("romPath"), romPath},
                                                  {QStringLiteral("dataFolder"), folder}});

    const QString graphicsFile = recipe.value(QStringLiteral("graphicsFile")).toString();
    if (method == QStringLiteral("n64recomp") && !graphicsFile.isEmpty()) {
        QString summary;
        switch (applyWindowMode(QDir(folder).filePath(graphicsFile), options, &summary)) {
        case WindowModeResult::DefaultApplied:
            plan.defaultFullscreenApplied = true;
            if (!summary.isEmpty())
                plan.steps.append(step(summary, QStringLiteral("Change it any time in the launcher's own settings")));
            break;
        case WindowModeResult::Changed:
            plan.steps.append(step(summary, QStringLiteral("Change it any time on the game's page")));
            break;
        case WindowModeResult::Pending:
            plan.steps.append(step(options.windowMode == QStringLiteral("windowed")
                                       ? QStringLiteral("Windowed from the next start")
                                       : QStringLiteral("Fullscreen from the next start"),
                                   QStringLiteral("The launcher creates its settings the first time it starts")));
            break;
        case WindowModeResult::Unchanged:
            break;
        }
    }
    return plan;
}

int LaunchPreparer::removeMenuEntries(const QVariantMap &project, const QString &installDirectory,
                                      const Options &options)
{
    const QStringList entries = project.value(QStringLiteral("launch")).toMap()
                                    .value(QStringLiteral("menuEntries")).toStringList();
    if (entries.isEmpty() || installDirectory.isEmpty() || options.winePaths || onWindows(options))
        return 0;
    const QString install = QDir::cleanPath(QDir(installDirectory).absolutePath()) + QLatin1Char('/');
    int removed = 0;
    for (const QString &name : entries) {
        const QString path = QDir(dataHome(options)).filePath(QStringLiteral("applications/") + name);
        const QFileInfo info(path);
        QFile file(path);
        if (!info.isFile() || info.isSymLink() || info.size() > 64 * 1024 || !file.open(QIODevice::ReadOnly))
            continue;
        // Only an entry whose program is in this launcher's folder: one the
        // player made, or another install's, stays.
        bool ours = false;
        for (const QByteArray &line : file.readAll().split('\n')) {
            const QString text = QString::fromUtf8(line).trimmed();
            if ((text.startsWith(QStringLiteral("Exec=")) || text.startsWith(QStringLiteral("TryExec=")))
                && text.contains(install))
                ours = true;
        }
        file.close();
        if (ours && QFile::remove(path))
            ++removed;
    }
    return removed;
}

LaunchPreparer::Cleanup LaunchPreparer::uninstallCleanup(const QVariantMap &project,
                                                         const QString &installDirectory,
                                                         const Options &options)
{
    Cleanup cleanup;
    // Through Wine the program would need Wine too, and the game it built
    // is in Wine's own folders: left as it is.
    if (options.winePaths)
        return cleanup;
    const QVariantMap steps = project.value(QStringLiteral("launch")).toMap()
                                  .value(QStringLiteral("beforeUninstall")).toMap();
    const QVariantMap entry = steps.value(onWindows(options) ? QStringLiteral("windows")
                                                             : QStringLiteral("linux")).toMap();
    if (entry.isEmpty())
        return cleanup;
    const QString folder = selectFileFolder(entry, installDirectory, options);
    const QFileInfo program(QDir(folder).filePath(entry.value(QStringLiteral("file")).toString()));
    // Only a real file the launcher left: nothing built, nothing to remove.
    if (folder.isEmpty() || !program.isFile() || program.isSymLink())
        return cleanup;
    cleanup.program = program.absoluteFilePath();
    for (const QString &argument : entry.value(QStringLiteral("arguments")).toStringList())
        cleanup.arguments << (argument == QStringLiteral("{programFolder}")
                                  ? QDir::toNativeSeparators(program.absolutePath()) : argument);
    if (entry.value(QStringLiteral("extractAppImage")).toBool())
        cleanup.environment.insert(QStringLiteral("APPIMAGE_EXTRACT_AND_RUN"), QStringLiteral("1"));
    return cleanup;
}
