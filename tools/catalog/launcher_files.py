#!/usr/bin/env python3
"""Lists the files launchers made, to find where each one keeps its saves.

For every launcher RecompStation installed, it lists the files the launcher
made in its own folder (the files that came in the download are left out),
and, for folder names given on the command line, the files in that folder
of ~/.local/share (where some launchers keep their data instead).

Only names, sizes and dates are written: no file is opened. Paths are
written relative to each folder, so your home folder's name isn't in the
output.

    python3 launcher_files.py                    # launcher folders only
    python3 launcher_files.py SonicColorsRecomp halo-linux mario-kart-7
    python3 launcher_files.py --limit 0 ...      # no limit per folder

Writes launcher_files.csv in the current folder.
"""
import csv
import datetime
import os
import sys

DATA = os.path.expanduser("~/.local/share/RecompStation/RecompStation")
SHARE = os.path.expanduser("~/.local/share")
MARKERS = {".recompstation-managed", ".recompstation-install", ".recompstation-files",
           ".recompstation-release", ".recompstation-launch.json", ".recompstation-flatpak",
           ".recompstation-placed", ".recompstation-first-start-done"}
LIMIT = 100000  # files per folder (--limit N changes it; 0 = no limit)


def readable(name):
    """A file name that isn't valid UTF-8 (some Windows launchers under Wine
    write those) is written with its odd bytes as \\xNN."""
    return name.encode("utf-8", "surrogateescape").decode("utf-8", "backslashreplace")


def walk(root):
    for folder, dirs, files in os.walk(root, followlinks=False):
        dirs.sort()
        for name in sorted(files):
            path = os.path.join(folder, name)
            if os.path.islink(path):
                continue
            yield os.path.relpath(path, root), path


def packaged(install):
    try:
        with open(os.path.join(install, ".recompstation-files"), encoding="utf-8") as listing:
            return {line.rstrip("\n") for line in listing if line.strip()}
    except OSError:
        return None


def rows_for(kind, name, root, skip):
    count = 0
    for relative, path in walk(root):
        if relative in MARKERS or (skip is not None and relative in skip):
            continue
        try:
            info = os.stat(path)
        except OSError:
            continue
        count += 1
        if LIMIT and count > LIMIT:
            yield [kind, name, "(more files not listed)", "", ""]
            return
        yield [kind, name, readable(relative), info.st_size,
               datetime.datetime.fromtimestamp(info.st_mtime).strftime("%Y-%m-%d %H:%M")]


def main():
    global LIMIT
    names = sys.argv[1:]
    if names[:1] == ["--limit"] and len(names) > 1 and names[1].isdigit():
        LIMIT = int(names[1])
        names = names[2:]
    out = []
    launchers = os.path.join(DATA, "launchers")
    if os.path.isdir(launchers):
        for name in sorted(os.listdir(launchers)):
            install = os.path.join(launchers, name)
            if os.path.isdir(install) and not os.path.islink(install):
                out.extend(rows_for("launcher", name, install, packaged(install)))
    for name in names:
        folder = os.path.join(SHARE, name)
        if "/" in name or name.startswith(".") or not os.path.isdir(folder):
            print("Skipped (not a folder in ~/.local/share):", name)
            continue
        out.extend(rows_for("share", name, folder, None))
    with open("launcher_files.csv", "w", newline="", encoding="utf-8") as handle:
        writer = csv.writer(handle)
        writer.writerow(["where", "folder", "file", "bytes", "modified"])
        writer.writerows(out)
    print("Wrote launcher_files.csv:", len(out), "files")


if __name__ == "__main__":
    main()
