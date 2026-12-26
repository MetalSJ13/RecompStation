#include "RomArchiveUnpacker.h"

#include "DiscSets.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStorageInfo>

#include <algorithm>

#include <archive.h>
#include <archive_entry.h>

namespace {

constexpr int MaximumEntries = 200;

struct ArchiveReader {
    archive *handle = archive_read_new();
    ArchiveReader()
    {
        archive_read_support_filter_all(handle);
        archive_read_support_format_zip(handle);
        archive_read_support_format_7zip(handle);
    }
    ~ArchiveReader() { archive_read_free(handle); }
    bool open(const QString &path)
    {
        return archive_read_open_filename(handle, QFile::encodeName(path).constData(),
                                          64 * 1024) == ARCHIVE_OK;
    }
};

// The plain file name of an entry, or empty when it is not a usable name.
QString entryFileName(archive_entry *entry)
{
    const QString name = QFileInfo(QString::fromUtf8(archive_entry_pathname(entry))).fileName();
    if (name.isEmpty() || name.startsWith(QLatin1Char('.')))
        return {};
    return name;
}

bool moveToTrash(const QString &path)
{
    return QFile::moveToTrash(path);
}

RomArchiveUnpacker::ArchiveDisposer s_disposer = &moveToTrash;

// Writes the current entry's data to `destination` through a .part file,
// then renames it. False (and nothing left behind) on any failure, or when
// the written size differs from `expectedSize` (when known).
bool writeEntry(archive *handle, const QString &destination, qint64 expectedSize, qint64 limit)
{
    const QString partial = destination + QStringLiteral(".part");
    QFile out(partial);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    static constexpr qint64 BufferSize = 1024 * 1024;
    QByteArray buffer(BufferSize, Qt::Uninitialized);
    qint64 written = 0;
    bool ok = true;
    for (;;) {
        const la_ssize_t count = archive_read_data(handle, buffer.data(), BufferSize);
        if (count == 0)
            break;
        if (count < 0 || out.write(buffer.constData(), count) != count) {
            ok = false;
            break;
        }
        written += count;
        if (written > limit) {
            ok = false;
            break;
        }
    }
    ok = out.flush() && ok;
    out.close();
    if (ok && expectedSize >= 0 && written != expectedSize)
        ok = false;
    if (!ok || !QFile::rename(partial, destination)) {
        QFile::remove(partial);
        return false;
    }
    return true;
}

} // namespace

void RomArchiveUnpacker::setArchiveDisposer(ArchiveDisposer disposer)
{
    s_disposer = disposer ? disposer : &moveToTrash;
}

bool RomArchiveUnpacker::disposeOfArchive(const QString &path)
{
    return s_disposer(path);
}

bool RomArchiveUnpacker::isArchive(const QString &path)
{
    const QString extension = QFileInfo(path).suffix().toLower();
    return extension == QStringLiteral("zip") || extension == QStringLiteral("7z");
}

