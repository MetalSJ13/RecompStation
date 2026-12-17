#pragma once

#include <QString>

// Finds the player's own BIOS files in their library. A file counts by its
// contents, whatever it is called, so "gba_bios.bin", "GBA BIOS.bin" or
// "bios.gba" all work. RecompStation never supplies a BIOS.
class BiosLocator
{
public:
    // The size and SHA-1 every GBA launcher checks: the retail BIOS.
    static constexpr qint64 kGbaBiosSize = 16 * 1024;
    static const char *const kGbaBiosSha1;

    // The size and SHA-256 psxrecomp launchers pin: SCPH-1001 (USA).
    static constexpr qint64 kPs1BiosSize = 512 * 1024;
    static const char *const kPs1BiosSha256;

    // Systems with a known BIOS: "gba" and "ps1".
    static bool knowsSystem(const QString &system);
    // The library folder a system's BIOS is looked for in ("GBA", "PS1"),
    // and the name players know it by ("GBA BIOS", "PS1 BIOS").
    static QString libraryFolder(const QString &system);
    static QString displayName(const QString &system);

    // True when the file is that system's BIOS.
    static bool isBios(const QString &system, const QString &path);
    static bool isGbaBios(const QString &path) { return isBios(QStringLiteral("gba"), path); }

    // The first GBA BIOS in the folder or its subfolders (in name order),
    // or "" when there is none. Only files of exactly 16 KB are read, and
    // each one only once while its size and modification time stay the same.
    static QString findBios(const QString &system, const QString &folder);
    static QString findGbaBios(const QString &folder) { return findBios(QStringLiteral("gba"), folder); }
};
