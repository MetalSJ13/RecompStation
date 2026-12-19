#include <QtTest>

#include "core/LibraryScanner.h"
#include "core/PlatformManager.h"
#include "core/RomArchiveUnpacker.h"
#include "database/DatabaseManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QSettings>
#include <QUrl>

#include <memory>

#include <archive.h>
#include <archive_entry.h>

class LibraryScannerTest : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<QTemporaryDir> m_tempDirectory;
    std::unique_ptr<PlatformManager> m_platformManager;
    std::unique_ptr<DatabaseManager> m_databaseManager;
    std::unique_ptr<LibraryScanner> m_scanner;

    bool writeGameFile(const QString &platform, const QString &relativePath)
    {
        const QString fullPath =
            m_platformManager->platformDirectory(platform) + "/" + relativePath;

        if (!QDir().mkpath(QFileInfo(fullPath).absolutePath()))
            return false;

        QFile file(fullPath);
        if (!file.open(QIODevice::WriteOnly))
            return false;

        file.write("test");
        file.close();
        return true;
    }

private slots:
    void init()
    {
        // Archives are removed instead of landing in this machine's trash.
        RomArchiveUnpacker::setArchiveDisposer([](const QString &path) { return QFile::remove(path); });
        QCoreApplication::setOrganizationName(QStringLiteral("RecompStationLibraryScannerTests"));
        QCoreApplication::setApplicationName(QStringLiteral("LibraryScannerTests"));
        QSettings().clear();

        m_tempDirectory = std::make_unique<QTemporaryDir>();
        QVERIFY(m_tempDirectory->isValid());

        m_platformManager =
            std::make_unique<PlatformManager>(m_tempDirectory->path());
        QVERIFY(m_platformManager->initialize());
        const QString libraryRoot = m_tempDirectory->path() + "/library";
        QVERIFY(QDir().mkpath(libraryRoot));
        QVERIFY(m_platformManager->setLibraryDirectory(QUrl::fromLocalFile(libraryRoot)));

        m_databaseManager = std::make_unique<DatabaseManager>();
        const QString databasePath =
            m_tempDirectory->path() + "/database/test.sqlite";
        QVERIFY2(m_databaseManager->initialize(databasePath),
                 qPrintable(m_databaseManager->lastError()));

        m_scanner = std::make_unique<LibraryScanner>(
            m_platformManager.get(), m_databaseManager.get());
        // The production debounce (750 ms) only slows the test down; the
        // behaviour under test is the same with a short one.
        m_scanner->setWatchDebounceInterval(50);
    }

    void cleanup()
    {
        m_scanner.reset();
        m_databaseManager.reset();
        m_platformManager.reset();
        m_tempDirectory.reset();
    }

    void asynchronousScanReportsLifecycleAndUnsupportedFiles()
    {
        // Only the scan started here is under test. With the folder watcher
        // on, the files written below can start a second, automatic scan as
        // soon as this one ends (seen on slower CI machines); the watcher has
        // its own tests.
        m_scanner->stopMonitoring();
        QVERIFY(writeGameFile("N64", "Mario.z64"));
        QVERIFY(writeGameFile("N64", "notes.txt"));
        QVERIFY(writeGameFile("PS1", "FinalFantasy.chd"));

        QSignalSpy startedSpy(m_scanner.get(), &LibraryScanner::scanStarted);
        QSignalSpy platformStartedSpy(m_scanner.get(), &LibraryScanner::platformScanStarted);
        QSignalSpy platformCompletedSpy(m_scanner.get(), &LibraryScanner::platformScanCompleted);
        QSignalSpy completedSpy(m_scanner.get(), &LibraryScanner::scanCompleted);
        QVERIFY(startedSpy.isValid());
        QVERIFY(platformStartedSpy.isValid());
        QVERIFY(platformCompletedSpy.isValid());
        QVERIFY(completedSpy.isValid());

        QVERIFY(m_scanner->scanAllAsync());
        QVERIFY(m_scanner->scanning());
        QVERIFY(!m_scanner->scanAllAsync());
        QTRY_COMPARE_WITH_TIMEOUT(completedSpy.count(), 1, 5000);

        QCOMPARE(startedSpy.count(), 1);
        // One start and one completion per system.
        const int platformCount = m_platformManager->platforms().size();
        QCOMPARE(platformStartedSpy.count(), platformCount);
        QCOMPARE(platformCompletedSpy.count(), platformCount);
        QCOMPARE(completedSpy.takeFirst().at(0).toInt(), 2);
        QCOMPARE(m_scanner->lastUnsupportedCount(), 1);
        QVERIFY(!m_scanner->scanning());
        QCOMPARE(m_databaseManager->games().size(), 2);
    }

    void scansExistingGamesImmediatelyWhenLibraryFolderIsSelected()
    {
        auto dataDirectory = std::make_unique<QTemporaryDir>();
        QVERIFY(dataDirectory->isValid());

        PlatformManager platformManager(dataDirectory->path());
        QVERIFY(platformManager.initialize());

        const QString libraryRoot = dataDirectory->path() + "/existing-library";
        const QString n64Directory = libraryRoot + "/N64";
        QVERIFY(QDir().mkpath(n64Directory));

        QFile gameFile(n64Directory + "/Banjo-Kazooie (USA).z64");
        QVERIFY(gameFile.open(QIODevice::WriteOnly));
        gameFile.write("test-rom");
        gameFile.close();

        DatabaseManager databaseManager;
        QVERIFY2(databaseManager.initialize(
                     dataDirectory->path() + "/database/first-run.sqlite"),
                 qPrintable(databaseManager.lastError()));

        LibraryScanner scanner(&platformManager, &databaseManager);
        scanner.setWatchDebounceInterval(50);
        QSignalSpy scanSpy(&scanner, &LibraryScanner::scanCompleted);
        QVERIFY(scanSpy.isValid());
        QVERIFY(!platformManager.libraryConfigured());

        QVERIFY(platformManager.setLibraryDirectoryPath(libraryRoot));

        QTRY_COMPARE_WITH_TIMEOUT(scanSpy.count(), 1, 5000);
        QCOMPARE(scanSpy.takeFirst().at(0).toInt(), 1);

        const QVariantList games = databaseManager.games("N64");
        QCOMPARE(games.size(), 1);
        const QVariantMap game = games.first().toMap();
        QCOMPARE(game.value("title").toString(), QString("Banjo-Kazooie (USA)"));
        QCOMPARE(game.value("path").toString(), QFileInfo(gameFile).absoluteFilePath());
    }

    void discoversSupportedExtensionsForEveryPlatform()
    {
        const QList<QPair<QString, QStringList>> filesByPlatform = {
            {"N64", {"Mario.z64", "Zelda.N64", "Pilotwings.v64"}},
            {"PS1", {"Game.cue", "Game.chd", "Game.pbp", "Game.iso",
                     "Standalone/Standalone.bin", "Standalone/Standalone.img"}},
            {"GameCube", {"Mario.iso", "Luigi.gcm", "Metroid.rvz", "Zelda.ciso"}},
            {"Wii", {"Galaxy.iso", "Kart.wbfs", "Zelda.rvz"}},
            {"Wii U", {"Kart.wua", "Sports.wud", "Adventure.wux"}},
            {"GB", {"Tetris.gb"}},
            {"GBC", {"Oracle.gbc", "Pinball.gb"}},
            {"GBA", {"Minish.gba"}},
            {"DS", {"Kart.nds"}},
            {"3DS", {"Samus.3ds", "Zelda.cci", "Mario.cxi", "Kirby.cia", "Fox.zcci"}},
            {"SNES", {"Metroid.sfc", "Aladdin.smc"}},
            {"PS2", {"Ratchet.iso", "Jak.chd"}},
            {"Xbox", {"Halo.iso", "Fable.xiso"}}
        };

        int expectedTotal = 0;
        for (const auto &entry : filesByPlatform) {
            for (const QString &fileName : entry.second)
                QVERIFY(writeGameFile(entry.first, fileName));
            expectedTotal += entry.second.size();
        }

        QCOMPARE(m_scanner->scanAll(), expectedTotal);
        QCOMPARE(m_databaseManager->games().size(), expectedTotal);
        QVERIFY(m_scanner->lastError().isEmpty());
    }

    void scansRecursivelyAndIgnoresUnsupportedFiles()
    {
        QVERIFY(writeGameFile("N64", "Mario/Mario.Z64"));
        QVERIFY(writeGameFile("N64", "Zelda.n64"));
        QVERIFY(writeGameFile("N64", "notes.txt"));

        QCOMPARE(m_scanner->scanPlatform("N64"), 2);
        QCOMPARE(m_databaseManager->games("N64").size(), 2);
    }

    void unpacksZippedRomsDroppedIntoASystemFolder()
    {
        // A zipped N64 ROM placed straight into the N64 folder is unpacked,
        // its archive moved to the trash, and the ROM listed.
        const QString archivePath = m_platformManager->platformDirectory("N64") + "/Banjo.zip";
        archive *writer = archive_write_new();
        archive_write_set_format_zip(writer);
        QCOMPARE(archive_write_open_filename(writer, QFile::encodeName(archivePath).constData()),
                 ARCHIVE_OK);
        const QByteArray rom(4096, 'b');
        archive_entry *entry = archive_entry_new();
        archive_entry_set_pathname(entry, "Banjo-Kazooie (USA).z64");
        archive_entry_set_size(entry, rom.size());
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        archive_write_header(writer, entry);
        archive_write_data(writer, rom.constData(), rom.size());
        archive_entry_free(entry);
        archive_write_close(writer);
        archive_write_free(writer);

        QCOMPARE(m_scanner->scanPlatform("N64"), 1);
        QVERIFY(!QFileInfo::exists(archivePath));
        const QString romPath =
            m_platformManager->platformDirectory("N64") + "/Banjo-Kazooie (USA).z64";
        QVERIFY(QFileInfo::exists(romPath));
        QCOMPARE(m_databaseManager->games("N64").size(), 1);
    }

    void unpacksZippedGameCubeAndWiiImages()
    {
        // GameCube and Wii images come zipped too: one image per archive,
        // unpacked like a cartridge ROM.
        for (const QString &platform : {QStringLiteral("GameCube"), QStringLiteral("Wii")}) {
            const QString archivePath = m_platformManager->platformDirectory(platform) + "/Game.zip";
            archive *writer = archive_write_new();
            archive_write_set_format_zip(writer);
            QCOMPARE(archive_write_open_filename(writer, QFile::encodeName(archivePath).constData()),
                     ARCHIVE_OK);
            const QByteArray image(4096, 'g');
            archive_entry *entry = archive_entry_new();
            archive_entry_set_pathname(entry, "Game (USA).iso");
            archive_entry_set_size(entry, image.size());
            archive_entry_set_filetype(entry, AE_IFREG);
            archive_entry_set_perm(entry, 0644);
            archive_write_header(writer, entry);
            archive_write_data(writer, image.constData(), image.size());
            archive_entry_free(entry);
            archive_write_close(writer);
            archive_write_free(writer);

            QCOMPARE(m_scanner->scanPlatform(platform), 1);
            QVERIFY(!QFileInfo::exists(archivePath));
            QVERIFY(QFileInfo::exists(m_platformManager->platformDirectory(platform) + "/Game (USA).iso"));
        }
    }

    void skipsABiosBesideTheGames()
    {
        // A PS1 BIOS dropped into the PS1 folder is not a game; a .bin disc
        // image on its own still is.
        const QString folder = m_platformManager->platformDirectory("PS1");
        QVERIFY(QDir().mkpath(folder));
        QFile bios(folder + "/SCPH1001.bin");
        QVERIFY(bios.open(QIODevice::WriteOnly));
        QCOMPARE(bios.write(QByteArray(512 * 1024, '\0')), qint64(512 * 1024));
        bios.close();
        QVERIFY(writeGameFile("PS1", "Silent Hill (USA).bin"));

        QCOMPARE(m_scanner->scanPlatform("PS1"), 1);
        QCOMPARE(m_databaseManager->games("PS1").first().toMap().value("title").toString(),
                 QStringLiteral("Silent Hill (USA)"));
    }

    void listsAMultiDiscGameOnce()
    {
        // Discs unpacked by hand, each in its own folder, are one game.
        for (int disc = 1; disc <= 3; ++disc) {
            const QString name = QStringLiteral("Final Fantasy VII (USA) (Disc %1)").arg(disc);
            QVERIFY(writeGameFile("PS1", name + "/" + name + ".cue"));
            QVERIFY(writeGameFile("PS1", name + "/" + name + ".bin"));
        }
        QVERIFY(writeGameFile("PS1", "Crash Bandicoot (USA)/Crash Bandicoot (USA).cue"));
        QVERIFY(writeGameFile("PS1", "Crash Bandicoot (USA)/Crash Bandicoot (USA).bin"));

        QCOMPARE(m_scanner->scanPlatform("PS1"), 2);
        const QVariantList games = m_databaseManager->games("PS1");
        QCOMPARE(games.size(), 2);
        QVariantMap ff7;
        for (const QVariant &game : games)
            if (game.toMap().value("title").toString() == QStringLiteral("Final Fantasy VII (USA)"))
                ff7 = game.toMap();
        QVERIFY(!ff7.isEmpty());
        QCOMPARE(ff7.value("discs").toList().size(), 3);
        QCOMPARE(ff7.value("discTotal").toInt(), 3);
        QVERIFY(ff7.value("missingDiscs").toList().isEmpty());
        QVERIFY(ff7.value("path").toString().endsWith("(Disc 1).cue"));

        // Disc 2 goes missing: still one game, which knows disc 2 is gone.
        QVERIFY(QDir(m_platformManager->platformDirectory("PS1")
                     + "/Final Fantasy VII (USA) (Disc 2)").removeRecursively());
        m_scanner->scanPlatform("PS1");
        for (const QVariant &game : m_databaseManager->games("PS1")) {
            const QVariantMap map = game.toMap();
            if (map.value("title").toString() != QStringLiteral("Final Fantasy VII (USA)"))
                continue;
            QCOMPARE(map.value("discs").toList().size(), 2);
            QCOMPARE(map.value("discTotal").toInt(), 3);
            QCOMPARE(map.value("missingDiscs").toList(), QVariantList{2});
        }
    }

    // Disc 1 goes missing (found on Windows, 2026-12-07): the game keeps its
    // place instead of turning into a new game named by disc 2, and comes
    // back as it was when disc 1 does.
    void keepsAMultiDiscGameWhenItsFirstDiscGoes()
    {
        for (int disc = 1; disc <= 3; ++disc) {
            const QString name = QStringLiteral("Final Fantasy VII (USA) (Disc %1)").arg(disc);
            QVERIFY(writeGameFile("PS1", name + "/" + name + ".cue"));
            QVERIFY(writeGameFile("PS1", name + "/" + name + ".bin"));
        }
        m_scanner->stopMonitoring();
        QCOMPARE(m_scanner->scanPlatform("PS1"), 1);
        const QString gamePath = m_databaseManager->games("PS1").first().toMap().value("path").toString();
        QVERIFY(gamePath.endsWith("(Disc 1).cue"));

        const QString disc1 = m_platformManager->platformDirectory("PS1") + "/Final Fantasy VII (USA) (Disc 1)";
        const QString aside = m_platformManager->platformDirectory("PS1") + "/../disc1-aside";
        QVERIFY(QDir().rename(disc1, aside));

        QSignalSpy found(m_scanner.get(), &LibraryScanner::newGamesFound);
        QSignalSpy completed(m_scanner.get(), &LibraryScanner::scanCompleted);
        QVERIFY(m_scanner->checkForNewGamesAsync());
        QTRY_COMPARE_WITH_TIMEOUT(completed.count(), 1, 5000);
        QCOMPARE(found.count(), 0);
        QVariantList games = m_databaseManager->games("PS1");
        QCOMPARE(games.size(), 1);
        QVariantMap ff7 = games.first().toMap();
        QCOMPARE(ff7.value("path").toString(), gamePath);
        QCOMPARE(ff7.value("missingDiscs").toList(), QVariantList{1});

        QVERIFY(QDir().rename(aside, disc1));
        QVERIFY(m_scanner->checkForNewGamesAsync());
        QTRY_COMPARE_WITH_TIMEOUT(completed.count(), 2, 5000);
        QCOMPARE(found.count(), 0);
        games = m_databaseManager->games("PS1");
        QCOMPARE(games.size(), 1);
        ff7 = games.first().toMap();
        QCOMPARE(ff7.value("path").toString(), gamePath);
        QVERIFY(ff7.value("missingDiscs").toList().isEmpty());
    }

    // Only the .bin or only the .cue of disc 1 goes (regression pass 0.2.1):
    // the game stays one game, and says which file of the disc is missing.
    void saysWhichFileOfADiscIsMissing()
    {
        const QString ps1 = m_platformManager->platformDirectory("PS1");
        for (int disc = 1; disc <= 2; ++disc) {
            const QString name = QStringLiteral("Final Fantasy VII (USA) (Disc %1)").arg(disc);
            QVERIFY(writeGameFile("PS1", name + "/" + name + ".bin"));
            QFile cue(ps1 + "/" + name + "/" + name + ".cue");
            QVERIFY(cue.open(QIODevice::WriteOnly));
            cue.write(QStringLiteral("FILE \"%1.bin\" BINARY\n  TRACK 01 MODE2/2352\n").arg(name).toUtf8());
            cue.close();
        }
        m_scanner->stopMonitoring();
        QCOMPARE(m_scanner->scanPlatform("PS1"), 1);
        QVERIFY(m_databaseManager->games("PS1").first().toMap().value("incompleteDiscs").toList().isEmpty());

        const QString folder = ps1 + "/Final Fantasy VII (USA) (Disc 1)/Final Fantasy VII (USA) (Disc 1)";
        const QString aside = ps1 + "/../aside";
        QVERIFY(QFile::rename(folder + ".bin", aside));
        QSignalSpy found(m_scanner.get(), &LibraryScanner::newGamesFound);
        QSignalSpy completed(m_scanner.get(), &LibraryScanner::scanCompleted);
        QVERIFY(m_scanner->checkForNewGamesAsync());
        QTRY_COMPARE_WITH_TIMEOUT(completed.count(), 1, 5000);
        QCOMPARE(found.count(), 0);
        QVariantList games = m_databaseManager->games("PS1");
        QCOMPARE(games.size(), 1);
        QVariantList incomplete = games.first().toMap().value("incompleteDiscs").toList();
        QCOMPARE(incomplete.size(), 1);
        QCOMPARE(incomplete.first().toMap().value("number").toInt(), 1);
        QCOMPARE(incomplete.first().toMap().value("missing").toStringList(),
                 QStringList{QStringLiteral("Final Fantasy VII (USA) (Disc 1).bin")});

        // The .bin back, the .cue gone.
        QVERIFY(QFile::rename(aside, folder + ".bin"));
        QVERIFY(QFile::rename(folder + ".cue", aside));
        QVERIFY(m_scanner->checkForNewGamesAsync());
        QTRY_COMPARE_WITH_TIMEOUT(completed.count(), 2, 5000);
        QCOMPARE(found.count(), 0);
        games = m_databaseManager->games("PS1");
        QCOMPARE(games.size(), 1);
        incomplete = games.first().toMap().value("incompleteDiscs").toList();
        QCOMPARE(incomplete.size(), 1);
        QCOMPARE(incomplete.first().toMap().value("missing").toStringList(), QStringList{QStringLiteral(".cue")});

        // Both back: whole again.
        QVERIFY(QFile::rename(aside, folder + ".cue"));
        QVERIFY(m_scanner->checkForNewGamesAsync());
        QTRY_COMPARE_WITH_TIMEOUT(completed.count(), 3, 5000);
        games = m_databaseManager->games("PS1");
        QCOMPARE(games.size(), 1);
        QVERIFY(games.first().toMap().value("incompleteDiscs").toList().isEmpty());
        QVERIFY(games.first().toMap().value("path").toString().endsWith("(Disc 1).cue"));
    }

    void unpacksZippedDiscsIntoOneFolder()
    {
        const QString ps1 = m_platformManager->platformDirectory("PS1");
        for (int disc = 1; disc <= 2; ++disc) {
            const QString name = QStringLiteral("Valkyrie Profile (USA) (Disc %1)").arg(disc);
            archive *writer = archive_write_new();
            archive_write_set_format_zip(writer);
            QCOMPARE(archive_write_open_filename(
                         writer, QFile::encodeName(ps1 + "/" + name + ".zip").constData()), ARCHIVE_OK);
            for (const QString &file : {name + ".cue", name + ".bin"}) {
                const QByteArray data(2048, 'v');
                archive_entry *entry = archive_entry_new();
                archive_entry_set_pathname(entry, file.toUtf8().constData());
                archive_entry_set_size(entry, data.size());
                archive_entry_set_filetype(entry, AE_IFREG);
                archive_entry_set_perm(entry, 0644);
                archive_write_header(writer, entry);
                archive_write_data(writer, data.constData(), data.size());
                archive_entry_free(entry);
            }
            archive_write_close(writer);
            archive_write_free(writer);
        }
        QCOMPARE(m_scanner->scanPlatform("PS1"), 1);
        QVERIFY(!QFileInfo::exists(ps1 + "/Valkyrie Profile (USA) (Disc 1).zip"));
        QCOMPARE(QDir(ps1 + "/Valkyrie Profile (USA)").entryList(QDir::Files).size(), 4);
        const QVariantList games = m_databaseManager->games("PS1");
        QCOMPARE(games.size(), 1);
        QCOMPARE(games.first().toMap().value("discs").toList().size(), 2);
    }

    void repeatedScansDoNotDuplicateGames()
    {
        QVERIFY(writeGameFile("N64", "Mario.z64"));

        QCOMPARE(m_scanner->scanPlatform("N64"), 1);
        QCOMPARE(m_scanner->scanPlatform("N64"), 0);
        QCOMPARE(m_databaseManager->games("N64").size(), 1);
    }

    void removesGamesThatAreNoLongerInTheScannedFolder()
    {
        QVERIFY(writeGameFile("N64", "Mario.z64"));
        QCOMPARE(m_scanner->scanPlatform("N64"), 1);
        QCOMPARE(m_databaseManager->games("N64").size(), 1);

        const QString gamePath =
            m_platformManager->platformDirectory("N64") + "/Mario.z64";
        QVERIFY(QFile::remove(gamePath));

        QCOMPARE(m_scanner->scanPlatform("N64"), 0);
        QVERIFY(m_databaseManager->games("N64").isEmpty());

        // A game that returns to the folder should become visible again.
        QVERIFY(writeGameFile("N64", "Mario.z64"));
        QCOMPARE(m_scanner->scanPlatform("N64"), 1);
        QCOMPARE(m_databaseManager->games("N64").size(), 1);
    }

    void skipsBinAndImgWhenCueSheetExistsRegardlessOfCueCase()
    {
        QVERIFY(writeGameFile("PS1", "Disc.Cue"));
        QVERIFY(writeGameFile("PS1", "Disc.bin"));
        QVERIFY(writeGameFile("PS1", "Cover.img"));

        QCOMPARE(m_scanner->scanPlatform("PS1"), 1);
        const QVariantList games = m_databaseManager->games("PS1");
        QCOMPARE(games.size(), 1);
        QCOMPARE(games.first().toMap().value("title").toString(), QString("Disc"));
    }

    void scanAllEmitsOneCompletionSignal()
    {
        QVERIFY(writeGameFile("N64", "Mario.z64"));
        QVERIFY(writeGameFile("PS1", "FinalFantasy.chd"));
        QVERIFY(writeGameFile("GameCube", "Metroid.rvz"));
        QVERIFY(writeGameFile("Wii", "Galaxy.wbfs"));

        QSignalSpy spy(m_scanner.get(), &LibraryScanner::scanCompleted);
        QVERIFY(spy.isValid());

        QCOMPARE(m_scanner->scanAll(), 4);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toInt(), 4);
    }

    void automaticallyDiscoversFilesInNewNestedDirectories()
    {
        // New games found while watching are counted, not added: the
        // Library asks first (or imports them, as the player chose).
        QSignalSpy spy(m_scanner.get(), &LibraryScanner::newGamesFound);
        QVERIFY(spy.isValid());
        QVERIFY(m_scanner->monitoringActive());

        QVERIFY(writeGameFile("N64", "NewFolder/FirstGame.z64"));
        QTRY_VERIFY_WITH_TIMEOUT(spy.count() >= 1, 5000);
        QCOMPARE(spy.last().at(1).toInt(), 1);
        QCOMPARE(spy.last().at(0).toMap().value("N64").toInt(), 1);
        QVERIFY(m_databaseManager->games("N64").isEmpty());

        // Games in folders made since are watched too.
        QVERIFY(writeGameFile("N64", "NewFolder/Deeper/SecondGame.n64"));
        QTRY_VERIFY_WITH_TIMEOUT(spy.last().at(1).toInt() == 2, 5000);
        QVERIFY(m_databaseManager->games("N64").isEmpty());

        // Importing them is a full scan.
        QSignalSpy completed(m_scanner.get(), &LibraryScanner::scanCompleted);
        QVERIFY(m_scanner->scanAllAsync());
        QTRY_COMPARE_WITH_TIMEOUT(completed.count(), 1, 5000);
        QCOMPARE(m_databaseManager->games("N64").size(), 2);
    }

    void checkingForNewGamesKeepsGamesAlreadyInTheLibrary()
    {
        QVERIFY(writeGameFile("N64", "Known.z64"));
        QCOMPARE(m_scanner->scanPlatform("N64"), 1);
        QVERIFY(writeGameFile("N64", "Fresh.z64"));
        QVERIFY(writeGameFile("PS1", "Fresh.chd"));

        QSignalSpy found(m_scanner.get(), &LibraryScanner::newGamesFound);
        QSignalSpy completed(m_scanner.get(), &LibraryScanner::scanCompleted);
        m_scanner->stopMonitoring();
        QVERIFY(m_scanner->checkForNewGamesAsync());
        QTRY_COMPARE_WITH_TIMEOUT(completed.count(), 1, 5000);
        QCOMPARE(found.count(), 1);
        QCOMPARE(found.first().at(1).toInt(), 2);
        // The known game stays; the new ones wait.
        QCOMPARE(m_databaseManager->games("N64").size(), 1);
        QVERIFY(m_databaseManager->games("PS1").isEmpty());

        // Nothing new: no question.
        QVERIFY(m_scanner->scanAllAsync());
        QTRY_COMPARE_WITH_TIMEOUT(completed.count(), 2, 5000);
        QVERIFY(m_scanner->checkForNewGamesAsync());
        QTRY_COMPARE_WITH_TIMEOUT(completed.count(), 3, 5000);
        QCOMPARE(found.count(), 1);
    }

    void automaticallyMarksRemovedFilesUnavailable()
    {
        QVERIFY(writeGameFile("N64", "RemoveMe.z64"));
        QCOMPARE(m_scanner->scanPlatform("N64"), 1);
        QCOMPARE(m_databaseManager->games("N64").size(), 1);

        const QString gamePath =
            m_platformManager->platformDirectory("N64") + "/RemoveMe.z64";
        QVERIFY(QFile::remove(gamePath));

        QTRY_VERIFY_WITH_TIMEOUT(m_databaseManager->games("N64").isEmpty(), 5000);
        // The database keeps the record, but unavailable games are omitted from the library view.
        QVERIFY(m_databaseManager->games().isEmpty());
    }

    void automaticMonitoringCanBeStoppedAndRestarted()
    {
        QVERIFY(m_scanner->monitoringActive());
        m_scanner->stopMonitoring();
        QVERIFY(!m_scanner->monitoringActive());

        QVERIFY(writeGameFile("N64", "WhileStopped.z64"));
        // Several debounce intervals: a running watcher would have rescanned.
        QTest::qWait(300);
        QVERIFY(m_databaseManager->games("N64").isEmpty());

        QSignalSpy found(m_scanner.get(), &LibraryScanner::newGamesFound);
        QVERIFY(m_scanner->startMonitoring());
        QVERIFY(writeGameFile("N64", "AfterRestart.z64"));
        QTRY_VERIFY_WITH_TIMEOUT(found.count() >= 1 && found.last().at(1).toInt() == 2, 5000);
    }

    void unknownPlatformReportsErrorAndCompletion()
    {
        QSignalSpy spy(m_scanner.get(), &LibraryScanner::scanCompleted);
        QVERIFY(spy.isValid());

        QCOMPARE(m_scanner->scanPlatform("Dreamcast"), 0);
        QCOMPARE(spy.count(), 1);
        QVERIFY(m_scanner->lastError().contains("Unknown platform"));
    }
};

QTEST_GUILESS_MAIN(LibraryScannerTest)
#include "LibraryScannerTest.moc"