RomArchiveUnpacker::Outcome RomArchiveUnpacker::unpack(const QString &archivePath,
                                                       const QStringList &romExtensions,
                                                       QString *unpackedPath, QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return Outcome::Failed;
    };

    // First pass: find the ROM and count the archive's other files.
    QString romName;
    qint64 romSize = -1;
    int romCount = 0;
    int otherFiles = 0;
    {
        ArchiveReader reader;
        if (!reader.open(archivePath))
            return fail(QStringLiteral("could not open the archive"));
        archive_entry *entry = nullptr;
        int scanned = 0;
        int status = ARCHIVE_OK;
        while ((status = archive_read_next_header(reader.handle, &entry)) == ARCHIVE_OK) {
            if (++scanned > MaximumEntries)
                return fail(QStringLiteral("the archive has too many entries"));
            if (archive_entry_filetype(entry) == AE_IFDIR) {
                archive_read_data_skip(reader.handle);
                continue;
            }
            const QString name = entryFileName(entry);
            const bool regular = archive_entry_filetype(entry) == AE_IFREG;
            if (regular && !name.isEmpty()
                && romExtensions.contains(QFileInfo(name).suffix().toLower())) {
                ++romCount;
                romName = name;
                romSize = archive_entry_size_is_set(entry) ? archive_entry_size(entry) : -1;
            } else {
                ++otherFiles;
            }
            archive_read_data_skip(reader.handle);
        }
        if (status != ARCHIVE_EOF)
            return fail(QStringLiteral("could not read the archive"));
    }
    if (romCount == 0)
        return Outcome::NoRom;
    if (romCount > 1)
        return Outcome::SeveralRoms;
    if (romSize > MaximumRomSize)
        return fail(QStringLiteral("the ROM inside is larger than any cartridge"));

    const QString destination = QFileInfo(archivePath).absoluteDir().filePath(romName);
    if (unpackedPath)
        *unpackedPath = destination;
    if (QFileInfo::exists(destination))
        return Outcome::AlreadyUnpacked;
    // Disc images (GameCube, Wii) are gigabytes: leave the archive alone
    // when the drive can't hold the unpacked file and some room to spare.
    {
        const QStorageInfo drive(QFileInfo(archivePath).absolutePath());
        constexpr qint64 Spare = 256LL * 1024 * 1024;
        if (drive.isValid() && romSize > 0 && drive.bytesAvailable() >= 0
            && drive.bytesAvailable() < romSize + Spare)
            return fail(QStringLiteral("there isn't enough free space to unpack it"));
    }

    // Second pass: write the ROM to a temporary name, check it, then rename.
    const QString partial = destination + QStringLiteral(".part");
    qint64 written = 0;
    bool ok = false;
    {
        ArchiveReader reader;
        if (!reader.open(archivePath))
            return fail(QStringLiteral("could not open the archive"));
        archive_entry *entry = nullptr;
        while (archive_read_next_header(reader.handle, &entry) == ARCHIVE_OK) {
            if (archive_entry_filetype(entry) != AE_IFREG || entryFileName(entry) != romName) {
                archive_read_data_skip(reader.handle);
                continue;
            }
            QFile out(partial);
            if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
                return fail(QStringLiteral("could not write next to the archive"));
            char buffer[256 * 1024];
            ok = true;
            for (;;) {
                const la_ssize_t count = archive_read_data(reader.handle, buffer, sizeof(buffer));
                if (count == 0)
                    break;
                if (count < 0 || out.write(buffer, count) != count) {
                    ok = false;
                    break;
                }
                written += count;
                if (written > MaximumRomSize) {
                    ok = false;
                    break;
                }
            }
            ok = out.flush() && ok;
            out.close();
            break;
        }
    }
    if (ok && romSize >= 0 && written != romSize)
        ok = false;
    if (!ok || !QFile::rename(partial, destination)) {
        QFile::remove(partial);
        return fail(QStringLiteral("could not unpack the ROM"));
    }

    // The archive held only this ROM, now safely on disk: move it to the
    // trash so the library does not keep two copies, and it can be restored.
    if (otherFiles == 0) {
        if (!disposeOfArchive(archivePath)) {
            if (error)
                *error = QStringLiteral("the ROM was unpacked but the archive could not be moved to the trash");
            return Outcome::UnpackedKept;
        }
        return Outcome::Unpacked;
    }
    return Outcome::UnpackedKept;
}

