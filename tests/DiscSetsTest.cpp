#include <QtTest>

#include "core/DiscSets.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

class DiscSetsTest : public QObject
{
    Q_OBJECT

private slots:
    void readsDiscTags()
    {
        struct Case { const char *name; bool found; int number; int total; const char *title; };
        const Case cases[] = {
            {"Final Fantasy VII (USA) (Disc 2)", true, 2, 0, "Final Fantasy VII (USA)"},
            {"Final Fantasy VII (USA) (Disc 2 of 3)", true, 2, 3, "Final Fantasy VII (USA)"},
            {"Xenogears (USA) (Disc 1) (Rev 1)", true, 1, 0, "Xenogears (USA) (Rev 1)"},
            {"Game [Disk 1]", true, 1, 0, "Game"},
            {"Game (CD2)", true, 2, 0, "Game"},
            {"Game - Disc 1", true, 1, 0, "Game"},
            {"Game Disc 3", true, 3, 0, "Game"},
            // Names that only look like tags are not discs.
            {"Discworld (USA)", false, 0, 0, ""},
            {"Disc Golf (USA)", false, 0, 0, ""},
            {"CD Man", false, 0, 0, ""},
            {"Crash Bandicoot (USA)", false, 0, 0, ""},
        };
        for (const Case &c : cases) {
            const DiscSets::DiscTag tag = DiscSets::parseDiscTag(QString::fromUtf8(c.name));
            QCOMPARE(tag.found, c.found);
            if (!c.found)
                continue;
            QCOMPARE(tag.number, c.number);
            QCOMPARE(tag.total, c.total);
            QCOMPARE(tag.title, QString::fromUtf8(c.title));
        }
    }

    void groupsDiscsFromSeparateFolders()
    {
        // Three archives unpacked by hand: each disc in its own folder.
        const QStringList paths{
            "/ps1/Final Fantasy VII (USA) (Disc 3)/Final Fantasy VII (USA) (Disc 3).cue",
            "/ps1/Final Fantasy VII (USA) (Disc 1)/Final Fantasy VII (USA) (Disc 1).cue",
            "/ps1/Final Fantasy VII (USA) (Disc 2)/Final Fantasy VII (USA) (Disc 2).cue",
            "/ps1/Crash Bandicoot (USA)/Crash Bandicoot (USA).cue",
            // Another release of the same game stays its own game.
            "/ps1/Final Fantasy VII (Europe) (Disc 1).chd",
        };
        const QList<DiscSets::Game> games = DiscSets::group(paths);
        QCOMPARE(games.size(), 3);

        const auto find = [&](const QString &title) {
            for (const DiscSets::Game &game : games)
                if (game.title == title)
                    return game;
            return DiscSets::Game();
        };
        const DiscSets::Game ff7 = find("Final Fantasy VII (USA)");
        QCOMPARE(ff7.discs.size(), 3);
        QCOMPARE(ff7.discs.at(0).number, 1);
        QCOMPARE(ff7.discs.at(2).number, 3);
        QCOMPARE(ff7.path, paths.at(1));

        const DiscSets::Game crash = find("Crash Bandicoot (USA)");
        QVERIFY(crash.discs.isEmpty());
        QCOMPARE(crash.path, paths.at(3));
        QVERIFY(DiscSets::toJson(crash).isEmpty());

        QCOMPARE(find("Final Fantasy VII (Europe)").discs.size(), 1);
    }

    void keepsOneImagePerDiscAndRecordsTheTotal()
    {
        const QStringList paths{
            "/ps1/Valkyrie Profile (USA) (Disc 1 of 2).cue",
            "/ps1/Valkyrie Profile (USA) (Disc 1 of 2).chd",
        };
        const QList<DiscSets::Game> games = DiscSets::group(paths);
        QCOMPARE(games.size(), 1);
        QCOMPARE(games.first().discs.size(), 1);
        QCOMPARE(games.first().total, 2);

        const QJsonObject json = QJsonDocument::fromJson(DiscSets::toJson(games.first()).toUtf8()).object();
        QCOMPARE(json.value("total").toInt(), 2);
        QCOMPARE(json.value("discs").toArray().size(), 1);
    }

    void readsPlaylists()
    {
        QTemporaryDir directory;
        const auto touch = [&](const QString &name) {
            QFile file(directory.filePath(name));
            QVERIFY(QDir().mkpath(QFileInfo(file.fileName()).absolutePath()));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("x");
        };
        touch("discs/first.cue");
        touch("discs/second.cue");
        QFile playlist(directory.filePath("My Game.m3u"));
        QVERIFY(playlist.open(QIODevice::WriteOnly | QIODevice::Text));
        playlist.write("# my discs\ndiscs/first.cue\n\ndiscs/second.cue\ndiscs/missing.cue\n");
        playlist.close();

        const QStringList entries = DiscSets::playlistEntries(playlist.fileName());
        QCOMPARE(entries.size(), 2);
        QCOMPARE(entries.at(0), directory.filePath("discs/first.cue"));

        const DiscSets::Game game = DiscSets::playlistGame(playlist.fileName(), entries);
        QCOMPARE(game.title, QStringLiteral("My Game"));
        QCOMPARE(game.discs.size(), 2);
        QCOMPARE(game.path, entries.first());
    }
};

QTEST_GUILESS_MAIN(DiscSetsTest)
#include "DiscSetsTest.moc"
