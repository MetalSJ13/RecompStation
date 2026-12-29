#include <QtTest>
#include <QCryptographicHash>

#include "core/BiosLocator.h"
#include "core/LaunchPreparer.h"
#include "core/RomInspector.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <filesystem>

namespace {
// A small synthetic N64 image: big-endian magic, a header title and game code.
QByteArray makeRom(const QByteArray &title, char region, char revision = 0, char fill = 'x')
{
    QByteArray rom(0x2000, fill);
    rom[0] = char(0x80); rom[1] = char(0x37); rom[2] = char(0x12); rom[3] = char(0x40);
    QByteArray name = title.left(20);
    name.append(QByteArray(20 - name.size(), ' '));
    rom.replace(0x20, 20, name);
    rom.replace(0x3B, 3, QByteArray("NTE"));
    rom[0x3E] = region;
    rom[0x3F] = revision;
    return rom;
}

QByteArray byteSwapped(const QByteArray &rom)
{
    QByteArray out = rom;
    for (qsizetype i = 0; i + 1 < out.size(); i += 2)
        std::swap(out[i], out[i + 1]);
    return out;
}

bool writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QVariantMap n64Project(const QString &hash)
{
    return QVariantMap{
        {QStringLiteral("id"), QStringLiteral("test-recomp")},
        {QStringLiteral("name"), QStringLiteral("Test: Recompiled")},
        {QStringLiteral("gameTitles"), QVariantList{QStringLiteral("Test Game")}},
        {QStringLiteral("launch"), QVariantMap{
            {QStringLiteral("method"), QStringLiteral("n64recomp")},
            {QStringLiteral("dataFolder"), QStringLiteral("TestRecompiled")},
            {QStringLiteral("romFileName"), QStringLiteral("test.n64.us.1.0.z64")},
            {QStringLiteral("romName"), QStringLiteral("TEST GAME")},
            {QStringLiteral("romXxh3"), hash},
            {QStringLiteral("romVersion"), QStringLiteral("North America 1.0")},
            {QStringLiteral("graphicsFile"), QStringLiteral("graphics.json")}}}
    };
}

// Pokémon Snap-like: ROM and saves in a data folder the launcher is pointed
// at with an environment variable.
QVariantMap snapProject(const QString &hash)
{
    return QVariantMap{
        {QStringLiteral("id"), QStringLiteral("test-snap")},
        {QStringLiteral("name"), QStringLiteral("Test Snap")},
        {QStringLiteral("gameTitles"), QVariantList{QStringLiteral("Test Game")}},
        {QStringLiteral("launch"), QVariantMap{
            {QStringLiteral("method"), QStringLiteral("romfolder")},
            {QStringLiteral("dataFolder"), QStringLiteral("TestSnap")},
            {QStringLiteral("romFileName"), QStringLiteral("testsnap.z64")},
            {QStringLiteral("romName"), QStringLiteral("TEST GAME")},
            {QStringLiteral("romXxh3"), hash},
            {QStringLiteral("romVersion"), QStringLiteral("North America")},
            {QStringLiteral("environment"), QVariantMap{{QStringLiteral("TEST_DATA_DIR"), QStringLiteral("{dataFolder}")}}},
            {QStringLiteral("dataFiles"), QStringList{QStringLiteral("saves"), QStringLiteral("mods.json")}},
            {QStringLiteral("savesSubfolder"), QStringLiteral("saves")}}}
    };
}

// Snowboard Kids-like: the placed ROM is passed as the first argument.
QVariantMap romArgumentProject(const QString &hash)
{
    return QVariantMap{
        {QStringLiteral("id"), QStringLiteral("test-rom-argument")},
        {QStringLiteral("name"), QStringLiteral("Test Kids")},
        {QStringLiteral("gameTitles"), QVariantList{QStringLiteral("Test Game")}},
        {QStringLiteral("launch"), QVariantMap{
            {QStringLiteral("method"), QStringLiteral("romfolder")},
            {QStringLiteral("dataFolder"), QStringLiteral("TestKids")},
            {QStringLiteral("romFileName"), QStringLiteral("rom/testkids.us.z64")},
            {QStringLiteral("romXxh3"), hash},
            {QStringLiteral("romVersion"), QStringLiteral("North America")},
            {QStringLiteral("arguments"), QStringList{QStringLiteral("{romPath}")}},
            {QStringLiteral("savesSubfolder"), QStringLiteral("userdata/saves")}}}
    };
}

// Luigi's Mansion-like: the game file itself is passed with a flag.
QVariantMap discProject()
{
    return QVariantMap{
        {QStringLiteral("id"), QStringLiteral("test-disc")},
        {QStringLiteral("name"), QStringLiteral("Test Mansion")},
        {QStringLiteral("gameTitles"), QVariantList{QStringLiteral("Test Game")}},
        {QStringLiteral("launch"), QVariantMap{
            {QStringLiteral("method"), QStringLiteral("discargument")},
            {QStringLiteral("arguments"), QStringList{QStringLiteral("--disc"), QStringLiteral("{gamePath}")}},
            {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("iso"), QStringLiteral("rvz")}},
            {QStringLiteral("firstStartNote"), QStringLiteral("The first start takes a while.")}}}
    };
}

QVariantMap shipProject()
{
    return QVariantMap{
        {QStringLiteral("id"), QStringLiteral("test-ship")},
        {QStringLiteral("name"), QStringLiteral("Test Ship")},
        {QStringLiteral("gameTitles"), QVariantList{QStringLiteral("Test Game")}},
        {QStringLiteral("launch"), QVariantMap{
            {QStringLiteral("method"), QStringLiteral("harbourmasters")},
            {QStringLiteral("dataFolder"), QStringLiteral("testship")},
            {QStringLiteral("romFileName"), QStringLiteral("baserom.us.z64")},
            {QStringLiteral("romName"), QStringLiteral("TEST GAME")},
            {QStringLiteral("dataFiles"), QStringList{QStringLiteral("saves"), QStringLiteral("*.cfg.json")}}}}
    };
}
}

class LaunchPreparerTest : public QObject
{
    Q_OBJECT

private slots:
    void inspectsHeaderAndChecksumInAnyByteOrder();
    void fileArgumentPassesTheRom();
    void fileArgumentCanPassTheGamesFolder();
    void prepareStepRunsUntilItsFileExists();
    void prepareStepsDoneFileInTheLaunchersOwnFolder();
    void registryValueIsPlannedForWindowsLaunchers();
    void userDataFolderCanKeepTheOrganizationOnLinux();
    void projectLaunchStepsPrepareThenStart();
    void projectLaunchStepsDataAndLocalFolders();
    void projectLaunchStepsFoundFromTheLaunchersSubfolder();
    void projectLaunchStepsInTheLaunchersOwnFolder();
    void placesEveryDiscOfAMultiDiscGame();
    void selectFileChoosesTheGameWithoutStartingIt();
    void handsOverTheBiosToo();
    void findsOnlyTheRetailGbaBios();
    void selectFileWritesWindowsAndWinePaths();
    void readinessDescribesEachSituation();
    void preparesN64RecompLauncherOnce();
    void windowModeChangesOnlyThatSetting();
    void portableLauncherUsesItsInstallFolder();
    void doesNotCopyMismatchedRom();
    void preparesHarbourMastersPort();
    void harbourMastersSavesStayOutsideInstallWhenPreparingIsOff();
    void harbourMastersPortThatPicksItsOwnFile();
    void romFolderPointsTheLauncherAtItsDataFolder();
    void romFolderPassesThePlacedRomOnlyWhenItMatches();
    void romFolderInTheInstallFolderBySha1();
    void selectFileKeyValueInSdlFolders();
    void discArgumentPassesTheGameFile();
    void selectFileIniAndJsonKeys();
    void selectFileFolderBases();
    void selectFileWaitsForTheLaunchersOwnFile();
    void selectFileHandsOverOnlyTheVersionsItTakes();
    void selectFileSetsAKeyInsideASection();
    void selectFilePointsATomlKeyAtTheGamesFolder();
    void cleanupBeforeUninstallRunsTheLaunchersOwnProgram();
    void gameVariableCarriesTheGameFile();
    void dataFolderStaysInTheLauncherFolder();
    void setOnceChangesTheLaunchersSettingTheFirstTimeOnly();
    void placeFileBringsACuesTracks();
    void placeFilePutsTheGameWhereTheLauncherLooks();
    void handsOverOnlyUntilTheLauncherHasSetItUp();
    void backgroundReadsNeverReadOnTheCallersThread();
    void windowsFolderRules();

private:
    LaunchPreparer::Options options(const QTemporaryDir &root) const
    {
        LaunchPreparer::Options result;
        result.homeDirectory = QDir(root.path()).filePath(QStringLiteral("home"));
        result.dataHome = QDir(root.path()).filePath(QStringLiteral("home/.local/share"));
        // Linux folder rules on every system; windowsFolderRules checks Windows'.
        result.system = QStringLiteral("linux");
        return result;
    }
};

void LaunchPreparerTest::inspectsHeaderAndChecksumInAnyByteOrder()
{
    const QByteArray rom = makeRom("TEST GAME", 'E', 1);
    const N64RomInfo bigEndian = RomInspector::inspectN64(rom);
    const N64RomInfo swapped = RomInspector::inspectN64(byteSwapped(rom));
    QVERIFY(bigEndian.valid);
    QVERIFY(swapped.valid);
    QCOMPARE(bigEndian.internalName, QStringLiteral("TEST GAME"));
    QCOMPARE(bigEndian.versionLabel(), QStringLiteral("North America 1.1"));
    QCOMPARE(swapped.xxh3, bigEndian.xxh3);
    QCOMPARE(bigEndian.xxh3Hex().size(), 16);
    QCOMPARE(RomInspector::canonicalN64(byteSwapped(rom)), rom);

    QVERIFY(!RomInspector::inspectN64(QByteArray(0x2000, 'z')).valid);
    QVERIFY(!RomInspector::inspectN64(QByteArray(16, 'z')).valid);
}

void LaunchPreparerTest::readinessDescribesEachSituation()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QByteArray rom = makeRom("TEST GAME", 'E');
    const QString hash = RomInspector::inspectN64(rom).xxh3Hex();
    const QVariantMap project = n64Project(hash);
    const LaunchPreparer::Options opts = options(root);
    LaunchPreparer preparer;

    QCOMPARE(preparer.readiness(project, QString(), QString(), opts).value("state").toString(),
             QStringLiteral("no_game"));

    const QString good = QDir(root.path()).filePath(QStringLiteral("good.v64"));
    QVERIFY(writeFile(good, byteSwapped(rom)));
    QVariantMap state = preparer.readiness(project, good, QString(), opts);
    QCOMPARE(state.value("state").toString(), QStringLiteral("ready"));
    QCOMPARE(state.value("tone").toString(), QStringLiteral("ok"));
    QCOMPARE(state.value("savesFolder").toString(),
             QDir(opts.homeDirectory).filePath(QStringLiteral(".config/TestRecompiled/saves")));

    const QString europe = QDir(root.path()).filePath(QStringLiteral("europe.z64"));
    QVERIFY(writeFile(europe, makeRom("TEST GAME", 'P')));
    state = preparer.readiness(project, europe, QString(), opts);
    QCOMPARE(state.value("state").toString(), QStringLiteral("wrong_version"));
    QCOMPARE(state.value("title").toString(), QStringLiteral("Your copy is Europe 1.0"));

    const QString modified = QDir(root.path()).filePath(QStringLiteral("modified.z64"));
    QVERIFY(writeFile(modified, makeRom("TEST GAME", 'E', 0, 'y')));
    QCOMPARE(preparer.readiness(project, modified, QString(), opts).value("title").toString(),
             QStringLiteral("Your copy doesn't match"));

    const QString other = QDir(root.path()).filePath(QStringLiteral("other.z64"));
    QVERIFY(writeFile(other, makeRom("OTHER GAME", 'E')));
    QCOMPARE(preparer.readiness(project, other, QString(), opts).value("state").toString(),
             QStringLiteral("wrong_game"));

    const QString notRom = QDir(root.path()).filePath(QStringLiteral("notes.z64"));
    QVERIFY(writeFile(notRom, QByteArray(0x2000, 'q')));
    QCOMPARE(preparer.readiness(project, notRom, QString(), opts).value("state").toString(),
             QStringLiteral("wrong_file"));

    LaunchPreparer::Options disabled = opts;
    disabled.prepareFiles = false;
    QCOMPARE(preparer.readiness(project, good, QString(), disabled).value("state").toString(),
             QStringLiteral("disabled"));

    QVariantMap manual = project;
    manual.insert(QStringLiteral("launch"), QVariantMap{{QStringLiteral("method"), QStringLiteral("manual")}});
    QCOMPARE(preparer.readiness(manual, good, QString(), opts).value("state").toString(),
             QStringLiteral("manual"));

    QVERIFY(writeFile(QDir(opts.homeDirectory).filePath(QStringLiteral(".config/TestRecompiled/test.n64.us.1.0.z64")), rom));
    QCOMPARE(preparer.readiness(project, europe, QString(), opts).value("state").toString(),
             QStringLiteral("has_copy"));
}

