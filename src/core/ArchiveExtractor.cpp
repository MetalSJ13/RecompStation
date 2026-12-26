#include "ArchiveExtractor.h"
#include "Logging.h"

#include <archive.h>
#include <archive_entry.h>

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <climits>
#include <QSaveFile>
#include <QSet>
#include <QUuid>
#include <QStringList>

#include <sys/stat.h>

namespace {
constexpr qint64 MaximumExtractedBytes = 16LL * 1024LL * 1024LL * 1024LL;
constexpr int MaximumArchiveEntries = 100000;

QString archiveError(struct archive *reader, const QString &fallback)
{
    const char *message = archive_error_string(reader);
    return message ? QString::fromLocal8Bit(message) : fallback;
}

bool writeEntryData(struct archive *reader, QSaveFile &output,
                    qint64 declaredSize, qint64 *totalWritten,
                    QString *error)
{
    char buffer[64 * 1024];
    qint64 entryWritten = 0;

    while (true) {
        const la_ssize_t count = archive_read_data(reader, buffer, sizeof(buffer));
        if (count == 0)
            break;
        if (count < 0) {
            *error = QStringLiteral("Could not read an archive entry: %1")
                         .arg(archiveError(reader, QStringLiteral("Unknown archive read error")));
            return false;
        }

        if (*totalWritten > MaximumExtractedBytes - count
            || entryWritten > declaredSize - count) {
            *error = QStringLiteral("The archive expands beyond its permitted size or an entry exceeds its declared size.");
            return false;
        }

        if (output.write(buffer, count) != count) {
            *error = QStringLiteral("Could not write an extracted file: %1")
                         .arg(output.errorString());
            return false;
        }

        entryWritten += count;
        *totalWritten += count;
    }

    if (entryWritten != declaredSize) {
        *error = QStringLiteral("An archive entry did not contain its declared number of bytes.");
        return false;
    }

    return true;
}
}

