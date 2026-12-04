#pragma once

#include <QString>
#include <QStringList>

// Unpacks a cartridge ROM that was placed in a library folder inside a .zip
// or .7z archive, so launchers (which read the ROM file itself) can use it.
//
// The ROM is written next to the archive under its own file name. The
// archive goes to the system trash (recoverable) only when the ROM was its
// only file and the written size matches the archive's record; archives with
// other files (a readme, several ROMs) are kept. Existing files are never
// replaced.
//
// Disc games (PS1) come as .zip/.7z archives too, one per disc. Each is
// unpacked into a folder named after the game without its disc tag
// ("Final Fantasy VII (USA)"), so all of a game's discs end up together;
// the .cue sheets and their .bin tracks keep their names, so each sheet
// still finds its tracks. The archive then goes to the trash the same way.
class RomArchiveUnpacker
{
public:
    enum class Outcome {
        Unpacked,          // ROM written, archive removed
        UnpackedKept,      // ROM written, archive kept (it holds other files)
        AlreadyUnpacked,   // a file with the ROM's name is already there
        NoRom,             // no ROM for this system inside
        SeveralRoms,       // more than one ROM: left for Add games to sort out
        Failed             // unreadable archive, write error, size mismatch
    };

    // Largest ROM accepted (N64 ROMs top out at 64 MiB; this leaves room).
    // The largest cartridge (3DS cards hold up to 8 GB) or single-image
    // disc (a dual-layer Wii disc, about 7.96 GiB).
    static constexpr qint64 MaximumRomSize = 8LL * 1024 * 1024 * 1024;

    // Largest disc file accepted (a PS2 DVD image is up to about 8.5 GB).
    static constexpr qint64 MaximumDiscFileSize = 10LL * 1024 * 1024 * 1024;

    static bool isArchive(const QString &path);

    // Unpacks a disc game's archive (see above). `discExtensions` are the
    // system's image types plus their companions (.bin tracks, .sbi).
    // `folder` receives the game's folder. Unpacked: everything written
    // (or already there, same size) and the archive in the trash;
    // UnpackedKept: written, archive kept (other files, or the trash
    // refused it); NoRom: no disc image inside.
    static Outcome unpackDisc(const QString &archivePath, const QStringList &discExtensions,
                              QString *folder = nullptr, QString *error = nullptr);

    // Moves an unpacked archive to the system trash. Tests replace it so
    // nothing lands in the trash of the machine running them.
    using ArchiveDisposer = bool (*)(const QString &path);
    static void setArchiveDisposer(ArchiveDisposer disposer);
    static bool disposeOfArchive(const QString &path);

    // `romExtensions` are lower-case extensions without the dot, e.g. the
    // library scanner's list for the system whose folder holds the archive.
    // `unpackedPath` receives the ROM's path for Unpacked, UnpackedKept and
    // AlreadyUnpacked.
    static Outcome unpack(const QString &archivePath, const QStringList &romExtensions,
                          QString *unpackedPath = nullptr, QString *error = nullptr);
};