void LaunchPreparerTest::preparesN64RecompLauncherOnce()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QByteArray rom = makeRom("TEST GAME", 'E');
    const QVariantMap project = n64Project(RomInspector::inspectN64(rom).xxh3Hex());
    LaunchPreparer::Options opts = options(root);
    const QString game = QDir(root.path()).filePath(QStringLiteral("library/Test (USA).n64"));
    QVERIFY(writeFile(game, byteSwapped(rom)));
    const QByteArray original = readFile(game);

    LaunchPreparer preparer;
    LaunchPreparer::Plan plan = preparer.prepare(project, game, QString(), opts);
    QVERIFY(plan.ok);
    QVERIFY(plan.environment.isEmpty());
    QCOMPARE(plan.steps.size(), 3); // checked, placed, fullscreen from the next start
    QVERIFY(!plan.defaultFullscreenApplied);

    const QString folder = QDir(opts.homeDirectory).filePath(QStringLiteral(".config/TestRecompiled"));
    const QString stored = QDir(folder).filePath(QStringLiteral("test.n64.us.1.0.z64"));
    const QString graphics = QDir(folder).filePath(QStringLiteral("graphics.json"));
    QCOMPARE(readFile(stored), rom); // big-endian, as the launcher stores it
    QCOMPARE(readFile(game), original); // the library file is only read
    QVERIFY(!QFileInfo::exists(graphics)); // the launcher writes its own settings

    // The launcher's first start wrote its complete settings.
    QVERIFY(writeFile(stored, QByteArray("launcher's own copy")));
    QVERIFY(writeFile(graphics, QByteArray("{\"wm_option\":\"Windowed\",\"ds_option\":1}")));
    plan = preparer.prepare(project, game, QString(), opts);
    QCOMPARE(readFile(stored), QByteArray("launcher's own copy"));
    QJsonObject settings = QJsonDocument::fromJson(readFile(graphics)).object();
    QCOMPARE(settings.value("wm_option").toString(), QStringLiteral("Fullscreen"));
    QCOMPARE(settings.value("ds_option").toInt(), 1);
    QVERIFY(plan.defaultFullscreenApplied);
    QCOMPARE(plan.steps.size(), 2);

    // Set once: a later change inside the launcher is kept.
    opts.defaultFullscreenApplied = true;
    QVERIFY(writeFile(graphics, QByteArray("{\"wm_option\":\"Windowed\",\"ds_option\":1}")));
    plan = preparer.prepare(project, game, QString(), opts);
    settings = QJsonDocument::fromJson(readFile(graphics)).object();
    QCOMPARE(settings.value("wm_option").toString(), QStringLiteral("Windowed"));
    QCOMPARE(plan.steps.size(), 1);
}

void LaunchPreparerTest::windowModeChangesOnlyThatSetting()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString path = QDir(root.path()).filePath(QStringLiteral("graphics.json"));
    LaunchPreparer::Options opts;

    QVERIFY(LaunchPreparer::applyWindowMode(path, opts) == LaunchPreparer::WindowModeResult::Pending);
    opts.fullscreen = false;
    QVERIFY(LaunchPreparer::applyWindowMode(path, opts) == LaunchPreparer::WindowModeResult::Unchanged);
    opts.windowMode = QStringLiteral("windowed");
    QVERIFY(LaunchPreparer::applyWindowMode(path, opts) == LaunchPreparer::WindowModeResult::Pending);
    QVERIFY(!QFileInfo::exists(path));

    QVERIFY(writeFile(path, QByteArray("{\"wm_option\":\"Fullscreen\",\"ar_option\":\"Expand\"}")));
    QString summary;
    QVERIFY(LaunchPreparer::applyWindowMode(path, opts, &summary) == LaunchPreparer::WindowModeResult::Changed);
    const QJsonObject object = QJsonDocument::fromJson(readFile(path)).object();
    QCOMPARE(object.value("wm_option").toString(), QStringLiteral("Windowed"));
    QCOMPARE(object.value("ar_option").toString(), QStringLiteral("Expand"));
    QVERIFY(!summary.isEmpty());
    QVERIFY(LaunchPreparer::applyWindowMode(path, opts) == LaunchPreparer::WindowModeResult::Unchanged);

    QVERIFY(writeFile(path, QByteArray("not json")));
    opts.windowMode = QStringLiteral("fullscreen");
    QVERIFY(LaunchPreparer::applyWindowMode(path, opts) == LaunchPreparer::WindowModeResult::Unchanged);
    QCOMPARE(readFile(path), QByteArray("not json"));

    // A file with only wm_option (written by an earlier build) stops the
    // launcher from starting: it is removed so the launcher writes its own.
    QVERIFY(writeFile(path, QByteArray("{\"wm_option\":\"Fullscreen\"}")));
    QVERIFY(LaunchPreparer::applyWindowMode(path, opts) == LaunchPreparer::WindowModeResult::Pending);
    QVERIFY(!QFileInfo::exists(path));
}

void LaunchPreparerTest::portableLauncherUsesItsInstallFolder()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QByteArray rom = makeRom("TEST GAME", 'E');
    const QVariantMap project = n64Project(RomInspector::inspectN64(rom).xxh3Hex());
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/test-recomp"));
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral("portable.txt")), QByteArray()));
    const QString game = QDir(root.path()).filePath(QStringLiteral("game.z64"));
    QVERIFY(writeFile(game, rom));

    LaunchPreparer preparer;
    preparer.prepare(project, game, install, options(root));
    QCOMPARE(readFile(QDir(install).filePath(QStringLiteral("test.n64.us.1.0.z64"))), rom);
}

void LaunchPreparerTest::doesNotCopyMismatchedRom()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QVariantMap project = n64Project(RomInspector::inspectN64(makeRom("TEST GAME", 'E')).xxh3Hex());
    const QString game = QDir(root.path()).filePath(QStringLiteral("europe.z64"));
    QVERIFY(writeFile(game, makeRom("TEST GAME", 'P')));
    const LaunchPreparer::Options opts = options(root);

    LaunchPreparer preparer;
    const LaunchPreparer::Plan plan = preparer.prepare(project, game, QString(), opts);
    QVERIFY(plan.ok);
    QVERIFY(!QFileInfo::exists(QDir(opts.homeDirectory).filePath(
        QStringLiteral(".config/TestRecompiled/test.n64.us.1.0.z64"))));
}

void LaunchPreparerTest::preparesHarbourMastersPort()
{
    if (!qEnvironmentVariableIsEmpty("SHIP_HOME"))
        QSKIP("SHIP_HOME is set in this environment.");

    QTemporaryDir root;
    QVERIFY(root.isValid());
    const LaunchPreparer::Options opts = options(root);
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/test-ship"));
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral("saves/file1.sav")), QByteArray("save")));
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral("testship.cfg.json")), QByteArray("{}")));
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral("Port.AppImage")), QByteArray("binary")));
    const QByteArray rom = makeRom("TEST GAME", 'E');
    const QString game = QDir(root.path()).filePath(QStringLiteral("game.v64"));
    QVERIFY(writeFile(game, byteSwapped(rom)));

    LaunchPreparer preparer;
    QCOMPARE(preparer.readiness(shipProject(), game, install, opts).value("state").toString(),
             QStringLiteral("ready_extract"));

    const LaunchPreparer::Plan plan = preparer.prepare(shipProject(), game, install, opts);
    const QString folder = QDir(opts.dataHome).filePath(QStringLiteral("testship"));
    QCOMPARE(plan.environment.value(QStringLiteral("SHIP_HOME")), folder);
    QCOMPARE(readFile(QDir(folder).filePath(QStringLiteral("saves/file1.sav"))), QByteArray("save"));
    QVERIFY(QFileInfo::exists(QDir(folder).filePath(QStringLiteral("testship.cfg.json"))));
    QVERIFY(!QFileInfo::exists(QDir(folder).filePath(QStringLiteral("Port.AppImage"))));
    QCOMPARE(readFile(QDir(folder).filePath(QStringLiteral("baserom.us.z64"))), rom);

    // After extraction the ROM is not needed again.
    QVERIFY(QFile::remove(QDir(folder).filePath(QStringLiteral("baserom.us.z64"))));
    QVERIFY(writeFile(QDir(folder).filePath(QStringLiteral("game.o2r")), QByteArray("assets")));
    QCOMPARE(preparer.readiness(shipProject(), game, install, opts).value("state").toString(),
             QStringLiteral("has_copy"));
    preparer.prepare(shipProject(), game, install, opts);
    QVERIFY(!QFileInfo::exists(QDir(folder).filePath(QStringLiteral("baserom.us.z64"))));

    QVERIFY(preparer.readiness(shipProject(), QString(), install, opts).value("state").toString()
            == QStringLiteral("has_copy"));
}

// A port that only takes the game file from its own file picker: its folder
// is still set (saves stay outside the install folder), but no copy is placed.
void LaunchPreparerTest::harbourMastersPortThatPicksItsOwnFile()
{
    if (!qEnvironmentVariableIsEmpty("SHIP_HOME"))
        QSKIP("SHIP_HOME is set in this environment.");

    QTemporaryDir root;
    QVERIFY(root.isValid());
    const LaunchPreparer::Options opts = options(root);
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/test-ship"));
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral("Port.AppImage")), QByteArray("binary")));
    const QString game = QDir(root.path()).filePath(QStringLiteral("game.z64"));
    QVERIFY(writeFile(game, makeRom("TEST GAME", 'E')));

    QVariantMap project = shipProject();
    QVariantMap recipe = project.value(QStringLiteral("launch")).toMap();
    recipe.insert(QStringLiteral("picksGameFile"), true);
    project.insert(QStringLiteral("launch"), recipe);

    LaunchPreparer preparer;
    QCOMPARE(preparer.readiness(project, game, install, opts).value("state").toString(),
             QStringLiteral("manual"));
    const LaunchPreparer::Plan plan = preparer.prepare(project, game, install, opts);
    const QString folder = QDir(opts.dataHome).filePath(QStringLiteral("testship"));
    QCOMPARE(plan.environment.value(QStringLiteral("SHIP_HOME")), folder);
    QVERIFY(!QFileInfo::exists(QDir(folder).filePath(QStringLiteral("baserom.us.z64"))));

    QVERIFY(writeFile(QDir(folder).filePath(QStringLiteral("game.o2r")), QByteArray("assets")));
    QCOMPARE(preparer.readiness(project, game, install, opts).value("state").toString(),
             QStringLiteral("has_copy"));
}

void LaunchPreparerTest::harbourMastersSavesStayOutsideInstallWhenPreparingIsOff()
{
    if (!qEnvironmentVariableIsEmpty("SHIP_HOME"))
        QSKIP("SHIP_HOME is set in this environment.");

    QTemporaryDir root;
    QVERIFY(root.isValid());
    LaunchPreparer::Options opts = options(root);
    opts.prepareFiles = false;
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/test-ship"));
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral("saves/file1.sav")), QByteArray("save")));
    const QString game = QDir(root.path()).filePath(QStringLiteral("game.z64"));
    QVERIFY(writeFile(game, makeRom("TEST GAME", 'E')));

    LaunchPreparer preparer;
    const LaunchPreparer::Plan plan = preparer.prepare(shipProject(), game, install, opts);
    const QString folder = QDir(opts.dataHome).filePath(QStringLiteral("testship"));
    QCOMPARE(plan.environment.value(QStringLiteral("SHIP_HOME")), folder);
    QVERIFY(QFileInfo::exists(QDir(folder).filePath(QStringLiteral("saves/file1.sav"))));
    QVERIFY(!QFileInfo::exists(QDir(folder).filePath(QStringLiteral("baserom.us.z64"))));
}

void LaunchPreparerTest::romFolderPointsTheLauncherAtItsDataFolder()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QByteArray rom = makeRom("TEST GAME", 'E');
    const QVariantMap project = snapProject(RomInspector::inspectN64(rom).xxh3Hex());
    LaunchPreparer::Options opts = options(root);
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/test-snap"));
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral("saves/slot1.sav")), QByteArray("save")));
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral("mods.json")), QByteArray("{}")));
    const QString game = QDir(root.path()).filePath(QStringLiteral("library/Test (USA).v64"));
    QVERIFY(writeFile(game, byteSwapped(rom)));

    LaunchPreparer preparer;
    const QString folder = QDir(opts.dataHome).filePath(QStringLiteral("TestSnap"));
    QCOMPARE(LaunchPreparer::savesFolder(project.value("launch").toMap(), install, opts),
             QDir(folder).filePath(QStringLiteral("saves")));
    QCOMPARE(preparer.readiness(project, game, install, opts).value("state").toString(),
             QStringLiteral("ready"));

    const LaunchPreparer::Plan plan = preparer.prepare(project, game, install, opts);
    QCOMPARE(plan.environment.value(QStringLiteral("TEST_DATA_DIR")), folder);
    QVERIFY(plan.arguments.isEmpty());
    // Saves made in the install folder came along; the ROM is big-endian.
    QCOMPARE(readFile(QDir(folder).filePath(QStringLiteral("saves/slot1.sav"))), QByteArray("save"));
    QVERIFY(QFileInfo::exists(QDir(folder).filePath(QStringLiteral("mods.json"))));
    QCOMPARE(readFile(QDir(folder).filePath(QStringLiteral("testsnap.z64"))), rom);
    QCOMPARE(preparer.readiness(project, game, install, opts).value("state").toString(),
             QStringLiteral("has_copy"));

    // With preparing off the launcher is still pointed outside its install.
    QTemporaryDir other;
    LaunchPreparer::Options off = options(other);
    off.prepareFiles = false;
    const LaunchPreparer::Plan offPlan = preparer.prepare(project, game, install, off);
    const QString offFolder = QDir(off.dataHome).filePath(QStringLiteral("TestSnap"));
    QCOMPARE(offPlan.environment.value(QStringLiteral("TEST_DATA_DIR")), offFolder);
    QVERIFY(!QFileInfo::exists(QDir(offFolder).filePath(QStringLiteral("testsnap.z64"))));
}

void LaunchPreparerTest::romFolderPassesThePlacedRomOnlyWhenItMatches()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QByteArray rom = makeRom("TEST GAME", 'E');
    LaunchPreparer::Options opts = options(root);
    const QString game = QDir(root.path()).filePath(QStringLiteral("library/Test Kids (USA).z64"));
    QVERIFY(writeFile(game, rom));
    LaunchPreparer preparer;

    // Another game: no argument, so the launcher asks as usual.
    const QVariantMap wrong = romArgumentProject(QStringLiteral("0123456789ABCDEF"));
    LaunchPreparer::Plan plan = preparer.prepare(wrong, game, QString(), opts);
    QVERIFY(plan.arguments.isEmpty());
    // No romName in the recipe: a mismatch reads as the wrong copy, not another game.
    QCOMPARE(preparer.readiness(wrong, game, QString(), opts).value("state").toString(),
             QStringLiteral("wrong_version"));

    const QVariantMap project = romArgumentProject(RomInspector::inspectN64(rom).xxh3Hex());
    plan = preparer.prepare(project, game, QString(), opts);
    const QString folder = QDir(opts.dataHome).filePath(QStringLiteral("TestKids"));
    const QString placed = QDir(folder).filePath(QStringLiteral("rom/testkids.us.z64"));
    QCOMPARE(readFile(placed), rom);
    QCOMPARE(plan.arguments, QStringList{placed});
    QCOMPARE(LaunchPreparer::savesFolder(project.value("launch").toMap(), QString(), opts),
             QDir(folder).filePath(QStringLiteral("userdata/saves")));
}