RomArchiveUnpacker::Outcome RomArchiveUnpacker::unpackDisc(const QString &archivePath,
                                                           const QStringList &discExtensions,
                                                           QString *folder, QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return Outcome::Failed;
    };
    static const QStringList imageTypes{QStringLiteral("cue"), QStringLiteral("chd"),
                                        QStringLiteral("iso"), QStringLiteral("pbp"),
                                        QStringLiteral("img"), QStringLiteral("bin"),
                                        QStringLiteral("gcm"), QStringLiteral("rvz"),
                                        QStringLiteral("wia"), QStringLiteral("ciso"),
                                        QStringLiteral("gcz"), QStringLiteral("wbfs"),
                                        QStringLiteral("xiso")};

    // First pass: which files to write, and whether anything else is inside.
    struct Wanted { QString name; qint64 size; };
    QList<Wanted> wanted;
    QString imageName;
    int otherFiles = 0;
    {
        ArchiveReader reader;
        if (!reader.open(archivePath))
            return fail(QStringLiteral("could not open the archive"));
        archive_entry *entry = nullptr;
        int scanned = 0;
        int status = ARCHIVE_OK;
        while ((status = archive_read_next_header(reader.handle, &entry)) == ARCHIVE_OK) {
            if (++scanned > MaximumEntries)
                return fail(QStringLiteral("the archive has too many entries"));
            if (archive_entry_filetype(entry) == AE_IFDIR) {
                archive_read_data_skip(reader.handle);
                continue;
            }
            const QString name = entryFileName(entry);
            const QString extension = QFileInfo(name).suffix().toLower();
            if (archive_entry_filetype(entry) == AE_IFREG && !name.isEmpty()
                && discExtensions.contains(extension)) {
                const qint64 size = archive_entry_size_is_set(entry) ? archive_entry_size(entry) : -1;
                if (size > MaximumDiscFileSize)
                    return fail(QStringLiteral("a file inside is larger than any disc"));
                const bool duplicate = std::any_of(wanted.cbegin(), wanted.cend(), [&](const Wanted &w) {
                    return w.name.compare(name, Qt::CaseInsensitive) == 0;
                });
                if (duplicate)
                    return fail(QStringLiteral("two files inside have the same name"));
                wanted.append({name, size});
                // The image that names the disc: a .cue sheet before its tracks.
                if (imageTypes.contains(extension)
                    && (imageName.isEmpty() || extension == QStringLiteral("cue")))
                    imageName = name;
            } else {
                ++otherFiles;
            }
            archive_read_data_skip(reader.handle);
        }
        if (status != ARCHIVE_EOF)
            return fail(QStringLiteral("could not read the archive"));
    }
    if (imageName.isEmpty())
        return Outcome::NoRom;

    // The game's folder: the disc's name without its tag, beside the archive.
    // The archive's own name is the fallback when the image has no tag.
    DiscSets::DiscTag tag = DiscSets::parseDiscTag(QFileInfo(imageName).completeBaseName());
    if (!tag.found)
        tag = DiscSets::parseDiscTag(QFileInfo(archivePath).completeBaseName());
    QString gameName = tag.found ? tag.title : QFileInfo(imageName).completeBaseName().trimmed();
    static const QRegularExpression unsafe(QStringLiteral(R"([<>:"/\\|?*\x00-\x1f])"));
    gameName.replace(unsafe, QStringLiteral("_"));
    while (gameName.endsWith(QLatin1Char('.')) || gameName.endsWith(QLatin1Char(' ')))
        gameName.chop(1);
    if (gameName.isEmpty())
        gameName = QFileInfo(archivePath).completeBaseName();
    const QDir parent = QFileInfo(archivePath).absoluteDir();
    const QString target = parent.filePath(gameName);
    if (folder)
        *folder = target;
    if (!QDir().mkpath(target))
        return fail(QStringLiteral("could not create the game's folder"));

    // Files already there with the right size count as unpacked (an earlier
    // run was interrupted after them); a different file of that name is
    // never replaced.
    QList<Wanted> toWrite;
    for (const Wanted &file : std::as_const(wanted)) {
        const QFileInfo existing(QDir(target).filePath(file.name));
        if (!existing.exists()) {
            toWrite.append(file);
            continue;
        }
        if (file.size < 0 || existing.size() != file.size)
            return fail(QStringLiteral("a different %1 is already in %2").arg(file.name, gameName));
    }

    // Room for it: a GameCube, Wii or Xbox disc runs to gigabytes.
    qint64 needed = 0;
    for (const Wanted &file : std::as_const(toWrite))
        needed += qMax<qint64>(file.size, 0);
    const QStorageInfo drive(parent.absolutePath());
    constexpr qint64 Spare = 256LL * 1024 * 1024;
    if (drive.isValid() && needed > 0 && drive.bytesAvailable() >= 0
        && drive.bytesAvailable() < needed + Spare)
        return fail(QStringLiteral("there isn't enough free space to unpack it"));

    // Second pass: write what is missing.
    if (!toWrite.isEmpty()) {
        ArchiveReader reader;
        if (!reader.open(archivePath))
            return fail(QStringLiteral("could not open the archive"));
        archive_entry *entry = nullptr;
        int status = ARCHIVE_OK;
        int done = 0;
        while ((status = archive_read_next_header(reader.handle, &entry)) == ARCHIVE_OK) {
            const QString name = archive_entry_filetype(entry) == AE_IFREG ? entryFileName(entry) : QString();
            const auto match = std::find_if(toWrite.cbegin(), toWrite.cend(), [&](const Wanted &w) {
                return w.name == name;
            });
            if (match == toWrite.cend()) {
                archive_read_data_skip(reader.handle);
                continue;
            }
            if (!writeEntry(reader.handle, QDir(target).filePath(name), match->size, MaximumDiscFileSize))
                return fail(QStringLiteral("could not unpack %1").arg(name));
            ++done;
        }
        if (status != ARCHIVE_EOF || done != toWrite.size())
            return fail(QStringLiteral("could not read the whole archive"));
    }

    if (otherFiles > 0)
        return Outcome::UnpackedKept;
    if (!disposeOfArchive(archivePath)) {
        if (error)
            *error = QStringLiteral("the disc was unpacked but the archive could not be moved to the trash");
        return Outcome::UnpackedKept;
    }
    return Outcome::Unpacked;
}