ArchiveExtractor::Result ArchiveExtractor::extractArchive(
    const QString &archivePath,
    const QString &destinationDirectory,
    const QString &expectedExecutable
)
{
    Result result;

    const QFileInfo archiveInfo(archivePath);
    if (!archiveInfo.isFile() || !archiveInfo.isReadable()) {
        result.error = QStringLiteral("The staged archive does not exist or cannot be read.");
        return result;
    }

    // An empty name means "pick the Windows program" (Windows builds only).
    const bool chooseProgram = expectedExecutable.isEmpty();
    if (!chooseProgram && !isSafeRelativePath(expectedExecutable)) {
        result.error = QStringLiteral("The expected launcher executable path is invalid.");
        return result;
    }

    const QFileInfo destinationInfo(destinationDirectory);
    if (destinationInfo.exists()) {
        result.error = QStringLiteral("The extraction destination already exists; refusing to overwrite it.");
        return result;
    }

    const QString parentPath = QFileInfo(destinationDirectory).absolutePath();
    if (!QDir().mkpath(parentPath)) {
        result.error = QStringLiteral("Could not create the extraction parent directory.");
        return result;
    }

    const QString canonicalParent = QFileInfo(parentPath).canonicalFilePath();
    if (canonicalParent.isEmpty()) {
        result.error = QStringLiteral("Could not resolve the extraction parent directory.");
        return result;
    }

    const QString requestedDestination =
        QDir(canonicalParent).filePath(QFileInfo(destinationDirectory).fileName());

    if (!QDir().mkdir(requestedDestination)) {
        result.error = QStringLiteral("Could not create a new extraction directory.");
        return result;
    }

    const QString extractionRoot = QFileInfo(requestedDestination).canonicalFilePath();
    if (extractionRoot.isEmpty()
        || extractionRoot != QDir(canonicalParent).filePath(QFileInfo(destinationDirectory).fileName())) {
        QDir(requestedDestination).removeRecursively();
        result.error = QStringLiteral("The extraction destination resolves through an unexpected filesystem path.");
        return result;
    }

    struct archive *reader = archive_read_new();
    if (!reader) {
        QDir(extractionRoot).removeRecursively();
        result.error = QStringLiteral("Could not initialize the archive reader.");
        return result;
    }

    archive_read_support_filter_all(reader);
    archive_read_support_format_tar(reader);
    archive_read_support_format_zip(reader);

    const QByteArray archivePathBytes = QFile::encodeName(archivePath);
    if (archive_read_open_filename(reader, archivePathBytes.constData(), 64 * 1024) != ARCHIVE_OK) {
        result.error = archiveError(reader, QStringLiteral("Could not open the archive."));
        archive_read_free(reader);
        QDir(extractionRoot).removeRecursively();
        return result;
    }

    QSet<QString> seenPaths;
    qint64 totalWritten = 0;
    int entryCount = 0;
    QString exactExecutablePath;
    QStringList executableNameMatches;
    QStringList windowsPrograms;
    QString failure;
    QList<QPair<QString, QString>> links;   // path in the archive, the file it points at

    struct archive_entry *entry = nullptr;
    int status = ARCHIVE_OK;

    while ((status = archive_read_next_header(reader, &entry)) == ARCHIVE_OK) {
        if (++entryCount > MaximumArchiveEntries) {
            failure = QStringLiteral("The archive contains too many entries.");
            break;
        }

        const char *rawPath = archive_entry_pathname(entry);
        if (!rawPath) {
            failure = QStringLiteral("The archive contains an entry without a filename.");
            break;
        }

        QString relativePath = QString::fromUtf8(rawPath);
        // ZIPs made by some Windows tools separate folders with "\" (Red Two,
        // PokePark, City Folk). In a ZIP that only ever means a folder, so read
        // it as "/"; the checks below then apply to the real path ("..\x" stays
        // refused as "../x").
        if ((archive_format(reader) & ARCHIVE_FORMAT_BASE_MASK) == ARCHIVE_FORMAT_ZIP)
            relativePath.replace(QLatin1Char('\\'), QLatin1Char('/'));
        if (!isSafeRelativePath(relativePath)) {
            failure = QStringLiteral("The archive contains an unsafe path: %1").arg(relativePath);
            break;
        }

        const QString normalizedPath = QDir::cleanPath(relativePath);
        // Tar archives commonly prefix entries with "./" and include a
        // trailing slash on directory entries. Both normalize safely.
        if (normalizedPath == QStringLiteral(".")) {
            if (archive_entry_filetype(entry) != AE_IFDIR) {
                failure = QStringLiteral("The archive contains an invalid root entry.");
                break;
            }
            archive_read_data_skip(reader);
            continue;
        }
        const auto fileType = archive_entry_filetype(entry);
        // Links are never made on disk. One that points at a file or folder
        // inside the archive becomes a copy of it once everything is
        // extracted (libfoo.so -> libfoo.so.1, a build cache's id file, a
        // sysroot's lib -> usr/lib); one that points anywhere else is left out.
        const char *symlinkTarget = archive_entry_symlink(entry);
        const char *hardlinkTarget = archive_entry_hardlink(entry);
        if (symlinkTarget || hardlinkTarget) {
            if (seenPaths.contains(normalizedPath)) {
                failure = QStringLiteral("The archive contains a duplicate path: %1").arg(relativePath);
                break;
            }
            seenPaths.insert(normalizedPath);
            QString target;
            if (hardlinkTarget) {
                target = QDir::cleanPath(QString::fromUtf8(hardlinkTarget));
            } else {
                const QString written = QString::fromUtf8(symlinkTarget);
                if (!written.startsWith(QLatin1Char('/')) && !written.contains(QLatin1Char('\\')))
                    target = QDir::cleanPath(QFileInfo(normalizedPath).path() + QLatin1Char('/') + written);
            }
            if (!target.isEmpty() && isSafeRelativePath(target) && target != normalizedPath)
                links.append({normalizedPath, target});
            else
                qCInfo(lcLauncher).noquote() << "Left out a link that points outside the download:" << relativePath;
            archive_read_data_skip(reader);
            continue;
        }
        if (fileType != AE_IFREG && fileType != AE_IFDIR) {
            failure = QStringLiteral("The archive contains an unsupported filesystem entry: %1")
                          .arg(relativePath);
            break;
        }

        if (seenPaths.contains(normalizedPath)) {
            failure = QStringLiteral("The archive contains a duplicate path: %1").arg(relativePath);
            break;
        }
        seenPaths.insert(normalizedPath);

        const QString outputPath = QDir(extractionRoot).filePath(normalizedPath);
        const QString absoluteOutput = QDir::cleanPath(QFileInfo(outputPath).absoluteFilePath());
        if (!absoluteOutput.startsWith(extractionRoot + QLatin1Char('/'))) {
            failure = QStringLiteral("An archive path resolves outside the extraction directory.");
            break;
        }

        if (fileType == AE_IFDIR) {
            if (!QDir().mkpath(outputPath)) {
                failure = QStringLiteral("Could not create extracted directory: %1").arg(relativePath);
                break;
            }
            archive_read_data_skip(reader);
            continue;
        }

        const qint64 declaredSize = archive_entry_size(entry);
        if (declaredSize < 0 || declaredSize > MaximumExtractedBytes
            || totalWritten > MaximumExtractedBytes - declaredSize) {
            failure = QStringLiteral("The archive contains a file with an invalid or excessive size.");
            break;
        }

        if (!QDir().mkpath(QFileInfo(outputPath).absolutePath())) {
            failure = QStringLiteral("Could not create a parent directory for: %1").arg(relativePath);
            break;
        }

        QSaveFile output(outputPath);
        if (!output.open(QIODevice::WriteOnly)) {
            failure = QStringLiteral("Could not create extracted file %1: %2")
                          .arg(relativePath, output.errorString());
            break;
        }

        if (!writeEntryData(reader, output, declaredSize, &totalWritten, &failure)) {
            output.cancelWriting();
            break;
        }

        if (!output.commit()) {
            failure = QStringLiteral("Could not finalize extracted file %1: %2")
                          .arg(relativePath, output.errorString());
            break;
        }

        if (chooseProgram && normalizedPath.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive))
            windowsPrograms.append(normalizedPath);
        if (!chooseProgram && normalizedPath == expectedExecutable)
            exactExecutablePath = normalizedPath;
        // Projects change the capitalisation of their release files between
        // versions (Ghostship.appimage became ghostship.appimage), so the file
        // name is matched without case. It must still be the only match.
        if (!chooseProgram && QFileInfo(normalizedPath).fileName().compare(
                QFileInfo(expectedExecutable).fileName(), Qt::CaseInsensitive) == 0)
            executableNameMatches.append(normalizedPath);

        // Do not preserve setuid/setgid/sticky bits or world-writable mode.
        QFile::Permissions permissions = QFile::ReadOwner | QFile::WriteOwner
            | QFile::ReadGroup | QFile::ReadOther;
        // Execute bits as stored in the archive (0100 owner, 0010 group,
        // 0001 others); Windows has no names for them.
        const auto archiveMode = archive_entry_perm(entry);
        if (archiveMode & 0100)
            permissions |= QFile::ExeOwner;
        if (archiveMode & 0010)
            permissions |= QFile::ExeGroup;
        if (archiveMode & 0001)
            permissions |= QFile::ExeOther;
        QFile::setPermissions(outputPath, permissions);
    }

    if (failure.isEmpty() && status != ARCHIVE_EOF)
        failure = archiveError(reader, QStringLiteral("The archive could not be read completely."));

    // Links as copies of what they point at; a link to a link follows
    // once that one is copied, so a few passes settle chains. A link to a
    // folder (a compiler's sysroot/lib -> usr/lib) becomes a copy of the
    // folder, made once the links inside that folder are settled; if some
    // never are (they point at nothing), it is copied without them.
    bool copyFoldersAnyway = false;
    for (int pass = 0; failure.isEmpty() && !links.isEmpty() && pass < 12; ++pass) {
        QList<QPair<QString, QString>> waiting;
        bool foldersWaiting = false;
        for (const auto &link : std::as_const(links)) {
            const QString source = QDir(extractionRoot).filePath(link.second);
            const QString destination = QDir(extractionRoot).filePath(link.first);
            const QFileInfo sourceInfo(source);
            if (!sourceInfo.exists()) {
                waiting.append(link);
                continue;
            }
            const bool inside = !sourceInfo.isSymLink()
                && QFileInfo(sourceInfo.canonicalFilePath()).absoluteFilePath().startsWith(extractionRoot + QLatin1Char('/'));
            if (inside && sourceInfo.isDir()) {
                // Never a folder into itself, or one that holds it.
                const QString from = link.second + QLatin1Char('/');
                const QString to = link.first + QLatin1Char('/');
                if (to.startsWith(from) || from.startsWith(to) || QFileInfo::exists(destination)) {
                    qCInfo(lcLauncher).noquote() << "Left out a link to a folder that holds it:" << link.first;
                    continue;
                }
                bool unsettled = false;
                for (const auto &other : std::as_const(links)) {
                    if (other.first.startsWith(from)
                        && !QFileInfo::exists(QDir(extractionRoot).filePath(other.first)))
                        unsettled = true;
                }
                if (unsettled && !copyFoldersAnyway) {
                    waiting.append(link);
                    foldersWaiting = true;
                    continue;
                }
                QDirIterator files(source, QDir::Files | QDir::Hidden | QDir::System | QDir::NoSymLinks,
                                   QDirIterator::Subdirectories);
                while (failure.isEmpty() && files.hasNext()) {
                    const QFileInfo file(files.next());
                    const QString copy = QDir(destination).filePath(QDir(source).relativeFilePath(file.filePath()));
                    if (totalWritten > MaximumExtractedBytes - file.size()) {
                        failure = QStringLiteral("The archive contains a file with an invalid or excessive size.");
                    } else if (!QDir().mkpath(QFileInfo(copy).absolutePath()) || !QFile::copy(file.filePath(), copy)) {
                        failure = QStringLiteral("Could not create extracted file %1").arg(link.first);
                    } else {
                        totalWritten += file.size();
                        QFile::setPermissions(copy, file.permissions());
                    }
                }
                // Empty folders too, so the copy has the same layout.
                QDirIterator folders(source, QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
                                     QDirIterator::Subdirectories);
                while (failure.isEmpty() && folders.hasNext())
                    QDir().mkpath(QDir(destination).filePath(QDir(source).relativeFilePath(folders.next())));
                if (failure.isEmpty() && !QDir().mkpath(destination))
                    failure = QStringLiteral("Could not create extracted file %1").arg(link.first);
                if (!failure.isEmpty())
                    break;
                continue;
            }
            if (!inside || !sourceInfo.isFile()) {
                qCInfo(lcLauncher).noquote() << "Left out a link to something that isn't a file:" << link.first;
                continue;
            }
            if (totalWritten > MaximumExtractedBytes - sourceInfo.size()) {
                failure = QStringLiteral("The archive contains a file with an invalid or excessive size.");
                break;
            }
            if (!QDir().mkpath(QFileInfo(destination).absolutePath()) || !QFile::copy(source, destination)) {
                failure = QStringLiteral("Could not create extracted file %1").arg(link.first);
                break;
            }
            totalWritten += sourceInfo.size();
            QFile::setPermissions(destination, QFile::permissions(source));
            if (!chooseProgram && link.first == expectedExecutable)
                exactExecutablePath = link.first;
            if (!chooseProgram && QFileInfo(link.first).fileName().compare(
                    QFileInfo(expectedExecutable).fileName(), Qt::CaseInsensitive) == 0)
                executableNameMatches.append(link.first);
            if (chooseProgram && link.first.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive))
                windowsPrograms.append(link.first);
        }
        if (waiting.size() == links.size()) {
            // Nothing more resolves: folders still waiting on links that
            // point at nothing are copied without them, once.
            if (!foldersWaiting || copyFoldersAnyway)
                break;
            copyFoldersAnyway = true;
        }
        links = waiting;
    }
    for (const auto &link : std::as_const(links)) {
        if (!QFileInfo::exists(QDir(extractionRoot).filePath(link.first)))
            qCInfo(lcLauncher).noquote() << "Left out a link to a file the download doesn't have:" << link.first;
    }

    archive_read_close(reader);
    archive_read_free(reader);

    // Some Linux releases are ZIP wrappers around a TAR.GZ package.
    // Only unwrap this single supported nesting level.
    if (failure.isEmpty() && !chooseProgram && exactExecutablePath.isEmpty()
        && executableNameMatches.isEmpty()
        && QFileInfo(archivePath).suffix().compare(QStringLiteral("zip"), Qt::CaseInsensitive) == 0) {
        QStringList nestedArchives;
        QDirIterator iterator(extractionRoot, QDir::Files, QDirIterator::Subdirectories);
        while (iterator.hasNext()) {
            const QFileInfo candidate(iterator.next());
            if (candidate.isSymLink())
                continue;
            const QString name = candidate.fileName().toLower();
            if (name.endsWith(QStringLiteral(".tar.gz"))
                || name.endsWith(QStringLiteral(".tgz")))
                nestedArchives.append(candidate.absoluteFilePath());
        }

        if (nestedArchives.size() == 1) {
            const QString nestedDestination = QDir(canonicalParent).filePath(
                QStringLiteral(".recompstation-nested-%1").arg(
                    QUuid::createUuid().toString(QUuid::WithoutBraces)));
            Result nestedResult = extractArchive(
                nestedArchives.constFirst(), nestedDestination, expectedExecutable);
            if (nestedResult.success) {
                const QString nestedExecutableRelative =
                    QDir(nestedResult.extractedDirectory).relativeFilePath(nestedResult.executablePath);
                QDir(extractionRoot).removeRecursively();
                if (QDir().rename(nestedResult.extractedDirectory, extractionRoot)) {
                    nestedResult.extractedDirectory = extractionRoot;
                    nestedResult.executablePath = QDir(extractionRoot).filePath(nestedExecutableRelative);
                    return nestedResult;
                }
                QDir(nestedResult.extractedDirectory).removeRecursively();
                failure = QStringLiteral("The nested launcher package was extracted, but could not be moved into the requested installation directory.");
            } else {
                failure = QStringLiteral("The ZIP contains a nested TAR.GZ package, but it could not be installed: %1")
                              .arg(nestedResult.error);
            }
        } else if (nestedArchives.size() > 1) {
            failure = QStringLiteral("The ZIP contains multiple nested TAR.GZ packages; refusing to guess which one is the launcher.");
        }
    }

    QString selectedExecutablePath = exactExecutablePath;
    if (failure.isEmpty() && chooseProgram) {
        QString choiceError;
        selectedExecutablePath = chooseWindowsProgram(windowsPrograms, &choiceError);
        if (selectedExecutablePath.isEmpty())
            failure = choiceError;
    } else if (failure.isEmpty() && selectedExecutablePath.isEmpty()) {
        if (executableNameMatches.size() == 1) {
            selectedExecutablePath = executableNameMatches.constFirst();
        } else if (executableNameMatches.size() > 1) {
            failure = QStringLiteral("The archive contains multiple files named %1; refusing to guess which one is the launcher.")
                          .arg(QFileInfo(expectedExecutable).fileName());
        } else {
            failure = QStringLiteral("The archive does not contain the expected launcher executable: %1")
                          .arg(expectedExecutable);
        }
    }

    if (failure.isEmpty()) {
        const QString executablePath = QDir(extractionRoot).filePath(selectedExecutablePath);
        QFile::Permissions permissions = QFile::permissions(executablePath);
        permissions |= QFile::ExeOwner;
        if (!QFile::setPermissions(executablePath, permissions))
            failure = QStringLiteral("Could not mark the launcher executable as executable.");
        else {
            result.success = true;
            result.extractedDirectory = extractionRoot;
            result.executablePath = executablePath;
        }
    }

    if (!failure.isEmpty()) {
        QDir(extractionRoot).removeRecursively();
        result.error = failure;
    }

    return result;
}