void LaunchPreparerTest::romFolderInTheInstallFolderBySha1()
{
    // goldeneye-pc-port-like: the ROM goes into data/ beside the program, and
    // the port publishes only a SHA-1 of the ROM.
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QByteArray rom = makeRom("TEST GAME", 'E');
    const QString sha1 = QString::fromLatin1(QCryptographicHash::hash(rom, QCryptographicHash::Sha1).toHex());
    QCOMPARE(RomInspector::inspectN64(rom).sha1, sha1);
    QVariantMap project = snapProject(QString());
    QVariantMap launch = project.value("launch").toMap();
    launch.remove(QStringLiteral("environment"));
    launch.remove(QStringLiteral("romXxh3"));
    launch.insert(QStringLiteral("dataFolder"), QString());
    launch.insert(QStringLiteral("installFolder"), true);
    launch.insert(QStringLiteral("romFileName"), QStringLiteral("data/test.ntsc-final.z64"));
    launch.insert(QStringLiteral("romSha1"), sha1);
    project.insert(QStringLiteral("launch"), launch);
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/test"));
    QVERIFY(QDir().mkpath(install));
    const QString game = QDir(root.path()).filePath(QStringLiteral("library/Test (USA).z64"));
    QVERIFY(writeFile(game, rom));
    LaunchPreparer preparer;
    LaunchPreparer::Options opts = options(root);
    QCOMPARE(preparer.readiness(project, game, install, opts).value("state").toString(), QStringLiteral("ready"));
    preparer.prepare(project, game, install, opts);
    QCOMPARE(readFile(QDir(install).filePath(QStringLiteral("data/test.ntsc-final.z64"))), rom);

    // Another ROM is not copied.
    QVERIFY(QFile::remove(QDir(install).filePath(QStringLiteral("data/test.ntsc-final.z64"))));
    QVERIFY(writeFile(game, makeRom("TEST GAME", 'E', 1)));
    preparer.prepare(project, game, install, opts);
    QVERIFY(!QFileInfo::exists(QDir(install).filePath(QStringLiteral("data/test.ntsc-final.z64"))));
}

void LaunchPreparerTest::selectFileKeyValueInSdlFolders()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("selectfile")},
        {QStringLiteral("selectFiles"), QVariantList{
            QVariantMap{{QStringLiteral("folder"), QStringLiteral("userdata")}, {QStringLiteral("appName"), QStringLiteral("game")},
                        {QStringLiteral("appOrg"), QStringLiteral("org")},
                        {QStringLiteral("portableMarker"), QStringLiteral("portable.txt")},
                        {QStringLiteral("markerBesideAppImage"), true},
                        {QStringLiteral("file"), QStringLiteral("app.ini")},
                        {QStringLiteral("format"), QStringLiteral("keyvalue")}, {QStringLiteral("key"), QStringLiteral("rom_path")}}}}});
    const QString game = QDir(root.path()).filePath(QStringLiteral("library/Test.iso"));
    QVERIFY(writeFile(game, QByteArray("disc")));
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/test"));
    QVERIFY(QDir().mkpath(install));
    LaunchPreparer preparer;

    // Linux: SDL leaves the organization out. Other lines stay.
    LaunchPreparer::Options opts = options(root);
    opts.executablePath = QDir(install).filePath(QStringLiteral("Test.AppImage"));
    const QString linuxFile = QDir(opts.dataHome).filePath(QStringLiteral("game/app.ini"));
    QVERIFY(writeFile(linuxFile, QByteArray("volume=5\nrom_path=/old.iso\n")));
    preparer.prepare(project, game, install, opts);
    QCOMPARE(readFile(linuxFile), QByteArray("volume=5\nrom_path=") + game.toUtf8() + QByteArray("\n"));

    // This launcher looks for portable.txt beside the AppImage file too.
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral("portable.txt")), QByteArray()));
    preparer.prepare(project, game, install, opts);
    QCOMPARE(readFile(QDir(install).filePath(QStringLiteral("app.ini"))), QByteArray("rom_path=") + game.toUtf8() + QByteArray("\n"));
    QVERIFY(QFile::remove(QDir(install).filePath(QStringLiteral("portable.txt"))));

    // Windows: %APPDATA%\org\game, with backslashes escaped.
    opts.system = QStringLiteral("windows");
    opts.appData = QDir(root.path()).filePath(QStringLiteral("AppData/Roaming"));
    opts.executablePath = QDir(install).filePath(QStringLiteral("Test.exe"));
    opts.winePaths = true;
    preparer.prepare(project, game, install, opts);
    const QString wine = QStringLiteral("Z:") + QString(game).replace(QLatin1Char('/'), QLatin1Char('\\'));
    QCOMPARE(readFile(QDir(opts.appData).filePath(QStringLiteral("org/game/app.ini"))),
             QByteArray("rom_path=") + QString(wine).replace(QStringLiteral("\\"), QStringLiteral("\\\\")).toUtf8() + QByteArray("\n"));
}

void LaunchPreparerTest::discArgumentPassesTheGameFile()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    LaunchPreparer::Options opts = options(root);
    const QString disc = QDir(root.path()).filePath(QStringLiteral("library/Test Mansion (USA).rvz"));
    QVERIFY(writeFile(disc, QByteArray("disc image")));
    LaunchPreparer preparer;

    const QVariantMap readiness = preparer.readiness(discProject(), disc, QString(), opts);
    QCOMPARE(readiness.value("state").toString(), QStringLiteral("ready"));
    QVERIFY(readiness.value("detail").toString().contains(QStringLiteral("first start")));
    LaunchPreparer::Plan plan = preparer.prepare(discProject(), disc, QString(), opts);
    QCOMPARE(plan.arguments, (QStringList{QStringLiteral("--disc"), disc}));
    QVERIFY(plan.environment.isEmpty());
    QCOMPARE(readFile(disc), QByteArray("disc image")); // nothing copied or changed

    // A format the launcher doesn't read, or preparing off: no arguments.
    const QString zip = QDir(root.path()).filePath(QStringLiteral("library/Test Mansion.zip"));
    QVERIFY(writeFile(zip, QByteArray("zip")));
    QCOMPARE(preparer.readiness(discProject(), zip, QString(), opts).value("state").toString(),
             QStringLiteral("wrong_file"));
    QVERIFY(preparer.prepare(discProject(), zip, QString(), opts).arguments.isEmpty());
    opts.prepareFiles = false;
    QVERIFY(preparer.prepare(discProject(), disc, QString(), opts).arguments.isEmpty());
}

void LaunchPreparerTest::fileArgumentPassesTheRom()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    LaunchPreparer::Options opts = options(root);
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("fileargument")},
        {QStringLiteral("arguments"), QStringList{QStringLiteral("--rom"), QStringLiteral("{gamePath}")}},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("sfc"), QStringLiteral("smc")}}});
    const QString rom = QDir(root.path()).filePath(QStringLiteral("library/Test (Japan, USA) (En,Ja).sfc"));
    QVERIFY(writeFile(rom, QByteArray("rom")));
    LaunchPreparer preparer;
    QCOMPARE(preparer.readiness(project, rom, QString(), opts).value("state").toString(), QStringLiteral("ready"));
    QCOMPARE(preparer.prepare(project, rom, QString(), opts).arguments, (QStringList{QStringLiteral("--rom"), rom}));
    const QString other = QDir(root.path()).filePath(QStringLiteral("library/Test.zip"));
    QVERIFY(writeFile(other, QByteArray("zip")));
    const QVariantMap wrong = preparer.readiness(project, other, QString(), opts);
    QCOMPARE(wrong.value("state").toString(), QStringLiteral("wrong_file"));
    QVERIFY(wrong.value("detail").toString().contains(QStringLiteral("sfc, smc files")));

    // Its own arguments for the Windows launcher (also through Wine).
    QVariantMap launch = project.value(QStringLiteral("launch")).toMap();
    launch.insert(QStringLiteral("arguments"), QStringList{QStringLiteral("--launcher"), QStringLiteral("--rom"),
                                                           QStringLiteral("{gamePath}")});
    launch.insert(QStringLiteral("windowsArguments"), QStringList{QStringLiteral("--rom"), QStringLiteral("{gamePath}")});
    project.insert(QStringLiteral("launch"), launch);
    QCOMPARE(preparer.prepare(project, rom, QString(), opts).arguments,
             (QStringList{QStringLiteral("--launcher"), QStringLiteral("--rom"), rom}));
    LaunchPreparer::Options windows = opts;
    windows.system = QStringLiteral("windows");
    QCOMPARE(preparer.prepare(project, rom, QString(), windows).arguments,
             (QStringList{QStringLiteral("--rom"), QDir::toNativeSeparators(rom)}));
}

void LaunchPreparerTest::fileArgumentCanPassTheGamesFolder()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    LaunchPreparer::Options opts = options(root);
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("fileargument")},
        {QStringLiteral("arguments"), QStringList{QStringLiteral("-data"), QStringLiteral("{gameFolder}")}},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("cue"), QStringLiteral("bin")}}});
    const QString cue = QDir(root.path()).filePath(QStringLiteral("library/Silent Hill/Silent Hill (USA).cue"));
    QVERIFY(writeFile(cue, QByteArray("cue")));
    LaunchPreparer preparer;
    QCOMPARE(preparer.prepare(project, cue, QString(), opts).arguments,
             (QStringList{QStringLiteral("-data"), QFileInfo(cue).absolutePath()}));
}

void LaunchPreparerTest::prepareStepRunsUntilItsFileExists()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    LaunchPreparer::Options opts = options(root);
    const QString install = QDir(root.path()).filePath(QStringLiteral("install"));
    QVERIFY(QDir().mkpath(install));
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("discargument")},
        {QStringLiteral("arguments"), QStringList{}},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("iso")}},
        {QStringLiteral("prepare"), QVariantMap{
            {QStringLiteral("arguments"), QStringList{QStringLiteral("--iso"), QStringLiteral("{gamePath}"),
                                                      QStringLiteral("--setup-only")}},
            {QStringLiteral("done"), QStringLiteral("game/setup.json")}}}});
    const QString disc = QDir(root.path()).filePath(QStringLiteral("library/Wario World.iso"));
    QVERIFY(writeFile(disc, QByteArray("disc")));
    LaunchPreparer preparer;

    LaunchPreparer::Plan first = preparer.prepare(project, disc, install, opts);
    QVERIFY(first.prepareFirst);
    QCOMPARE(first.prepareArguments, (QStringList{QStringLiteral("--iso"), disc, QStringLiteral("--setup-only")}));
    QCOMPARE(first.preparedFile, QDir(install).filePath(QStringLiteral("game/setup.json")));
    QVERIFY(first.arguments.isEmpty());

    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral("game/setup.json")), QByteArray("{}")));
    LaunchPreparer::Plan later = preparer.prepare(project, disc, install, opts);
    QVERIFY(!later.prepareFirst);
    QVERIFY(later.prepareArguments.isEmpty());
}

void LaunchPreparerTest::registryValueIsPlannedForWindowsLaunchers()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("selectfile")},
        {QStringLiteral("arguments"), QStringList{}},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("gba")}},
        {QStringLiteral("selectFiles"), QVariantList{}},
        {QStringLiteral("windowsRegistry"), QVariantMap{
            {QStringLiteral("key"), QStringLiteral("Software\\Example\\Launcher")},
            {QStringLiteral("value"), QStringLiteral("RomPath")}}}});
    const QString rom = QDir(root.path()).filePath(QStringLiteral("library/Game.gba"));
    QVERIFY(writeFile(rom, QByteArray("rom")));
    LaunchPreparer preparer;

    LaunchPreparer::Options windows = options(root);
    windows.system = QStringLiteral("windows");
    const LaunchPreparer::Plan plan = preparer.prepare(project, rom, root.path(), windows);
    QCOMPARE(plan.registryValues.size(), 1);
    const QVariantMap value = plan.registryValues.first().toMap();
    QCOMPARE(value.value(QStringLiteral("value")).toString(), QStringLiteral("RomPath"));
    QCOMPARE(value.value(QStringLiteral("data")).toString(), QDir::toNativeSeparators(rom));

    LaunchPreparer::Options linuxOptions = options(root);
    linuxOptions.system = QStringLiteral("linux");
    QVERIFY(preparer.prepare(project, rom, root.path(), linuxOptions).registryValues.isEmpty());
}

void LaunchPreparerTest::userDataFolderCanKeepTheOrganizationOnLinux()
{
    // Wario Land 4's Linux launcher remembers its ROM in
    // ~/.local/share/biorhythmicstudios/warioland4/launcher_rom.txt.
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const LaunchPreparer::Options opts = options(root);
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("selectfile")},
        {QStringLiteral("arguments"), QStringList{}},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("gba")}},
        {QStringLiteral("selectFiles"), QVariantList{QVariantMap{
            {QStringLiteral("folder"), QStringLiteral("userdata")},
            {QStringLiteral("appOrg"), QStringLiteral("biorhythmicstudios")},
            {QStringLiteral("appName"), QStringLiteral("warioland4")},
            {QStringLiteral("linuxBase"), QStringLiteral("data")},
            {QStringLiteral("linuxUsesOrg"), true},
            {QStringLiteral("file"), QStringLiteral("launcher_rom.txt")},
            {QStringLiteral("format"), QStringLiteral("firstline")}}}}});
    const QString rom = QDir(root.path()).filePath(QStringLiteral("library/Wario Land 4 (USA).gba"));
    QVERIFY(writeFile(rom, QByteArray("rom")));
    LaunchPreparer preparer;
    preparer.prepare(project, rom, root.path(), opts);
    QFile remembered(QDir(opts.dataHome).filePath(QStringLiteral("biorhythmicstudios/warioland4/launcher_rom.txt")));
    QVERIFY(remembered.open(QIODevice::ReadOnly));
    QCOMPARE(QString::fromUtf8(remembered.readAll()).trimmed(), rom);
}

