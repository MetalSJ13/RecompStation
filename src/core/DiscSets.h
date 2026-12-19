#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// Games that come on several discs, found by their names.
//
// "Final Fantasy VII (USA) (Disc 2)" is disc 2 of "Final Fantasy VII (USA)":
// images of one system whose names differ only by their disc tag are one
// game, wherever they sit in the system's folder (each disc in its own
// folder, as separate archives unpack, or all together). The region and
// version stay in the name, so different releases stay different games.
// A .m3u playlist names its discs itself, for discs named some other way.
namespace DiscSets {

struct DiscTag {
    bool found = false;
    int number = 0;     // 1-based
    int total = 0;      // from "Disc 2 of 3"; 0 when the name doesn't say
    QString title;      // the name without the tag, e.g. "Final Fantasy VII (USA)"
};

// Reads a disc tag from a file or folder name (no extension):
// "(Disc 2)", "(Disc 2 of 3)", "[Disk 1]", "(CD2)", " - Disc 1", " Disc 1".
DiscTag parseDiscTag(const QString &name);

struct Disc {
    int number = 0;
    QString path;
};

struct Game {
    QString title;      // the game's name without any disc tag
    QString path;       // the image that stands for the game: its lowest disc
    QList<Disc> discs;  // in disc order; empty for a single-disc game
    int total = 0;      // discs the names say the game has (0: unknown)
};

// Groups a system's disc images (paths) into games. Images without a disc
// tag are games of their own. Two images claiming the same disc of a game
// (a .cue and a .chd of one disc) keep the first in path order.
QList<Game> group(const QStringList &paths);

// The discs a .m3u playlist lists, as absolute paths, in its order. Lines
// starting with '#' and blank lines are skipped; relative entries are read
// from the playlist's folder. Entries that don't exist are left out.
QStringList playlistEntries(const QString &playlistPath);

// The game a playlist describes: named after the playlist, its entries as
// discs 1, 2, 3 in order.
Game playlistGame(const QString &playlistPath, const QStringList &entries);

// A game's discs as stored with it in the library:
// {"total":3,"discs":[{"number":1,"path":"…"},…]}. Empty for a game without
// discs (single-disc games).
QString toJson(const Game &game);

// The track files a .cue sheet names (FILE "…" lines): plain names in the
// cue's own folder only.
QStringList cueTrackFiles(const QString &cuePath);

// What a disc image is missing to be played: the track files its .cue
// names that aren't beside it (their names), or, for a .bin or .img whose
// game's other discs are .cue sheets ("cueSiblings"), its own .cue
// (".cue"). Empty when it's complete.
QStringList missingParts(const QString &imagePath, bool cueSiblings = false);

} // namespace DiscSets
