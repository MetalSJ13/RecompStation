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

    // True when the file is the retail GBA BIOS.
    static bool isGbaBios(const QString &path);

    // The first GBA BIOS in the folder or its subfolders (in name order),
    // or "" when there is none. Only files of exactly 16 KB are read, and
    // each one only once while its size and modification time stay the same.
    static QString findGbaBios(const QString &folder);
};