void LaunchPreparerTest::projectLaunchStepsPrepareThenStart()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const LaunchPreparer::Options opts = options(root);
    const QString install = QDir(root.path()).filePath(QStringLiteral("install"));
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral("Launcher")), QByteArray("x")));
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral("data/Game")), QByteArray("x")));
    // A project's own steps, as its recomplauncher.json has them.
    const QByteArray manifest = R"({
        "format": 1,
        "prepare": {"program": ["Launcher.exe", "Launcher"],
                    "args": ["--prepare", "--game={input:game}", "--second={input:disc2}"],
                    "done": ["{install}/data/Disc/main.dol"]},
        "start": {"program": ["data/Game.exe", "data/Game"], "args": ["--data", "{install}/data"],
                  "env": {"GAME_ISO": "{game}"}}
    })";
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral(".recompstation-launch.json")), manifest));
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("recomplauncher")},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("iso")}}});
    const QString disc = QDir(root.path()).filePath(QStringLiteral("library/Game.iso"));
    QVERIFY(writeFile(disc, QByteArray("disc")));
    LaunchPreparer preparer;

    const LaunchPreparer::Plan first = preparer.prepare(project, disc, install, opts);
    QVERIFY(first.prepareFirst);
    QCOMPARE(first.prepareProgram, QDir(install).filePath(QStringLiteral("Launcher")));
    // The second disc's argument is left out: there's only one game file.
    QCOMPARE(first.prepareArguments, (QStringList{QStringLiteral("--prepare"), QStringLiteral("--game=") + disc}));
    QCOMPARE(first.startProgram, QDir(install).filePath(QStringLiteral("data/Game")));
    QCOMPARE(first.arguments, (QStringList{QStringLiteral("--data"), QDir(install).filePath(QStringLiteral("data"))}));
    QCOMPARE(first.environment.value(QStringLiteral("GAME_ISO")), disc);

    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral("data/Disc/main.dol")), QByteArray("dol")));
    QVERIFY(!preparer.prepare(project, disc, install, opts).prepareFirst);

    // Steps that need something RecompStation can't fill in aren't used.
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral(".recompstation-launch.json")),
                      R"({"format": 1, "start": {"program": ["Launcher"], "args": ["--saves={config}/x"]}})"));
    const LaunchPreparer::Plan unusable = preparer.prepare(project, disc, install, opts);
    QVERIFY(unusable.arguments.isEmpty());
    QVERIFY(unusable.startProgram.isEmpty());
}

void LaunchPreparerTest::projectLaunchStepsDataAndLocalFolders()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const LaunchPreparer::Options opts = options(root);
    const QString install = QDir(root.path()).filePath(QStringLiteral("install"));
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral("game")), QByteArray("x")));
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("recomplauncher")},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("iso")}}});
    const QString disc = QDir(root.path()).filePath(QStringLiteral("library/Game.iso"));
    QVERIFY(writeFile(disc, QByteArray("disc")));
    LaunchPreparer preparer;

    // {data} (Fire Emblem: Path of Radiance): a player-data folder in the
    // install, also handed over in RECOMPLAUNCHER_DATA; its done file is there.
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral(".recompstation-launch.json")), R"({"format": 1,
        "prepare": {"program": ["game"], "args": ["prepare", "--game", "{game}", "--data", "{data}"], "done": ["{data}/prepared.json"]},
        "start": {"program": ["game"], "args": ["run", "--data", "{data}"]}})"));
    const QString data = QDir(install).filePath(QStringLiteral("player-data"));
    LaunchPreparer::Plan plan = preparer.prepare(project, disc, install, opts);
    QVERIFY(plan.prepareFirst);
    QCOMPARE(plan.prepareArguments, (QStringList{QStringLiteral("prepare"), QStringLiteral("--game"), disc,
                                                 QStringLiteral("--data"), data}));
    QCOMPARE(plan.arguments, (QStringList{QStringLiteral("run"), QStringLiteral("--data"), data}));
    QCOMPARE(plan.environment.value(QStringLiteral("RECOMPLAUNCHER_DATA")), data);
    QVERIFY(QFileInfo(data).isDir());
    QVERIFY(writeFile(QDir(data).filePath(QStringLiteral("prepared.json")), QByteArray("{}")));
    QVERIFY(!preparer.prepare(project, disc, install, opts).prepareFirst);

    // {local} (Harvest Moon: Magical Melody): its done file in its own
    // per-user folder counts; it isn't handed over, and no variable is set.
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral(".recompstation-launch.json")), R"({"format": 1,
        "prepare": {"program": ["game"], "args": ["--prepare", "{game}"], "done": ["{local}/Harvest/prepared.json"]},
        "start": {"program": ["game"], "args": ["--play"]}})"));
    plan = preparer.prepare(project, disc, install, opts);
    QVERIFY(plan.prepareFirst);
    QVERIFY(!plan.environment.contains(QStringLiteral("RECOMPLAUNCHER_DATA")));
    QVERIFY(writeFile(QDir(opts.dataHome).filePath(QStringLiteral("Harvest/prepared.json")), QByteArray("{}")));
    plan = preparer.prepare(project, disc, install, opts);
    QVERIFY(!plan.prepareFirst);
    QCOMPARE(plan.arguments, QStringList{QStringLiteral("--play")});
    // A {local} path in what the launcher is given: not filled in.
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral(".recompstation-launch.json")),
                      R"({"format": 1, "start": {"program": ["game"], "args": ["--saves={local}/x"]}})"));
    QVERIFY(preparer.prepare(project, disc, install, opts).startProgram.isEmpty());
}

void LaunchPreparerTest::projectLaunchStepsFoundFromTheLaunchersSubfolder()
{
    // Billy Hatcher's tar.gz keeps its program in a folder of its own, and
    // RecompStation starts from that folder: the steps beside the install
    // (marked by .recompstation-install) are still found (2026-12-26).
    QTemporaryDir root;
    QVERIFY(root.isValid());
    LaunchPreparer::Options opts = options(root);
    const QString install = QDir(root.path()).filePath(QStringLiteral("install"));
    const QString inner = QDir(install).filePath(QStringLiteral("Billy-0.6.1-linux"));
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral(".recompstation-install")), QByteArray("{}")));
    QVERIFY(writeFile(QDir(inner).filePath(QStringLiteral("Play Billy")), QByteArray("x")));
    opts.executablePath = QDir(inner).filePath(QStringLiteral("Play Billy"));
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral(".recompstation-launch.json")), R"({"format": 1,
        "prepare": {"program": ["Play Billy.exe", "Play Billy"], "args": ["--prepare", "--disc=game:{input:game}", "--files-folder={input:files}"], "done": ["{data}/built.txt"]},
        "start": {"program": ["Play Billy.exe", "Play Billy"], "args": ["--play"]}})"));
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("recomplauncher")},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("rvz")}}});
    const QString disc = QDir(root.path()).filePath(QStringLiteral("library/Billy.rvz"));
    QVERIFY(writeFile(disc, QByteArray("disc")));
    LaunchPreparer preparer;
    const LaunchPreparer::Plan plan = preparer.prepare(project, disc, inner, opts);
    QVERIFY(plan.prepareFirst);
    QCOMPARE(plan.prepareProgram, QDir(inner).filePath(QStringLiteral("Play Billy")));
    QCOMPARE(plan.prepareArguments, (QStringList{QStringLiteral("--prepare"), QStringLiteral("--disc=game:") + disc}));
    QCOMPARE(plan.arguments, QStringList{QStringLiteral("--play")});
    QCOMPARE(plan.environment.value(QStringLiteral("RECOMPLAUNCHER_DATA")), QDir(inner).filePath(QStringLiteral("player-data")));
}

void LaunchPreparerTest::projectLaunchStepsInTheLaunchersOwnFolder()
{
    // A Windows zip that keeps its program in a folder of its own: the
    // steps' programs and {install} are that folder. An argument the recipe
    // leaves out isn't passed.
    QTemporaryDir root;
    QVERIFY(root.isValid());
    LaunchPreparer::Options opts = options(root);
    opts.system = QStringLiteral("windows");
    const QString install = QDir(root.path()).filePath(QStringLiteral("install"));
    const QString folder = QDir(install).filePath(QStringLiteral("SonicColorsRecomp"));
    QVERIFY(writeFile(QDir(folder).filePath(QStringLiteral("SonicColorsRecomp.exe")), QByteArray("x")));
    opts.executablePath = QDir(folder).filePath(QStringLiteral("SonicColorsRecomp.exe"));
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral(".recompstation-launch.json")), R"({
        "format": 1,
        "prepare": {"program": ["SonicColorsRecomp.exe", "usr/bin/SonicColorsRecomp"],
                    "args": ["--prepare", "--game={game}", "--data={install}/game/extracted/DATA"],
                    "done": ["{install}/game/extracted/DATA/sys/main.dol"]},
        "start": {"program": ["SonicColorsRecomp.exe", "usr/bin/SonicColorsRecomp"],
                  "args": ["--skip-launcher", "--data", "{install}/game/extracted/DATA"]}
    })"));
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("recomplauncher")},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("iso")}},
        {QStringLiteral("leaveOutArguments"), QStringList{QStringLiteral("--skip-launcher")}}});
    const QString disc = QDir(root.path()).filePath(QStringLiteral("library/Colours.iso"));
    QVERIFY(writeFile(disc, QByteArray("disc")));
    LaunchPreparer preparer;

    LaunchPreparer::Plan plan = preparer.prepare(project, disc, install, opts);
    QVERIFY(plan.prepareFirst);
    QCOMPARE(plan.prepareProgram, opts.executablePath);
    QCOMPARE(plan.startProgram, opts.executablePath);
    const QString data = QDir::toNativeSeparators(folder) + QStringLiteral("/game/extracted/DATA");
    QCOMPARE(plan.arguments, (QStringList{QStringLiteral("--data"), data}));
    QCOMPARE(plan.preparedFile, QDir(folder).filePath(QStringLiteral("game/extracted/DATA/sys/main.dol")));

    // Set up already (by the launcher itself, or an earlier Play): it opens
    // without extracting the disc again.
    QVERIFY(writeFile(QDir(folder).filePath(QStringLiteral("game/extracted/DATA/sys/main.dol")), QByteArray("dol")));
    QVERIFY(!preparer.prepare(project, disc, install, opts).prepareFirst);
}

void LaunchPreparerTest::placesEveryDiscOfAMultiDiscGame()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    LaunchPreparer::Options opts = options(root);
    const QString install = QDir(root.path()).filePath(QStringLiteral("install"));
    QVERIFY(QDir().mkpath(install));
    const QString library = QDir(root.path()).filePath(QStringLiteral("library"));
    // Disc 1 as a .cue with its track, disc 2 missing, disc 3 as a .chd.
    QVERIFY(writeFile(QDir(library).filePath(QStringLiteral("FF7 (Disc 1).cue")),
                      "FILE \"FF7 (Disc 1).bin\" BINARY\n  TRACK 01 MODE2/2352\n"));
    QVERIFY(writeFile(QDir(library).filePath(QStringLiteral("FF7 (Disc 1).bin")), QByteArray("bin")));
    QVERIFY(writeFile(QDir(library).filePath(QStringLiteral("FF7 (Disc 3).chd")), QByteArray("chd")));
    opts.discPaths = {QDir(library).filePath(QStringLiteral("FF7 (Disc 1).cue")), QString(),
                      QDir(library).filePath(QStringLiteral("FF7 (Disc 3).chd"))};
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("placefile")},
        {QStringLiteral("arguments"), QVariantList{}},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("chd"), QStringLiteral("cue")}},
        {QStringLiteral("placeFile"), QVariantMap{
            {QStringLiteral("folder"), QStringLiteral("launcher")},
            {QStringLiteral("file"), QStringLiteral("discs/Disc {n}.{ext}")}}}});
    LaunchPreparer preparer;
    preparer.prepare(project, opts.discPaths.first(), install, opts);
    QVERIFY(QFileInfo::exists(QDir(install).filePath(QStringLiteral("discs/Disc 1.cue"))));
    QCOMPARE(readFile(QDir(install).filePath(QStringLiteral("discs/FF7 (Disc 1).bin"))), QByteArray("bin"));
    QVERIFY(!QFileInfo::exists(QDir(install).filePath(QStringLiteral("discs/Disc 2.cue"))));
    QCOMPARE(readFile(QDir(install).filePath(QStringLiteral("discs/Disc 3.chd"))), QByteArray("chd"));
}