ArchiveExtractor::Result ArchiveExtractor::extractTarArchive(
    const QString &archivePath,
    const QString &destinationDirectory,
    const QString &expectedExecutable
)
{
    return extractArchive(archivePath, destinationDirectory, expectedExecutable);
}

ArchiveExtractor::Result ArchiveExtractor::stageExecutable(
    const QString &programPath,
    const QString &destinationDirectory,
    const QString &expectedExecutable
)
{
    Result result;
    const QFileInfo sourceInfo(programPath);
    // The name it gets keeps the download's kind: a .exe stays a .exe.
    const bool windowsProgram = expectedExecutable.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive);
    if (!sourceInfo.isFile() || !sourceInfo.isReadable()
        || windowsProgram != sourceInfo.fileName().endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)) {
        result.error = QStringLiteral("The downloaded program is missing, unreadable, or not the kind of program the catalog names.");
        return result;
    }
    return stageAppImage(programPath, destinationDirectory, expectedExecutable, false);
}

ArchiveExtractor::Result ArchiveExtractor::stageAppImage(
    const QString &appImagePath,
    const QString &destinationDirectory,
    const QString &expectedExecutable
)
{
    return stageAppImage(appImagePath, destinationDirectory, expectedExecutable, true);
}

ArchiveExtractor::Result ArchiveExtractor::stageAppImage(
    const QString &appImagePath,
    const QString &destinationDirectory,
    const QString &expectedExecutable,
    bool appImage
)
{
    Result result;
    const QFileInfo sourceInfo(appImagePath);
    if (!sourceInfo.isFile() || !sourceInfo.isReadable()
        || (appImage && sourceInfo.suffix().compare(QStringLiteral("AppImage"), Qt::CaseInsensitive) != 0)) {
        result.error = QStringLiteral("The staged AppImage is missing, unreadable, or does not have an .AppImage extension.");
        return result;
    }

    if (!isSafeRelativePath(expectedExecutable)
        || QFileInfo(expectedExecutable).fileName() != expectedExecutable) {
        result.error = QStringLiteral("A standalone program must use a safe filename without directory components.");
        return result;
    }

    const QFileInfo destinationInfo(destinationDirectory);
    if (destinationInfo.exists()) {
        result.error = QStringLiteral("The installation staging destination already exists; refusing to overwrite it.");
        return result;
    }

    const QString parentPath = QFileInfo(destinationDirectory).absolutePath();
    if (!QDir().mkpath(parentPath)) {
        result.error = QStringLiteral("Could not create the AppImage staging parent directory.");
        return result;
    }
    const QString canonicalParent = QFileInfo(parentPath).canonicalFilePath();
    if (canonicalParent.isEmpty()) {
        result.error = QStringLiteral("Could not resolve the AppImage staging parent directory.");
        return result;
    }

    const QString stagingRoot = QDir(canonicalParent).filePath(QFileInfo(destinationDirectory).fileName());
    if (!QDir().mkdir(stagingRoot)) {
        result.error = QStringLiteral("Could not create a new AppImage staging directory.");
        return result;
    }
    const QString canonicalRoot = QFileInfo(stagingRoot).canonicalFilePath();
    if (canonicalRoot.isEmpty() || canonicalRoot != stagingRoot) {
        QDir(stagingRoot).removeRecursively();
        result.error = QStringLiteral("The AppImage staging directory resolves through an unexpected filesystem path.");
        return result;
    }

    const QString executablePath = QDir(canonicalRoot).filePath(expectedExecutable);
    if (!QFile::copy(appImagePath, executablePath)) {
        QDir(canonicalRoot).removeRecursively();
        result.error = QStringLiteral("Could not copy the standalone AppImage into its staging directory.");
        return result;
    }

    QFile::Permissions permissions = QFile::permissions(executablePath);
    permissions |= QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner;
    if (!QFile::setPermissions(executablePath, permissions)) {
        QDir(canonicalRoot).removeRecursively();
        result.error = QStringLiteral("Could not mark the AppImage as executable.");
        return result;
    }

    result.success = true;
    result.extractedDirectory = canonicalRoot;
    result.executablePath = executablePath;
    return result;
}