void LaunchPreparerTest::handsOverTheBiosToo()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    LaunchPreparer::Options opts = options(root);
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/test"));
    QVERIFY(QDir().mkpath(install));
    opts.executablePath = QDir(install).filePath(QStringLiteral("test"));
    const QString rom = QDir(root.path()).filePath(QStringLiteral("library/GBA/Game (USA).gba"));
    QVERIFY(writeFile(rom, QByteArray("rom")));
    // The preparer doesn't check the BIOS itself: GameLaunchManager only
    // passes one BiosLocator recognised.
    const QString bios = QDir(root.path()).filePath(QStringLiteral("library/GBA/gba_bios.bin"));
    QVERIFY(writeFile(bios, QByteArray("bios")));
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("selectfile")},
        {QStringLiteral("arguments"), QStringList{QStringLiteral("--launcher")}},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("gba")}},
        {QStringLiteral("selectFiles"), QVariantList{
            QVariantMap{{QStringLiteral("folder"), QStringLiteral("launcher")}, {QStringLiteral("file"), QStringLiteral("rom.cfg")},
                        {QStringLiteral("format"), QStringLiteral("firstline")}}}},
        {QStringLiteral("bios"), QVariantMap{
            {QStringLiteral("system"), QStringLiteral("gba")}, {QStringLiteral("required"), true},
            {QStringLiteral("selectFile"), QVariantMap{
                {QStringLiteral("folder"), QStringLiteral("launcher")}, {QStringLiteral("file"), QStringLiteral("bios.cfg")},
                {QStringLiteral("format"), QStringLiteral("firstline")}}}}}});

    LaunchPreparer preparer;
    // No BIOS found: the game is still selected, and a warning says where to put one.
    LaunchPreparer::Plan plan = preparer.prepare(project, rom, install, opts);
    QCOMPARE(readFile(QDir(install).filePath(QStringLiteral("rom.cfg"))), (rom + QLatin1Char('\n')).toUtf8());
    QVERIFY(!QFileInfo::exists(QDir(install).filePath(QStringLiteral("bios.cfg"))));
    QCOMPARE(plan.steps.size(), 2);
    QCOMPARE(plan.steps.at(1).toMap().value("title").toString(), QStringLiteral("No GBA BIOS found"));
    QVERIFY(plan.steps.at(1).toMap().value("warning").toBool());

    // Found: written beside the ROM's file, the same way.
    opts.biosPath = bios;
    plan = preparer.prepare(project, rom, install, opts);
    QCOMPARE(readFile(QDir(install).filePath(QStringLiteral("bios.cfg"))), (bios + QLatin1Char('\n')).toUtf8());
    QCOMPARE(plan.steps.at(1).toMap().value("title").toString(), QStringLiteral("Selected your GBA BIOS in the launcher"));
    QCOMPARE(plan.arguments, QStringList{QStringLiteral("--launcher")});

    // Through Wine, as a Z:\ path like the game's.
    opts.winePaths = true;
    preparer.prepare(project, rom, install, opts);
    QVERIFY(readFile(QDir(install).filePath(QStringLiteral("bios.cfg"))).startsWith("Z:"));
    opts.winePaths = false;

    // An optional BIOS that isn't there: no warning.
    QVariantMap optional = project;
    QVariantMap launch = optional.value(QStringLiteral("launch")).toMap();
    QVariantMap biosEntry = launch.value(QStringLiteral("bios")).toMap();
    biosEntry.insert(QStringLiteral("required"), false);
    launch.insert(QStringLiteral("bios"), biosEntry);
    optional.insert(QStringLiteral("launch"), launch);
    opts.biosPath.clear();
    plan = preparer.prepare(optional, rom, install, opts);
    QCOMPARE(plan.steps.size(), 1);

    // Placed where the launcher looks (Knight of Lodis: gba_bios.bin beside its ROM).
    biosEntry.remove(QStringLiteral("selectFile"));
    biosEntry.insert(QStringLiteral("placeFile"), QVariantMap{
        {QStringLiteral("folder"), QStringLiteral("userdata")}, {QStringLiteral("appName"), QStringLiteral("test")},
        {QStringLiteral("file"), QStringLiteral("gba_bios.bin")}});
    launch.insert(QStringLiteral("bios"), biosEntry);
    optional.insert(QStringLiteral("launch"), launch);
    opts.biosPath = bios;
    plan = preparer.prepare(optional, rom, install, opts);
    QCOMPARE(readFile(QDir(opts.dataHome).filePath(QStringLiteral("test/gba_bios.bin"))), QByteArray("bios"));
    QCOMPARE(plan.steps.last().toMap().value("title").toString(), QStringLiteral("Gave your GBA BIOS to the launcher"));

    // Preparing off: nothing is written.
    opts.prepareFiles = false;
    QVERIFY(QFile::remove(QDir(install).filePath(QStringLiteral("bios.cfg"))));
    preparer.prepare(project, rom, install, opts);
    QVERIFY(!QFileInfo::exists(QDir(install).filePath(QStringLiteral("bios.cfg"))));
}

void LaunchPreparerTest::findsOnlyTheRetailGbaBios()
{
    // The retail BIOS can't be part of the tests, so only what isn't one is
    // checked here: a 16 KB file with other contents, and files of other sizes.
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString folder = QDir(root.path()).filePath(QStringLiteral("GBA"));
    QVERIFY(writeFile(QDir(folder).filePath(QStringLiteral("gba_bios.bin")), QByteArray(16 * 1024, '\0')));
    QVERIFY(writeFile(QDir(folder).filePath(QStringLiteral("sub/bios.bin")), QByteArray(16 * 1024 + 1, 'x')));
    QVERIFY(writeFile(QDir(folder).filePath(QStringLiteral("Game.gba")), QByteArray(4096, 'g')));
    QVERIFY(!BiosLocator::isGbaBios(QDir(folder).filePath(QStringLiteral("gba_bios.bin"))));
    QVERIFY(BiosLocator::findGbaBios(folder).isEmpty());
    QVERIFY(BiosLocator::findGbaBios(QDir(root.path()).filePath(QStringLiteral("missing"))).isEmpty());
    QVERIFY(BiosLocator::findGbaBios(QString()).isEmpty());
    QCOMPARE(QByteArray(BiosLocator::kGbaBiosSha1).size(), 40);

    // The PS1 BIOS (SCPH-1001) the same way: a 512 KB file with other contents isn't it,
    // and a GBA folder's files are never taken for one.
    const QString ps1 = QDir(root.path()).filePath(QStringLiteral("PS1"));
    QVERIFY(writeFile(QDir(ps1).filePath(QStringLiteral("SCPH1001.BIN")), QByteArray(512 * 1024, '\0')));
    QVERIFY(!BiosLocator::isBios(QStringLiteral("ps1"), QDir(ps1).filePath(QStringLiteral("SCPH1001.BIN"))));
    QVERIFY(BiosLocator::findBios(QStringLiteral("ps1"), ps1).isEmpty());
    QVERIFY(BiosLocator::findBios(QStringLiteral("snes"), ps1).isEmpty());
    QCOMPARE(QByteArray(BiosLocator::kPs1BiosSha256).size(), 64);
    QCOMPARE(BiosLocator::libraryFolder(QStringLiteral("ps1")), QStringLiteral("PS1"));
    QCOMPARE(BiosLocator::displayName(QStringLiteral("ps1")), QStringLiteral("PS1 BIOS"));
}

void LaunchPreparerTest::selectFileChoosesTheGameWithoutStartingIt()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    LaunchPreparer::Options opts = options(root);
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/test"));
    QVERIFY(QDir().mkpath(install));
    opts.executablePath = QDir(install).filePath(QStringLiteral("Test.AppImage"));
    QVERIFY(writeFile(QDir(install).filePath(QStringLiteral("portable.txt")), QByteArray()));
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("selectfile")},
        {QStringLiteral("arguments"), QStringList{QStringLiteral("--launcher")}},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("iso")}},
        {QStringLiteral("selectFiles"), QVariantList{
            QVariantMap{{QStringLiteral("folder"), QStringLiteral("launcher")}, {QStringLiteral("file"), QStringLiteral("rom.cfg")},
                        {QStringLiteral("format"), QStringLiteral("firstline")}},
            QVariantMap{{QStringLiteral("folder"), QStringLiteral("userdata")}, {QStringLiteral("appName"), QStringLiteral("test")},
                        {QStringLiteral("portableMarker"), QStringLiteral("portable.txt")},
                        {QStringLiteral("portableSubfolder"), QStringLiteral("user")},
                        {QStringLiteral("file"), QStringLiteral("launcher.cfg")},
                        {QStringLiteral("format"), QStringLiteral("quotedkey")}, {QStringLiteral("key"), QStringLiteral("disc")}},
            QVariantMap{{QStringLiteral("folder"), QStringLiteral("userdata")}, {QStringLiteral("appName"), QStringLiteral("test")},
                        {QStringLiteral("file"), QStringLiteral("library.txt")},
                        {QStringLiteral("format"), QStringLiteral("listline")}}}}});
    const QString disc = QDir(root.path()).filePath(QStringLiteral("library/Test Disc.iso"));
    QVERIFY(writeFile(disc, QByteArray("disc")));
    // The launcher's own settings stay as they were, except the disc line.
    const QString settingsFolder = QDir(opts.dataHome).filePath(QStringLiteral("test"));
    QVERIFY(writeFile(QDir(settingsFolder).filePath(QStringLiteral("launcher.cfg")),
                      QByteArray("vsync 1\ndisc \"/old.iso\"\nfullscreen 0\n")));
    QVERIFY(writeFile(QDir(settingsFolder).filePath(QStringLiteral("library.txt")), QByteArray("/other.iso\r\n")));

    LaunchPreparer preparer;
    const QVariantMap ready = preparer.readiness(project, disc, install, opts);
    QCOMPARE(ready.value("state").toString(), QStringLiteral("ready"));
    QVERIFY(ready.value("detail").toString().contains(QStringLiteral("already selected")));
    const LaunchPreparer::Plan plan = preparer.prepare(project, disc, install, opts);
    QCOMPARE(plan.arguments, QStringList{QStringLiteral("--launcher")}); // never the game itself
    QCOMPARE(readFile(QDir(install).filePath(QStringLiteral("rom.cfg"))), (disc + QLatin1Char('\n')).toUtf8());
    // An AppImage's portable marker isn't seen by the launcher: the SDL folder is used.
    QCOMPARE(readFile(QDir(settingsFolder).filePath(QStringLiteral("launcher.cfg"))),
             QByteArray("vsync 1\ndisc \"") + disc.toUtf8() + QByteArray("\"\nfullscreen 0\n"));
    QCOMPARE(readFile(QDir(settingsFolder).filePath(QStringLiteral("library.txt"))),
             QByteArray("/other.iso\r\n") + disc.toUtf8() + QByteArray("\n"));
    QCOMPARE(plan.steps.size(), 1);
    QCOMPARE(plan.steps.first().toMap().value("title").toString(), QStringLiteral("Selected your copy in the launcher"));

    // Starting again changes nothing: the disc is listed once.
    preparer.prepare(project, disc, install, opts);
    QCOMPARE(readFile(QDir(settingsFolder).filePath(QStringLiteral("library.txt"))),
             QByteArray("/other.iso\r\n") + disc.toUtf8() + QByteArray("\n"));

    // A portable copy (not an AppImage) keeps its settings beside the program.
    opts.executablePath = QDir(install).filePath(QStringLiteral("test"));
    preparer.prepare(project, disc, install, opts);
    QVERIFY(QFileInfo::exists(QDir(install).filePath(QStringLiteral("user/launcher.cfg"))));

    // Preparing off, or a file it doesn't read: nothing written, the launcher still opens.
    const QString other = QDir(root.path()).filePath(QStringLiteral("library/Test.zip"));
    QVERIFY(writeFile(other, QByteArray("zip")));
    QVERIFY(QFile::remove(QDir(install).filePath(QStringLiteral("rom.cfg"))));
    QCOMPARE(preparer.prepare(project, other, install, opts).arguments, QStringList{QStringLiteral("--launcher")});
    opts.prepareFiles = false;
    QVERIFY(preparer.prepare(project, disc, install, opts).steps.isEmpty());
    QVERIFY(!QFileInfo::exists(QDir(install).filePath(QStringLiteral("rom.cfg"))));
}

void LaunchPreparerTest::selectFileWritesWindowsAndWinePaths()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    LaunchPreparer::Options opts = options(root);
    opts.system = QStringLiteral("windows");
    opts.appData = QDir(root.path()).filePath(QStringLiteral("AppData/Roaming"));
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/test"));
    QVERIFY(QDir().mkpath(install));
    opts.executablePath = QDir(install).filePath(QStringLiteral("Test.exe"));
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("selectfile")},
        {QStringLiteral("selectFiles"), QVariantList{
            QVariantMap{{QStringLiteral("folder"), QStringLiteral("userdata")}, {QStringLiteral("appName"), QStringLiteral("test")},
                        {QStringLiteral("file"), QStringLiteral("last.txt")}, {QStringLiteral("format"), QStringLiteral("whole")}},
            QVariantMap{{QStringLiteral("folder"), QStringLiteral("launcher")}, {QStringLiteral("file"), QStringLiteral("launcher.cfg")},
                        {QStringLiteral("format"), QStringLiteral("quotedkey")}, {QStringLiteral("key"), QStringLiteral("disc")}}}}});
    const QString game = QDir(root.path()).filePath(QStringLiteral("library/Test.iso"));
    QVERIFY(writeFile(game, QByteArray("disc")));
    LaunchPreparer preparer;
    const QString last = QDir(opts.appData).filePath(QStringLiteral("test/last.txt"));
    preparer.prepare(project, game, install, opts);
    QCOMPARE(readFile(last), QDir::toNativeSeparators(game).toUtf8());

    // Through Wine: Wine's Z: drive, and file arguments the same way.
    opts.winePaths = true;
    preparer.prepare(project, game, install, opts);
    const QString wine = QStringLiteral("Z:") + QString(game).replace(QLatin1Char('/'), QLatin1Char('\\'));
    QCOMPARE(readFile(last), wine.toUtf8());
    // Backslashes escaped the way the launcher reads them back (std::quoted).
    QCOMPARE(readFile(QDir(install).filePath(QStringLiteral("launcher.cfg"))),
             QByteArray("disc \"") + QString(wine).replace(QStringLiteral("\\"), QStringLiteral("\\\\")).toUtf8()
                 + QByteArray("\"\n"));
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("fileargument")},
        {QStringLiteral("arguments"), QStringList{QStringLiteral("{gamePath}")}}});
    QCOMPARE(preparer.prepare(project, game, install, opts).arguments, QStringList{wine});
}

void LaunchPreparerTest::selectFileWaitsForTheLaunchersOwnFile()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString game = QDir(root.path()).filePath(QStringLiteral("library/Mario Kart Wii.rvz"));
    QVERIFY(writeFile(game, QByteArray("disc")));
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/wheel-wizard"));
    QVERIFY(QDir().mkpath(install));
    LaunchPreparer::Options opts = options(root);
    opts.configHome = QDir(root.path()).filePath(QStringLiteral("home/.config"));
    opts.executablePath = QDir(install).filePath(QStringLiteral("WheelWizard"));
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("selectfile")},
        {QStringLiteral("selectFiles"), QVariantList{QVariantMap{
            {QStringLiteral("folder"), QStringLiteral("userdata")}, {QStringLiteral("appName"), QStringLiteral("CT-MKWII")},
            {QStringLiteral("linuxBase"), QStringLiteral("config")}, {QStringLiteral("file"), QStringLiteral("config.json")},
            {QStringLiteral("format"), QStringLiteral("jsonkey")}, {QStringLiteral("key"), QStringLiteral("GameLocation")},
            {QStringLiteral("existingOnly"), true}}}}});
    const QString config = QDir(opts.configHome).filePath(QStringLiteral("CT-MKWII/config.json"));
    LaunchPreparer preparer;

    // Before the launcher's first start: nothing is made, and the player
    // is told to pick the game in it this once.
    LaunchPreparer::Plan plan = preparer.prepare(project, game, install, opts);
    QVERIFY(plan.ok);
    QVERIFY(!QFileInfo::exists(config));
    QVERIFY(!QFileInfo::exists(QFileInfo(config).absolutePath()));
    QCOMPARE(plan.steps.last().toMap().value(QStringLiteral("title")).toString(),
             QStringLiteral("Pick your copy in the launcher this first time"));

    // Once it has written its settings: the key is set, the rest kept.
    QVERIFY(writeFile(config, QByteArray("{\"GameLocation\": \"\", \"EnableRecomp\": true}")));
    plan = preparer.prepare(project, game, install, opts);
    const QJsonObject object = QJsonDocument::fromJson(readFile(config)).object();
    QCOMPARE(object.value(QStringLiteral("GameLocation")).toString(), game);
    QVERIFY(object.value(QStringLiteral("EnableRecomp")).toBool());
    QCOMPARE(plan.steps.last().toMap().value(QStringLiteral("title")).toString(),
             QStringLiteral("Selected your copy in the launcher"));
}

void LaunchPreparerTest::selectFileHandsOverOnlyTheVersionsItTakes()
{
    // MOTHER 3: the English ROM is selected; the Japanese one is left for
    // the launcher's picker, which patches it into a copy of its own.
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString english = QDir(root.path()).filePath(QStringLiteral("library/Mother 3 (English).gba"));
    const QString japanese = QDir(root.path()).filePath(QStringLiteral("library/Mother 3 (Japan).gba"));
    QVERIFY(writeFile(english, QByteArray("english rom")));
    QVERIFY(writeFile(japanese, QByteArray("japanese rom")));
    const QString englishSha1 = QString::fromLatin1(
        QCryptographicHash::hash(QByteArray("english rom"), QCryptographicHash::Sha1).toHex());
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/mother3"));
    QVERIFY(QDir().mkpath(install));
    const QString romCfg = QDir(install).filePath(QStringLiteral("rom.cfg"));
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("selectfile")},
        {QStringLiteral("selectFiles"), QVariantList{QVariantMap{
            {QStringLiteral("folder"), QStringLiteral("launcher")}, {QStringLiteral("file"), QStringLiteral("rom.cfg")},
            {QStringLiteral("format"), QStringLiteral("firstline")}}}},
        {QStringLiteral("handOverSha1"), QStringList{englishSha1}},
        {QStringLiteral("otherVersionNote"), QStringLiteral("Pick it in the launcher with your patch.")}});
    LaunchPreparer preparer;
    LaunchPreparer::Options opts = options(root);
    opts.executablePath = QDir(install).filePath(QStringLiteral("Mother3Recomp"));

    LaunchPreparer::Plan plan = preparer.prepare(project, english, install, opts);
    QVERIFY(readFile(romCfg).startsWith(english.toUtf8()));
    QCOMPARE(preparer.readiness(project, english, install, opts).value("state").toString(), QStringLiteral("ready"));

    // The Japanese ROM: the earlier selection RecompStation wrote goes, and
    // nothing new is written; Game Details says what to do.
    QVERIFY(writeFile(romCfg, japanese.toUtf8() + "\n"));
    plan = preparer.prepare(project, japanese, install, opts);
    QVERIFY(!QFileInfo::exists(romCfg));
    QCOMPARE(plan.steps.last().toMap().value(QStringLiteral("detail")).toString(),
             QStringLiteral("Pick it in the launcher with your patch."));
    const QVariantMap readiness = preparer.readiness(project, japanese, install, opts);
    QCOMPARE(readiness.value("state").toString(), QStringLiteral("other_version"));

    // The launcher's own patched copy stays selected.
    const QByteArray patched = QDir(install).filePath(QStringLiteral("mods/rom-patches/Mother 3 (Japan) (patched).gba")).toUtf8();
    QVERIFY(writeFile(romCfg, patched + "\n"));
    preparer.prepare(project, japanese, install, opts);
    QCOMPARE(readFile(romCfg), patched + "\n");
}

void LaunchPreparerTest::selectFileSetsAKeyInsideASection()
{
    // MediEvil keeps its disc in settings.json as {"system": {"discPath": ...}}.
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString game = QDir(root.path()).filePath(QStringLiteral("library/MediEvil (USA).cue"));
    QVERIFY(writeFile(game, QByteArray("FILE \"MediEvil (USA) (Track 1).bin\" BINARY\n")));
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/medievil"));
    const QString settings = QDir(install).filePath(QStringLiteral("settings.json"));
    QVERIFY(writeFile(settings, QByteArray("{\"system\": {\"discPath\": \"\", \"language\": \"en\"}, \"video\": {\"vsync\": true}}")));
    LaunchPreparer::Options opts = options(root);
    opts.executablePath = QDir(install).filePath(QStringLiteral("run.sh"));
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("selectfile")},
        {QStringLiteral("selectFiles"), QVariantList{QVariantMap{
            {QStringLiteral("folder"), QStringLiteral("launcher")}, {QStringLiteral("file"), QStringLiteral("settings.json")},
            {QStringLiteral("format"), QStringLiteral("jsonkey")}, {QStringLiteral("section"), QStringLiteral("system")},
            {QStringLiteral("key"), QStringLiteral("discPath")}, {QStringLiteral("existingOnly"), true}}}}});
    LaunchPreparer preparer;
    const LaunchPreparer::Plan plan = preparer.prepare(project, game, install, opts);
    QVERIFY(plan.ok);
    const QJsonObject object = QJsonDocument::fromJson(readFile(settings)).object();
    const QJsonObject system = object.value(QStringLiteral("system")).toObject();
    QCOMPARE(system.value(QStringLiteral("discPath")).toString(), game);
    QCOMPARE(system.value(QStringLiteral("language")).toString(), QStringLiteral("en"));
    QVERIFY(object.value(QStringLiteral("video")).toObject().value(QStringLiteral("vsync")).toBool());
    QVERIFY(!object.contains(QStringLiteral("discPath")));
}

void LaunchPreparerTest::selectFilePointsATomlKeyAtTheGamesFolder()
{
    // The nvd123-YT 3DS launchers list the games in the folder of their
    // settings.toml's top-level games key, which they write once the player
    // has chosen it.
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString game = QDir(root.path()).filePath(QStringLiteral("library/3DS/Mario Kart 7 (USA).3ds"));
    QVERIFY(writeFile(game, QByteArray(64, 'x')));
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/mario-kart-7"));
    QVERIFY(QDir().mkpath(install));
    LaunchPreparer::Options opts = options(root);
    opts.configHome = QDir(root.path()).filePath(QStringLiteral("home/.config"));
    opts.executablePath = QDir(install).filePath(QStringLiteral("mario-kart-7.AppImage"));
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("selectfile")},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("3ds"), QStringLiteral("cci")}},
        {QStringLiteral("selectFiles"), QVariantList{QVariantMap{
            {QStringLiteral("folder"), QStringLiteral("userdata")}, {QStringLiteral("appName"), QStringLiteral("mario-kart-7")},
            {QStringLiteral("linuxBase"), QStringLiteral("config")}, {QStringLiteral("windowsBase"), QStringLiteral("roaming")},
            {QStringLiteral("file"), QStringLiteral("settings.toml")}, {QStringLiteral("format"), QStringLiteral("tomlkey")},
            {QStringLiteral("key"), QStringLiteral("games")}, {QStringLiteral("value"), QStringLiteral("folder")}}}}});
    const QString settings = QDir(opts.configHome).filePath(QStringLiteral("mario-kart-7/settings.toml"));
    LaunchPreparer preparer;

    // No settings yet, then settings without the key: nothing is written,
    // and the player chooses the folder in the launcher that first time.
    LaunchPreparer::Plan plan = preparer.prepare(project, game, install, opts);
    QVERIFY(plan.ok);
    QVERIFY(!QFileInfo::exists(settings));
    QVERIFY(plan.steps.last().toMap().value(QStringLiteral("title")).toString().contains(QStringLiteral("folder")));
    const QByteArray withoutKey("console_id = 7\nscale = 2\n\n[keys]\ngames = \"not this one\"\n");
    QVERIFY(writeFile(settings, withoutKey));
    plan = preparer.prepare(project, game, install, opts);
    QVERIFY(plan.ok);
    QCOMPARE(readFile(settings), withoutKey);

    // Once the launcher has written it, it's pointed at the game's folder;
    // the rest of the file is kept, the [keys] table's own games line too.
    QVERIFY(writeFile(settings, QByteArray("games = '/old/folder'\nconsole_id = 7\n\n[keys]\ngames = \"not this one\"\n")));
    plan = preparer.prepare(project, game, install, opts);
    QVERIFY(plan.ok);
    const QString folder = QFileInfo(game).absolutePath();
    QCOMPARE(QString::fromUtf8(readFile(settings)),
             QStringLiteral("games = \"%1\"\nconsole_id = 7\n\n[keys]\ngames = \"not this one\"\n").arg(folder));

    // A Windows path is written as a TOML string, its backslashes escaped.
    LaunchPreparer::Options windows = opts;
    windows.system = QStringLiteral("windows");
    windows.appData = QDir(root.path()).filePath(QStringLiteral("AppData/Roaming"));
    windows.winePaths = true;
    const QString windowsSettings = QDir(windows.appData).filePath(QStringLiteral("mario-kart-7/settings.toml"));
    QVERIFY(writeFile(windowsSettings, QByteArray("games = \"\"\n")));
    plan = preparer.prepare(project, game, install, windows);
    QVERIFY(plan.ok);
    const QString written = QString::fromUtf8(readFile(windowsSettings));
    // Z:\\… through Wine on Linux, the drive's own path on Windows: either
    // way each backslash is doubled.
    QVERIFY2(written.startsWith(QStringLiteral("games = \"")) && written.contains(QStringLiteral("\\\\")),
             qPrintable(written));
    QVERIFY(!written.contains(QStringLiteral("Mario Kart 7 (USA).3ds")));
}

void LaunchPreparerTest::cleanupBeforeUninstallRunsTheLaunchersOwnProgram()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/wheel-wizard"));
    QVERIFY(QDir().mkpath(install));
    LaunchPreparer::Options opts = options(root);
    opts.configHome = QDir(root.path()).filePath(QStringLiteral("home/.config"));
    opts.appData = QDir(root.path()).filePath(QStringLiteral("AppData/Roaming"));
    opts.executablePath = QDir(install).filePath(QStringLiteral("WheelWizard"));
    const QVariantMap project{{QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("selectfile")},
        {QStringLiteral("beforeUninstall"), QVariantMap{
            {QStringLiteral("linux"), QVariantMap{
                {QStringLiteral("folder"), QStringLiteral("userdata")}, {QStringLiteral("appName"), QStringLiteral("CT-MKWII")},
                {QStringLiteral("linuxBase"), QStringLiteral("config")},
                {QStringLiteral("file"), QStringLiteral("Recomp/Install/WiiCompiled-Setup.AppImage")},
                {QStringLiteral("arguments"), QStringList{QStringLiteral("uninstall")}},
                {QStringLiteral("extractAppImage"), true}}},
            {QStringLiteral("windows"), QVariantMap{
                {QStringLiteral("folder"), QStringLiteral("userdata")}, {QStringLiteral("appName"), QStringLiteral("CT-MKWII")},
                {QStringLiteral("windowsBase"), QStringLiteral("roaming")},
                {QStringLiteral("file"), QStringLiteral("Recomp/Install/WiiCompiled-Setup.exe")},
                {QStringLiteral("arguments"), QStringList{QStringLiteral("--silent-uninstall"), QStringLiteral("--install-dir"),
                                                          QStringLiteral("{programFolder}")}}}}}}}}};

    // Nothing built yet: nothing to run.
    QVERIFY(LaunchPreparer::uninstallCleanup(project, install, opts).program.isEmpty());

    const QString linuxSetup = QDir(opts.configHome).filePath(QStringLiteral("CT-MKWII/Recomp/Install/WiiCompiled-Setup.AppImage"));
    QVERIFY(writeFile(linuxSetup, QByteArray("setup")));
    LaunchPreparer::Cleanup cleanup = LaunchPreparer::uninstallCleanup(project, install, opts);
    QCOMPARE(cleanup.program, QFileInfo(linuxSetup).absoluteFilePath());
    QCOMPARE(cleanup.arguments, QStringList{QStringLiteral("uninstall")});
    QCOMPARE(cleanup.environment.value(QStringLiteral("APPIMAGE_EXTRACT_AND_RUN")), QStringLiteral("1"));

    // Through Wine it is left alone.
    LaunchPreparer::Options wine = opts;
    wine.winePaths = true;
    QVERIFY(LaunchPreparer::uninstallCleanup(project, install, wine).program.isEmpty());

    // Windows: the folder the program is in is passed to it.
    LaunchPreparer::Options windows = opts;
    windows.system = QStringLiteral("windows");
    const QString windowsSetup = QDir(opts.appData).filePath(QStringLiteral("CT-MKWII/Recomp/Install/WiiCompiled-Setup.exe"));
    QVERIFY(writeFile(windowsSetup, QByteArray("setup")));
    cleanup = LaunchPreparer::uninstallCleanup(project, install, windows);
    QCOMPARE(cleanup.program, QFileInfo(windowsSetup).absoluteFilePath());
    QCOMPARE(cleanup.arguments, (QStringList{QStringLiteral("--silent-uninstall"), QStringLiteral("--install-dir"),
                                             QDir::toNativeSeparators(QFileInfo(windowsSetup).absolutePath())}));
    QVERIFY(cleanup.environment.isEmpty());
}