bool ArchiveExtractor::isSafeRelativePath(const QString &path)
{
    if (path.isEmpty() || path.startsWith(QLatin1Char('/'))
        || path.contains(QLatin1Char('\\')) || path.contains(QChar::Null))
        return false;

    static const QRegularExpression drivePrefix(QStringLiteral("^[A-Za-z]:"));
    if (drivePrefix.match(path).hasMatch())
        return false;

    const QStringList components = path.split(QLatin1Char('/'), Qt::KeepEmptyParts);
    for (const QString &component : components) {
        if (component == QStringLiteral(".."))
            return false;
    }

    return true;
}

QString ArchiveExtractor::chooseWindowsProgram(const QStringList &relativePaths, QString *error)
{
    // Programs that come with a launcher but aren't it.
    static const QRegularExpression helper(
        QStringLiteral("^(unins.*|uninstall.*|setup.*|install.*|.*crashpad.*|.*crash_?handler.*|"
                       "crashreport.*|vc_?redist.*|vcredist.*|dxsetup.*|dxwebsetup.*|updater.*|"
                       "update\\.exe|.*_debug\\.exe|.*-debug\\.exe)$"),
        QRegularExpression::CaseInsensitiveOption);
    QStringList candidates;
    int shallowest = INT_MAX;
    for (const QString &path : relativePaths) {
        if (!path.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive) || !isSafeRelativePath(path))
            continue;
        if (helper.match(QFileInfo(path).fileName()).hasMatch())
            continue;
        const int depth = int(path.count(QLatin1Char('/')));
        if (depth < shallowest) {
            shallowest = depth;
            candidates.clear();
        }
        if (depth == shallowest)
            candidates.append(path);
    }
    if (candidates.size() == 1)
        return candidates.constFirst();
    if (error) {
        if (candidates.isEmpty())
            *error = QStringLiteral("The download has no Windows program (.exe) to start.");
        else
            *error = QStringLiteral("The download has several Windows programs (%1); the catalog needs to say which one is the launcher.")
                         .arg(candidates.mid(0, 4).join(QStringLiteral(", ")));
    }
    return {};
}