void LaunchPreparerTest::selectFileIniAndJsonKeys()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString game = QDir(root.path()).filePath(QStringLiteral("library/Test.iso"));
    QVERIFY(writeFile(game, QByteArray("disc")));
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/test"));
    QVERIFY(QDir().mkpath(install));
    LaunchPreparer::Options opts = options(root);
    opts.executablePath = QDir(install).filePath(QStringLiteral("test"));
    LaunchPreparer preparer;
    auto project = [](const QVariantMap &entry) {
        QVariantMap result = discProject();
        QVariantMap file = entry;
        file.insert(QStringLiteral("folder"), QStringLiteral("launcher"));
        result.insert(QStringLiteral("launch"), QVariantMap{
            {QStringLiteral("method"), QStringLiteral("selectfile")},
            {QStringLiteral("selectFiles"), QVariantList{file}}});
        return result;
    };

    // inikey in a section: the key's line is replaced (spaces around = or
    // not), other sections and lines stay.
    const QVariantMap ini = project({{QStringLiteral("file"), QStringLiteral("game.ini")},
                                     {QStringLiteral("format"), QStringLiteral("inikey")},
                                     {QStringLiteral("key"), QStringLiteral("disc")},
                                     {QStringLiteral("section"), QStringLiteral("game")}});
    const QString iniFile = QDir(install).filePath(QStringLiteral("game.ini"));
    QVERIFY(writeFile(iniFile, QByteArray("# settings\n[display]\ndisc = keep\n\n[game]\nlanguage = auto\ndisc = old.iso\n\n[audio]\nvolume=3\n")));
    preparer.prepare(ini, game, install, opts);
    QCOMPARE(readFile(iniFile), QByteArray("# settings\n[display]\ndisc = keep\n\n[game]\nlanguage = auto\ndisc=")
                                    + game.toUtf8() + QByteArray("\n\n[audio]\nvolume=3\n"));
    // A missing section is added; a missing file is made.
    QVERIFY(writeFile(iniFile, QByteArray("[audio]\nvolume=3\n")));
    preparer.prepare(ini, game, install, opts);
    QCOMPARE(readFile(iniFile), QByteArray("[audio]\nvolume=3\n\n[game]\ndisc=") + game.toUtf8() + QByteArray("\n"));
    QVERIFY(QFile::remove(iniFile));
    preparer.prepare(ini, game, install, opts);
    QCOMPARE(readFile(iniFile), QByteArray("[game]\ndisc=") + game.toUtf8() + QByteArray("\n"));

    // inikey with no section: before the first section, the path as it is.
    const QVariantMap plain = project({{QStringLiteral("file"), QStringLiteral("launcher.ini")},
                                       {QStringLiteral("format"), QStringLiteral("inikey")},
                                       {QStringLiteral("key"), QStringLiteral("iso")}});
    const QString plainFile = QDir(install).filePath(QStringLiteral("launcher.ini"));
    QVERIFY(writeFile(plainFile, QByteArray("language=en\niso=C:\\old.iso\n")));
    preparer.prepare(plain, game, install, opts);
    QCOMPARE(readFile(plainFile), QByteArray("language=en\niso=") + game.toUtf8() + QByteArray("\n"));

    // jsonkey: a top-level key, other keys kept.
    const QVariantMap json = project({{QStringLiteral("file"), QStringLiteral("config.json")},
                                      {QStringLiteral("format"), QStringLiteral("jsonkey")},
                                      {QStringLiteral("key"), QStringLiteral("backend.discPath")}});
    const QString jsonFile = QDir(install).filePath(QStringLiteral("config.json"));
    QVERIFY(writeFile(jsonFile, QByteArray("{\"version\": 2, \"backend.discPath\": \"game.rvz\"}")));
    preparer.prepare(json, game, install, opts);
    QJsonObject object = QJsonDocument::fromJson(readFile(jsonFile)).object();
    QCOMPARE(object.value(QStringLiteral("backend.discPath")).toString(), game);
    QCOMPARE(object.value(QStringLiteral("version")).toInt(), 2);
    // jsonlist: the game first in a list of recent paths, in a subfolder;
    // its older entry (a path or {"path": …}) taken out, others kept.
    const QVariantMap recent = project({{QStringLiteral("file"), QStringLiteral("session/launcher.json")},
                                        {QStringLiteral("format"), QStringLiteral("jsonlist")},
                                        {QStringLiteral("key"), QStringLiteral("recent_roms")}});
    const QString recentFile = QDir(install).filePath(QStringLiteral("session/launcher.json"));
    preparer.prepare(recent, game, install, opts);
    QCOMPARE(QJsonDocument::fromJson(readFile(recentFile)).object().value(QStringLiteral("recent_roms")).toArray(),
             QJsonArray{game});
    QVERIFY(writeFile(recentFile, QByteArray("{\"active_profile\": \"default\", \"recent_roms\": "
                                             "[{\"path\": \"other.z64\", \"game_id\": \"bh.us\"}, {\"path\": \"")
                                      + game.toUtf8() + QByteArray("\", \"game_id\": \"bh.us\"}]}")));
    preparer.prepare(recent, game, install, opts);
    object = QJsonDocument::fromJson(readFile(recentFile)).object();
    const QJsonArray recentRoms = object.value(QStringLiteral("recent_roms")).toArray();
    QCOMPARE(recentRoms.size(), 2);
    QCOMPARE(recentRoms.at(0).toString(), game);
    QCOMPARE(recentRoms.at(1).toObject().value(QStringLiteral("path")).toString(), QStringLiteral("other.z64"));
    QCOMPARE(object.value(QStringLiteral("active_profile")).toString(), QStringLiteral("default"));

    // A file that isn't plain JSON is left alone, and the step says so.
    const QByteArray commented("// mine\n{\"version\": 2}\n");
    QVERIFY(writeFile(jsonFile, commented));
    const LaunchPreparer::Plan plan = preparer.prepare(json, game, install, opts);
    QCOMPARE(readFile(jsonFile), commented);
    QVERIFY(plan.steps.last().toMap().value(QStringLiteral("warning")).toBool());
}

void LaunchPreparerTest::selectFileFolderBases()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString game = QDir(root.path()).filePath(QStringLiteral("library/Test.gba"));
    QVERIFY(writeFile(game, QByteArray("rom")));
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/test"));
    QVERIFY(QDir().mkpath(install));
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("selectfile")},
        {QStringLiteral("selectFiles"), QVariantList{QVariantMap{
            {QStringLiteral("folder"), QStringLiteral("userdata")}, {QStringLiteral("appName"), QStringLiteral("Game")},
            {QStringLiteral("linuxBase"), QStringLiteral("config")}, {QStringLiteral("windowsBase"), QStringLiteral("local")},
            {QStringLiteral("file"), QStringLiteral("launcher.ini")},
            {QStringLiteral("format"), QStringLiteral("inikey")}, {QStringLiteral("key"), QStringLiteral("rom")}}}}});
    LaunchPreparer preparer;
    LaunchPreparer::Options opts = options(root);
    opts.executablePath = QDir(install).filePath(QStringLiteral("test"));

    // Linux: ~/.config/<app>.
    preparer.prepare(project, game, install, opts);
    QCOMPARE(readFile(QDir(opts.homeDirectory).filePath(QStringLiteral(".config/Game/launcher.ini"))),
             QByteArray("rom=") + game.toUtf8() + QByteArray("\n"));

    // Windows: %LOCALAPPDATA%\<app>, or the launcher's own folder.
    opts.system = QStringLiteral("windows");
    opts.localAppData = QDir(root.path()).filePath(QStringLiteral("AppData/Local"));
    opts.executablePath = QDir(install).filePath(QStringLiteral("Test.exe"));
    preparer.prepare(project, game, install, opts);
    QCOMPARE(readFile(QDir(opts.localAppData).filePath(QStringLiteral("Game/launcher.ini"))),
             QByteArray("rom=") + QDir::toNativeSeparators(game).toUtf8() + QByteArray("\n"));
    QVariantMap launch = project.value(QStringLiteral("launch")).toMap();
    QVariantMap entry = launch.value(QStringLiteral("selectFiles")).toList().first().toMap();
    entry.insert(QStringLiteral("windowsBase"), QStringLiteral("launcher"));
    launch.insert(QStringLiteral("selectFiles"), QVariantList{entry});
    project.insert(QStringLiteral("launch"), launch);
    preparer.prepare(project, game, install, opts);
    QCOMPARE(readFile(QDir(install).filePath(QStringLiteral("launcher.ini"))),
             QByteArray("rom=") + QDir::toNativeSeparators(game).toUtf8() + QByteArray("\n"));
}

void LaunchPreparerTest::gameVariableCarriesTheGameFile()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString rom = QDir(root.path()).filePath(QStringLiteral("library/Star Test.sfc"));
    QVERIFY(writeFile(rom, QByteArray("rom")));
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("fileargument")},
        {QStringLiteral("arguments"), QStringList{}},
        {QStringLiteral("gameVariable"), QStringLiteral("TEST_RETAIL_ROM")},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("sfc")}}});
    LaunchPreparer preparer;
    const LaunchPreparer::Plan plan = preparer.prepare(project, rom, QString(), options(root));
    QVERIFY(plan.arguments.isEmpty());
    QCOMPARE(plan.environment.value(QStringLiteral("TEST_RETAIL_ROM")), rom);
}

void LaunchPreparerTest::dataFolderStaysInTheLauncherFolder()
{
    // Layton keeps its game and the file that says it's built where
    // RECOMPLAUNCHER_DATA points: a folder in its own folder, so it builds once.
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString rom = QDir(root.path()).filePath(QStringLiteral("library/Layton.3ds"));
    QVERIFY(writeFile(rom, QByteArray("rom")));
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/layton"));
    QVERIFY(QDir().mkpath(install));
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("fileargument")},
        {QStringLiteral("arguments"), QStringList{}},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("3ds")}},
        {QStringLiteral("dataFolder"), QVariantMap{{QStringLiteral("variable"), QStringLiteral("RECOMPLAUNCHER_DATA")},
                                                   {QStringLiteral("folder"), QStringLiteral("player-data")}}},
        {QStringLiteral("prepare"), QVariantMap{
            {QStringLiteral("arguments"), QStringList{QStringLiteral("--prepare"), QStringLiteral("--game={gamePath}")}},
            {QStringLiteral("done"), QStringLiteral("player-data/prepared-version")}}}});
    LaunchPreparer preparer;
    const QString data = QDir(install).filePath(QStringLiteral("player-data"));
    LaunchPreparer::Plan plan = preparer.prepare(project, rom, install, options(root));
    QCOMPARE(plan.environment.value(QStringLiteral("RECOMPLAUNCHER_DATA")), data);
    QVERIFY(QFileInfo(data).isDir());
    QVERIFY(plan.prepareFirst);
    QCOMPARE(plan.prepareArguments, (QStringList{QStringLiteral("--prepare"), QStringLiteral("--game=") + rom}));
    // Built: it starts straight away, with the same data folder.
    QVERIFY(writeFile(QDir(data).filePath(QStringLiteral("prepared-version")), QByteArray("1")));
    plan = preparer.prepare(project, rom, install, options(root));
    QVERIFY(!plan.prepareFirst);
    QVERIFY(plan.arguments.isEmpty());
    QCOMPARE(plan.environment.value(QStringLiteral("RECOMPLAUNCHER_DATA")), data);
}

void LaunchPreparerTest::placeFileBringsACuesTracks()
{
    // Resident Evil 3's setup looks for the .bin in its gamedata folder.
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString cue = QDir(root.path()).filePath(QStringLiteral("library/Resident Evil 3 (USA).cue"));
    QVERIFY(writeFile(cue, QByteArray("FILE \"Resident Evil 3 (USA).bin\" BINARY\n  TRACK 01 MODE2/2352\n")));
    QVERIFY(writeFile(QDir(root.path()).filePath(QStringLiteral("library/Resident Evil 3 (USA).bin")), QByteArray("track one")));
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/re3"));
    QVERIFY(QDir().mkpath(install));
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("placefile")},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("cue")}},
        {QStringLiteral("placeFile"), QVariantMap{{QStringLiteral("folder"), QStringLiteral("launcher")},
                                                  {QStringLiteral("file"), QStringLiteral("gamedata/{name}")}}},
        {QStringLiteral("arguments"), QStringList{}}});
    LaunchPreparer preparer;
    LaunchPreparer::Options opts = options(root);
    opts.executablePath = QDir(install).filePath(QStringLiteral("Launcher.exe"));
    const LaunchPreparer::Plan plan = preparer.prepare(project, cue, install, opts);
    QVERIFY(!plan.steps.last().toMap().value(QStringLiteral("warning")).toBool());
    QVERIFY(QFileInfo::exists(QDir(install).filePath(QStringLiteral("gamedata/Resident Evil 3 (USA).cue"))));
    QCOMPARE(readFile(QDir(install).filePath(QStringLiteral("gamedata/Resident Evil 3 (USA).bin"))), QByteArray("track one"));
}

void LaunchPreparerTest::placeFilePutsTheGameWhereTheLauncherLooks()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString disc = QDir(root.path()).filePath(QStringLiteral("library/Party (USA).rvz"));
    QVERIFY(writeFile(disc, QByteArray("disc image")));
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/test"));
    QVERIFY(QDir().mkpath(install));
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("placefile")},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("iso"), QStringLiteral("rvz")}},
        {QStringLiteral("placeFile"), QVariantMap{{QStringLiteral("folder"), QStringLiteral("launcher")},
                                                  {QStringLiteral("file"), QStringLiteral("GAME01.{ext}")}}},
        {QStringLiteral("arguments"), QStringList{}},
        {QStringLiteral("windowsArguments"), QStringList{QStringLiteral("generated/main.dol"),
                                                        QStringLiteral("--iso"), QStringLiteral("{placedPath}")}}});
    LaunchPreparer preparer;
    LaunchPreparer::Options opts = options(root);
    opts.executablePath = QDir(install).filePath(QStringLiteral("test"));

    QCOMPARE(preparer.readiness(project, disc, install, opts).value("state").toString(), QStringLiteral("ready"));
    LaunchPreparer::Plan plan = preparer.prepare(project, disc, install, opts);
    const QString placed = QDir(install).filePath(QStringLiteral("GAME01.rvz"));
    QCOMPARE(readFile(placed), QByteArray("disc image"));
    QVERIFY(plan.arguments.isEmpty());
    QVERIFY(!QFileInfo::exists(placed + QStringLiteral(".part")));
    QCOMPARE(readFile(disc), QByteArray("disc image")); // the library's file is untouched

    // The same file again: left as it is. Another one, even of the same
    // size (disc images of one system all have one size): replaced.
    QVERIFY(!plan.steps.last().toMap().value(QStringLiteral("warning")).toBool());
    const QString other = QDir(root.path()).filePath(QStringLiteral("library/Other.rvz"));
    QVERIFY(writeFile(other, QByteArray("disc imagf")));
    preparer.prepare(project, other, install, opts);
    QCOMPARE(readFile(placed), QByteArray("disc imagf"));
    QVERIFY(writeFile(other, QByteArray("another disc")));
    preparer.prepare(project, other, install, opts);
    QCOMPARE(readFile(placed), QByteArray("another disc"));

    // Windows launchers get their own arguments, with the placed file.
    opts.system = QStringLiteral("windows");
    opts.executablePath = QDir(install).filePath(QStringLiteral("Test.exe"));
    plan = preparer.prepare(project, disc, install, opts);
    QCOMPARE(plan.arguments, (QStringList{QStringLiteral("generated/main.dol"), QStringLiteral("--iso"),
                                          QDir::toNativeSeparators(placed)}));

    // Its own name, in a subfolder; a file it doesn't read is not placed.
    QVariantMap launch = project.value(QStringLiteral("launch")).toMap();
    launch.insert(QStringLiteral("placeFile"), QVariantMap{{QStringLiteral("folder"), QStringLiteral("launcher")},
                                                           {QStringLiteral("file"), QStringLiteral("roms/{name}")}});
    project.insert(QStringLiteral("launch"), launch);
    opts.system = QStringLiteral("linux");
    preparer.prepare(project, disc, install, opts);
    QCOMPARE(readFile(QDir(install).filePath(QStringLiteral("roms/Party (USA).rvz"))), QByteArray("disc image"));
    const QString zip = QDir(root.path()).filePath(QStringLiteral("library/Party.zip"));
    QVERIFY(writeFile(zip, QByteArray("zip")));
    QVERIFY(preparer.prepare(project, zip, install, opts).steps.isEmpty());
    QVERIFY(!QFileInfo::exists(QDir(install).filePath(QStringLiteral("roms/Party.zip"))));

    // "copy": a launcher that rewrites the file it is given gets a copy, so
    // its writes never reach the library's file; a link left there earlier
    // is replaced by a copy.
    const QString linked = QDir(install).filePath(QStringLiteral("roms/Party (USA).rvz"));
    QVERIFY(QFile::remove(linked));
    std::error_code linkError;
    std::filesystem::create_hard_link(std::filesystem::path(disc.toStdU16String()),
                                      std::filesystem::path(linked.toStdU16String()), linkError);
    launch.insert(QStringLiteral("placeFile"), QVariantMap{{QStringLiteral("folder"), QStringLiteral("launcher")},
                                                           {QStringLiteral("file"), QStringLiteral("roms/{name}")},
                                                           {QStringLiteral("copy"), true}});
    project.insert(QStringLiteral("launch"), launch);
    preparer.prepare(project, disc, install, opts);
    QFile rewrite(linked);
    QVERIFY(rewrite.open(QIODevice::WriteOnly | QIODevice::Truncate));
    rewrite.write("rewritten");
    rewrite.close();
    QCOMPARE(readFile(disc), QByteArray("disc image"));
}

void LaunchPreparerTest::handsOverOnlyUntilTheLauncherHasSetItUp()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    LaunchPreparer::Options opts = options(root);
    const QString disc = QDir(root.path()).filePath(QStringLiteral("library/Ninja (USA).iso"));
    QVERIFY(writeFile(disc, QByteArray("disc image")));
    LaunchPreparer preparer;

    // Ninja Gaiden Black: the disc as its argument until its own folder has
    // the installed game; then it starts on its own.
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("discargument")},
        {QStringLiteral("arguments"), QStringList{QStringLiteral("{gamePath}")}},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("iso")}},
        {QStringLiteral("setUpFile"), QVariantMap{{QStringLiteral("folder"), QStringLiteral("userdata")},
                                                  {QStringLiteral("appName"), QStringLiteral("NinjaGaidenBlack")},
                                                  {QStringLiteral("file"), QStringLiteral("game/default.xbe")}}}});
    LaunchPreparer::Plan plan = preparer.prepare(project, disc, QString(), opts);
    QCOMPARE(plan.arguments, QStringList{disc});
    QVERIFY(writeFile(QDir(opts.dataHome).filePath(QStringLiteral("NinjaGaidenBlack/game/default.xbe")),
                      QByteArray("xbe")));
    plan = preparer.prepare(project, disc, QString(), opts);
    QVERIFY(plan.arguments.isEmpty());
    QCOMPARE(plan.steps.last().toMap().value(QStringLiteral("title")).toString(),
             QStringLiteral("Already set up from your copy"));

    // Halo: the disc is placed beside it until its maps folder is there;
    // then the placed file is taken away, and the library's file kept.
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/halo"));
    QVERIFY(QDir().mkpath(install));
    opts.executablePath = QDir(install).filePath(QStringLiteral("halo"));
    QVariantMap halo = discProject();
    halo.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("placefile")},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("iso")}},
        {QStringLiteral("arguments"), QStringList{}},
        {QStringLiteral("placeFile"), QVariantMap{{QStringLiteral("folder"), QStringLiteral("launcher")},
                                                  {QStringLiteral("file"), QStringLiteral("Halo.{ext}")}}},
        {QStringLiteral("setUpFile"), QVariantMap{{QStringLiteral("folder"), QStringLiteral("launcher")},
                                                  {QStringLiteral("file"), QStringLiteral("maps")}}}});
    const QString placed = QDir(install).filePath(QStringLiteral("Halo.iso"));
    preparer.prepare(halo, disc, install, opts);
    QCOMPARE(readFile(placed), QByteArray("disc image"));
    QVERIFY(QDir().mkpath(QDir(install).filePath(QStringLiteral("maps"))));
    plan = preparer.prepare(halo, disc, install, opts);
    QVERIFY(!QFileInfo::exists(placed));
    QCOMPARE(readFile(disc), QByteArray("disc image"));
    QVERIFY(plan.arguments.isEmpty());

    // Another file of the player's under that name is left alone.
    QVERIFY(writeFile(placed, QByteArray("their own")));
    preparer.prepare(halo, disc, install, opts);
    QCOMPARE(readFile(placed), QByteArray("their own"));
}

void LaunchPreparerTest::backgroundReadsNeverReadOnTheCallersThread()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QByteArray rom = makeRom("TEST GAME", 'E');
    const QVariantMap project = n64Project(RomInspector::inspectN64(rom).xxh3Hex());
    LaunchPreparer::Options opts = options(root);
    const QString game = QDir(root.path()).filePath(QStringLiteral("library/Test (USA).z64"));
    QVERIFY(writeFile(game, rom));

    LaunchPreparer preparer;
    preparer.setBackgroundReads(true);
    QCOMPARE(preparer.readiness(project, game, QString(), opts).value("state").toString(),
             QStringLiteral("checking"));
    // Asked twice before the answer: listed once.
    preparer.readiness(project, game, QString(), opts);
    const QStringList pending = preparer.takePendingReads();
    QCOMPARE(pending, QStringList{game});
    QVERIFY(preparer.takePendingReads().isEmpty());

    // The caller reads it elsewhere and hands it back.
    preparer.storeInspection(game, RomInspector::inspectN64File(game));
    QCOMPARE(preparer.readiness(project, game, QString(), opts).value("state").toString(),
             QStringLiteral("ready"));
    QVERIFY(preparer.takePendingReads().isEmpty());

    // A changed file is read again.
    QVERIFY(writeFile(game, makeRom("OTHER GAME", 'E', 0, 'y')));
    QFile touched(game);
    QVERIFY(touched.open(QIODevice::ReadWrite));
    QVERIFY(touched.setFileTime(QDateTime::currentDateTime().addSecs(5), QFileDevice::FileModificationTime));
    touched.close();
    QCOMPARE(preparer.readiness(project, game, QString(), opts).value("state").toString(),
             QStringLiteral("checking"));
}


// On Windows: N64Recomp launchers and ROM-folder launchers use
// %LOCALAPPDATA%\<folder>; HarbourMasters launchers keep everything in their
// own folder (no SHIP_HOME), and get the copy there.
void LaunchPreparerTest::windowsFolderRules()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    LaunchPreparer::Options opts = options(root);
    opts.system = QStringLiteral("windows");
    opts.localAppData = QDir(root.path()).filePath(QStringLiteral("LocalAppData"));
    const QByteArray rom = makeRom("TEST GAME", 'E');
    const QString game = QDir(root.path()).filePath(QStringLiteral("library/Test (USA).z64"));
    QVERIFY(writeFile(game, rom));
    LaunchPreparer preparer;

    const QVariantMap n64 = n64Project(RomInspector::inspectN64(rom).xxh3Hex());
    QCOMPARE(LaunchPreparer::dataFolder(n64.value("launch").toMap(), QString(), opts),
             QDir(opts.localAppData).filePath(QStringLiteral("TestRecompiled")));
    QVERIFY(preparer.prepare(n64, game, QString(), opts).ok);
    QCOMPARE(readFile(QDir(opts.localAppData).filePath(QStringLiteral("TestRecompiled/test.n64.us.1.0.z64"))), rom);

    const QString program = QDir(root.path()).filePath(QStringLiteral("launchers/test-ship/Ship"));
    QVERIFY(writeFile(QDir(program).filePath(QStringLiteral("Ship.exe")), QByteArray("MZ")));
    const LaunchPreparer::Plan plan = preparer.prepare(shipProject(), game, program, opts);
    QVERIFY(plan.ok);
    QVERIFY(!plan.environment.contains(QStringLiteral("SHIP_HOME")));
    QCOMPARE(readFile(QDir(program).filePath(QStringLiteral("baserom.us.z64"))), rom);
    QCOMPARE(preparer.readiness(shipProject(), game, program, opts).value("dataFolder").toString(), program);
}

void LaunchPreparerTest::setOnceChangesTheLaunchersSettingTheFirstTimeOnly()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    LaunchPreparer::Options opts = options(root);
    const QString install = QDir(root.path()).filePath(QStringLiteral("launchers/test"));
    QVERIFY(QDir().mkpath(install));
    const QString config = QDir(install).filePath(QStringLiteral("config/launcher_config.json"));
    QVariantMap project = discProject();
    const QVariantMap file{{QStringLiteral("folder"), QStringLiteral("launcher")},
                           {QStringLiteral("file"), QStringLiteral("config/launcher_config.json")},
                           {QStringLiteral("format"), QStringLiteral("jsonkey")}};
    QVariantMap image = file;
    image.insert(QStringLiteral("key"), QStringLiteral("image_path"));
    QVariantMap language = file;
    language.insert(QStringLiteral("key"), QStringLiteral("language"));
    language.insert(QStringLiteral("set"), QStringLiteral("en"));
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("selectfile")},
        {QStringLiteral("arguments"), QStringList{}},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("iso")}},
        {QStringLiteral("selectFiles"), QVariantList{image}},
        {QStringLiteral("setOnce"), QVariantList{language}}});
    const QString disc = QDir(root.path()).filePath(QStringLiteral("library/Test Disc.iso"));
    QVERIFY(writeFile(disc, QByteArray("disc")));
    const auto key = [&](const QString &name) {
        return QJsonDocument::fromJson(readFile(config)).object().value(name).toString();
    };
    const QString mark = QDir(install).filePath(QStringLiteral(".recompstation-settings-set"));

    // A file without the key (not the launcher's own yet): no key added, tried again next time.
    QVERIFY(writeFile(config, QByteArray("{\"version\": 1, \"image_path\": \"\"}")));
    LaunchPreparer preparer;
    preparer.prepare(project, disc, install, opts);
    QVERIFY(!QJsonDocument::fromJson(readFile(config)).object().contains(QStringLiteral("language")));
    QVERIFY(!QFileInfo::exists(mark));

    // The launcher's file as it comes: set to English, the other keys kept.
    QVERIFY(writeFile(config, QByteArray("{\"version\": 1, \"language\": \"pt-BR\", \"image_path\": \"\", \"vsync\": false}")));
    preparer.prepare(project, disc, install, opts);
    QCOMPARE(key(QStringLiteral("language")), QStringLiteral("en"));
    QCOMPARE(key(QStringLiteral("image_path")), disc);
    QVERIFY(QJsonDocument::fromJson(readFile(config)).object().contains(QStringLiteral("vsync")));
    QVERIFY(QFileInfo::exists(mark));

    // The player then picks Portuguese in the launcher: it stays.
    QVERIFY(writeFile(config, QByteArray("{\"version\": 1, \"language\": \"pt-BR\", \"image_path\": \"\"}")));
    preparer.prepare(project, disc, install, opts);
    QCOMPARE(key(QStringLiteral("language")), QStringLiteral("pt-BR"));
    QCOMPARE(key(QStringLiteral("image_path")), disc);
}

void LaunchPreparerTest::prepareStepsDoneFileInTheLaunchersOwnFolder()
{
    // Rocket Power sets the game up in %LOCALAPPDATA%\RocketPowerRecomp: its
    // "done" file is "{local}/...", so the step isn't run before every start.
    QTemporaryDir root;
    QVERIFY(root.isValid());
    LaunchPreparer::Options opts = options(root);
    opts.system = QStringLiteral("windows");
    opts.localAppData = QDir(root.path()).filePath(QStringLiteral("wine/AppData/Local"));
    const QString install = QDir(root.path()).filePath(QStringLiteral("install"));
    QVERIFY(QDir().mkpath(install));
    QVariantMap project = discProject();
    project.insert(QStringLiteral("launch"), QVariantMap{
        {QStringLiteral("method"), QStringLiteral("discargument")},
        {QStringLiteral("arguments"), QStringList{}},
        {QStringLiteral("fileExtensions"), QStringList{QStringLiteral("iso")}},
        {QStringLiteral("prepare"), QVariantMap{
            {QStringLiteral("arguments"), QStringList{QStringLiteral("--prepare"), QStringLiteral("--game"),
                                                      QStringLiteral("{gamePath}")}},
            {QStringLiteral("done"), QStringLiteral("{local}/RocketPowerRecomp/game/sys/main.dol")}}}});
    const QString disc = QDir(root.path()).filePath(QStringLiteral("library/Rocket Power.iso"));
    QVERIFY(writeFile(disc, QByteArray("disc")));
    LaunchPreparer preparer;
    const QString done = QDir(opts.localAppData).filePath(QStringLiteral("RocketPowerRecomp/game/sys/main.dol"));
    LaunchPreparer::Plan first = preparer.prepare(project, disc, install, opts);
    QVERIFY(first.prepareFirst);
    QCOMPARE(first.preparedFile, done);
    QVERIFY(writeFile(done, QByteArray("dol")));
    QVERIFY(!preparer.prepare(project, disc, install, opts).prepareFirst);
}

QTEST_GUILESS_MAIN(LaunchPreparerTest)
#include "LaunchPreparerTest.moc"
