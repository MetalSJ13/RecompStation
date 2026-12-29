#include <QtTest>
#include <tuple>
#include <QHash>
#include <QSet>

#include "projects/ProjectCatalog.h"

class ProjectCatalogTest : public QObject
{
    Q_OBJECT

private slots:
    void parsesValidCatalog();
    void acceptsZipPackageFormat();
    void parsesDevelopmentStatus();
    void derivesSupportedPlatformsFromProjects();
    void rejectsUnknownDevelopmentStatus();
    void rejectsMalformedCatalog();
    void matchesGameByTitleAndPlatform();
    void matchesNewN64ProjectsAndMultiplePorts();
    void matchesTenNewProjectsAndPlatforms();
    void selectsOnlyPublishedLinuxPackagesForTenNewProjects();
    void selectsOnlyPublishedLinuxPackagesForNewProjects();
    void selectsOnlyCompatibleLinuxAssets();
    void normalizesArchitectures();
    void explainsMissingCompatibleAssets();
    void filtersReleaseAssetsForCurrentArchitecture();
    void parsesLaunchRecipes();
    void bundledLaunchRecipesAreComplete();
    void noGameHasMoreThanTwoProjects();
    void detectsSystemFromKernelType();
    void parsesBuildsPerSystem();
    void acceptsOnlyPortableWindowsBuilds();
    void choosesAssetsForTheRequestedBuild();
    void bundledWindowsBuildsMatchTheirReleases();
    void bundledLaunchersAddedInDecemberMatchTheirReleases();
    void parsesCleanupBeforeUninstall();
    void bundledLaunchersApprovedLaterInDecemberMatchTheirReleases();
    void acceptsFlatpakBuilds();
};

void ProjectCatalogTest::parsesValidCatalog()
{
    const QByteArray json = R"({
        "schemaVersion": 1,
        "projects": [{
            "id": "sample-project",
            "name": "Sample Recompiled",
            "developmentStatus": "playable",
            "platform": "N64",
            "gameTitles": ["Sample Game"],
            "repositoryOwner": "ExampleOrg",
            "repositoryName": "SampleProject",
            "romRequirements": "Specific ROM revision required.",
            "builds": {
                "linux-x86_64": {
                    "assetNameRegex": "^sample-linux-x64\\.tar\\.gz$",
                    "packageFormat": "tar.gz",
                    "executablePath": "bin/sample"
                }
            }
        }]
    })";

    QVariantList projects;
    QString error;
    QVERIFY2(ProjectCatalog::parseCatalog(json, &projects, &error), qPrintable(error));
    QCOMPARE(projects.size(), 1);
    const QVariantMap project = projects.first().toMap();
    QCOMPARE(project.value("id").toString(), QStringLiteral("sample-project"));
    QCOMPARE(project.value("repositoryOwner").toString(), QStringLiteral("ExampleOrg"));
    QCOMPARE(project.value("repositoryName").toString(), QStringLiteral("SampleProject"));
}


void ProjectCatalogTest::acceptsZipPackageFormat()
{
    const QByteArray json = R"({
        "schemaVersion": 1,
        "projects": [{
            "id": "zip-project",
            "name": "ZIP Recompiled",
            "developmentStatus": "beta",
            "platform": "N64",
            "gameTitles": ["ZIP Game"],
            "repositoryOwner": "ExampleOrg",
            "repositoryName": "ZipProject",
            "builds": {
                "linux-x86_64": {
                    "assetNameRegex": "^ZipProject-Linux-X64\\.zip$",
                    "packageFormat": "zip",
                    "executablePath": "ZipProject/ZipProject.AppImage"
                }
            }
        }]
    })";

    QVariantList projects;
    QString error;
    QVERIFY2(ProjectCatalog::parseCatalog(json, &projects, &error), qPrintable(error));
    QCOMPARE(projects.size(), 1);
    const QVariantMap rule = projects.first().toMap()
        .value(QStringLiteral("builds")).toMap()
        .value(QStringLiteral("linux-x86_64")).toMap();
    QCOMPARE(rule.value(QStringLiteral("packageFormat")).toString(),
             QStringLiteral("zip"));
}


void ProjectCatalogTest::parsesDevelopmentStatus()
{
    ProjectCatalog catalog;
    QVERIFY(catalog.isLoaded());
    const QVariantList matches = catalog.projectsForGame(
        QStringLiteral("Conker's Bad Fur Day"), QStringLiteral("N64"));
    QCOMPARE(matches.size(), 2);
    QHash<QString, QString> statusById;
    for (const QVariant &match : matches) {
        const QVariantMap project = match.toMap();
        statusById.insert(project.value(QStringLiteral("id")).toString(),
                          project.value(QStringLiteral("developmentStatus")).toString());
    }
    QCOMPARE(statusById.value(QStringLiteral("conkers-bad-fur-day-recompiled")), QStringLiteral("beta"));
    QCOMPARE(statusById.value(QStringLiteral("conker-bfd-reloaded")), QStringLiteral("playable"));

    // PS1 launchers handed their disc through a settings file or a folder.
    for (const QString &id : {QStringLiteral("syphon-filter-pc"), QStringLiteral("roll-away-pc"),
                              QStringLiteral("hercules-recompiled"), QStringLiteral("simpsons-wrestling-recompiled"), QStringLiteral("msr2ds")})
        QCOMPARE(catalog.project(id).value(QStringLiteral("launch")).toMap().value(QStringLiteral("method")).toString(),
                 QStringLiteral("selectfile"));
    QCOMPARE(catalog.project(QStringLiteral("vandal-hearts-pc-port")).value(QStringLiteral("launch")).toMap()
                 .value(QStringLiteral("method")).toString(),
             QStringLiteral("placefile"));

    // Sonic Colors' launcher window opens (with its settings) instead of
    // going straight to the game.
    QCOMPARE(catalog.project(QStringLiteral("sonic-colors-recomp")).value(QStringLiteral("launch")).toMap()
                 .value(QStringLiteral("leaveOutArguments")).toStringList(),
             QStringList{QStringLiteral("--skip-launcher")});

    // Xbox launchers get the disc only until they have set the game up.
    const QVariantMap ninjaSetUp = catalog.project(QStringLiteral("ninja-gaiden-black-recompiled"))
                                       .value(QStringLiteral("launch")).toMap()
                                       .value(QStringLiteral("setUpFile")).toMap();
    QCOMPARE(ninjaSetUp.value(QStringLiteral("file")).toString(), QStringLiteral("game/default.xbe"));
    QCOMPARE(ninjaSetUp.value(QStringLiteral("windowsBase")).toString(), QStringLiteral("local"));
    const QVariantMap haloLaunch = catalog.project(QStringLiteral("halo-opence")).value(QStringLiteral("launch")).toMap();
    QCOMPARE(haloLaunch.value(QStringLiteral("method")).toString(), QStringLiteral("placefile"));
    QCOMPARE(haloLaunch.value(QStringLiteral("setUpFile")).toMap().value(QStringLiteral("file")).toString(),
             QStringLiteral("maps"));

    // A launcher that builds with Windows tools isn't offered through Wine.
    QVERIFY(catalog.project(QStringLiteral("mega-man-7-recomp"))
                .value(QStringLiteral("needsWindows")).toBool());
    // mpolizel's launchers build through Wine since their 2026-12-23 releases.
    QVERIFY(!catalog.project(QStringLiteral("kirby-super-star-snes-recomp"))
                 .value(QStringLiteral("needsWindows")).toBool());
    QVERIFY(!catalog.project(QStringLiteral("super-mario-all-stars-pc"))
                 .value(QStringLiteral("needsWindows")).toBool());
    // Through Wine, FF7's game reads controllers the usual Windows way.
    QCOMPARE(catalog.project(QStringLiteral("ff7-recomp"))
                 .value(QStringLiteral("wineSettings")).toMap()
                 .value(QStringLiteral("SDL_JOYSTICK_HIDAPI")).toString(),
             QStringLiteral("0"));
    // GBA launchers that use the player's BIOS say so, and where it goes.
    const QVariantMap sapphireBios = catalog.project(QStringLiteral("sapphire-recomp"))
                                         .value(QStringLiteral("launch")).toMap()
                                         .value(QStringLiteral("bios")).toMap();
    QVERIFY(sapphireBios.value(QStringLiteral("required")).toBool());
    QCOMPARE(sapphireBios.value(QStringLiteral("selectFile")).toMap().value(QStringLiteral("file")).toString(),
             QStringLiteral("bios_sapphire.cfg"));
    QVERIFY(!catalog.project(QStringLiteral("firered-recomp")).value(QStringLiteral("launch")).toMap()
                 .value(QStringLiteral("bios")).toMap().value(QStringLiteral("required")).toBool());
    // MOTHER 3 is handed the English ROM only; the Japanese one is patched in its launcher.
    QCOMPARE(catalog.project(QStringLiteral("mother-3-recomp")).value(QStringLiteral("launch")).toMap()
                 .value(QStringLiteral("handOverSha1")).toStringList().size(), 2);
    // Suikoden II's setup reads the disc from disc.cfg and the PS1 BIOS from bios.cfg.
    const QVariantMap suikoden = catalog.project(QStringLiteral("suikoden-ii-recomp"))
                                     .value(QStringLiteral("launch")).toMap();
    QCOMPARE(suikoden.value(QStringLiteral("bios")).toMap().value(QStringLiteral("system")).toString(),
             QStringLiteral("ps1"));
    QCOMPARE(suikoden.value(QStringLiteral("bios")).toMap().value(QStringLiteral("selectFile")).toMap()
                 .value(QStringLiteral("file")).toString(), QStringLiteral("bios.cfg"));

    // A game the library couldn't name keeps its file name's tags, and still
    // finds its launchers.
    const QVariantList bomberman = catalog.projectsForGame(
        QStringLiteral("Super Bomber Man 5 (Japan)"), QStringLiteral("SNES"));
    QCOMPARE(bomberman.size(), 1);
    QCOMPARE(bomberman.first().toMap().value(QStringLiteral("id")).toString(),
             QStringLiteral("super-bomberman-5-recompiled"));
    QCOMPARE(catalog.projectsForGame(QStringLiteral("Shin Kidou Senki Gundam W - Endless Duel (Japan)"),
                                     QStringLiteral("SNES")).size(), 1);

    const QVariantList snapMatches = catalog.projectsForGame(
        QStringLiteral("Pokemon Snap"), QStringLiteral("N64"));
    QCOMPARE(snapMatches.size(), 1);
    QCOMPARE(snapMatches.first().toMap().value(QStringLiteral("id")).toString(),
             QStringLiteral("pokemon-snap-recompiled"));
    QCOMPARE(snapMatches.first().toMap().value(QStringLiteral("developmentStatus")).toString(),
             QStringLiteral("beta"));
}

void ProjectCatalogTest::derivesSupportedPlatformsFromProjects()
{
    ProjectCatalog catalog;
    QVERIFY(catalog.isLoaded());
    QCOMPARE(catalog.supportedPlatforms(), (QStringList{QStringLiteral("N64"), QStringLiteral("GameCube"),
                                                        QStringLiteral("PS1"), QStringLiteral("Xbox"),
                                                        QStringLiteral("Xbox 360"), QStringLiteral("SNES"),
                                                        QStringLiteral("GBA"), QStringLiteral("Wii"),
                                                        QStringLiteral("DS"), QStringLiteral("3DS")}));
}

void ProjectCatalogTest::rejectsUnknownDevelopmentStatus()
{
    const QByteArray json = R"({
        "schemaVersion": 1,
        "projects": [{
            "id": "bad-status", "name": "Bad Status", "platform": "N64",
            "developmentStatus": "experimental-ish",
            "gameTitles": ["Bad Status Game"],
            "repositoryOwner": "Example", "repositoryName": "BadStatus",
            "builds": {"linux-x86_64": {
                "assetNameRegex": "^bad$",
                "packageFormat": "tar.gz",
                "executablePath": "bad"
            }}
        }]
    })";
    QVariantList projects;
    QString error;
    QVERIFY(!ProjectCatalog::parseCatalog(json, &projects, &error));
    QVERIFY(error.contains(QStringLiteral("valid required fields")));
}

void ProjectCatalogTest::rejectsMalformedCatalog()
{
    QVariantList projects;
    QString error;
    QVERIFY(!ProjectCatalog::parseCatalog("{invalid", &projects, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!ProjectCatalog::parseCatalog(
        R"({"schemaVersion":2,"projects":[]})", &projects, &error));
    QVERIFY(error.contains(QStringLiteral("unsupported schema")));
    QVERIFY(!ProjectCatalog::parseCatalog(
        R"({"schemaVersion":1,"projects":[{"id":"../bad"}]})", &projects, &error));
    QVERIFY(!ProjectCatalog::parseCatalog(
        R"({"schemaVersion":1,"projects":[{
            "id":"unsafe-project","name":"Unsafe","platform":"N64",
            "gameTitles":["Unsafe"],"repositoryOwner":"Example","repositoryName":"Unsafe",
            "builds":{"linux-x86_64":{
                "assetNameRegex":"^unsafe$","packageFormat":"tar.gz",
                "executablePath":"../../outside"
            }}
        }]})", &projects, &error));

    // A toolchain must be a tool in the catalog; a tool has no games.
    const auto entry = [](const QString &id, const QString &platform, const QString &titles,
                          const QString &extra) {
        return QStringLiteral(R"({"id":")") + id + QStringLiteral(R"(","name":"Example","platform":")")
            + platform + QStringLiteral(R"(","developmentStatus":"alpha","gameTitles":)") + titles
            + QStringLiteral(R"(,"repositoryOwner":"Example","repositoryName":"Example",)"
                             R"("builds":{"linux-x86_64":{"assetNameRegex":"^a\\.zip$","packageFormat":"zip",)"
                             R"("executablePath":"bin/a"}})") + extra + QStringLiteral("}");
    };
    const QString tool = entry(QStringLiteral("tools"), QStringLiteral("Tools"), QStringLiteral("[]"),
                               QStringLiteral(R"(,"tool":true)"));
    const QString game = entry(QStringLiteral("game"), QStringLiteral("SNES"), QStringLiteral(R"(["Game"])"),
                               QStringLiteral(R"(,"toolchain":"tools")"));
    const auto catalog = [](const QStringList &items) {
        return (QStringLiteral(R"({"schemaVersion":1,"projects":[)") + items.join(QLatin1Char(','))
                + QStringLiteral("]}")).toUtf8();
    };
    QVERIFY2(ProjectCatalog::parseCatalog(catalog({tool, game}), &projects, &error), qPrintable(error));
    QCOMPARE(projects.size(), 2);
    QVERIFY(projects.at(0).toMap().value("tool").toBool());
    QCOMPARE(projects.at(1).toMap().value("toolchain").toString(), QStringLiteral("tools"));
    QVERIFY(!ProjectCatalog::parseCatalog(catalog({game}), &projects, &error));
    QVERIFY(!ProjectCatalog::parseCatalog(
        catalog({entry(QStringLiteral("tools"), QStringLiteral("Tools"), QStringLiteral(R"(["Game"])"),
                       QStringLiteral(R"(,"tool":true)"))}), &projects, &error));
    QVERIFY(!ProjectCatalog::parseCatalog(
        catalog({entry(QStringLiteral("game"), QStringLiteral("SNES"), QStringLiteral(R"(["Game"])"),
                       QStringLiteral(R"(,"tool":"yes")"))}), &projects, &error));
}

void ProjectCatalogTest::matchesGameByTitleAndPlatform()
{
    ProjectCatalog catalog;
    QVERIFY2(catalog.isLoaded(), qPrintable(catalog.errorString()));

    const QVariantList matches =
        catalog.projectsForGame(QStringLiteral("Banjo Kazooie"), QStringLiteral("N64"));
    QCOMPARE(matches.size(), 2);
    QCOMPARE(matches.first().toMap().value("id").toString(),
             QStringLiteral("banjo-kazooie-recompiled"));
    QCOMPARE(matches.at(1).toMap().value("id").toString(),
             QStringLiteral("lighthouse-banjo-kazooie"));

    // Games with a second launcher from HarbourMasters: the catalog's order
    // keeps the first project first.
    const QList<QPair<QString, QString>> secondLaunchers = {
        {QStringLiteral("The Legend of Zelda: Majora's Mask"), QStringLiteral("2ship2harkinian-majoras-mask")},
        {QStringLiteral("Mario Kart 64"), QStringLiteral("spaghettikart-mario-kart-64")},
        {QStringLiteral("Star Fox 64"), QStringLiteral("starship-star-fox-64")}
    };
    for (const auto &item : secondLaunchers) {
        const QVariantList found = catalog.projectsForGame(item.first, QStringLiteral("N64"));
        QVERIFY2(found.size() == 2, qPrintable(item.first));
        QCOMPARE(found.at(1).toMap().value("id").toString(), item.second);
    }
    QVERIFY(catalog.projectsForGame(
        QStringLiteral("Banjo-Kazooie"), QStringLiteral("PS1")).isEmpty());
    const QVariantList donkeyKongMatches = catalog.projectsForGame(
        QStringLiteral("Donkey Kong 64"), QStringLiteral("N64"));
    QCOMPARE(donkeyKongMatches.size(), 1);
    QCOMPARE(donkeyKongMatches.first().toMap().value("id").toString(),
             QStringLiteral("donkey-kong-64-recompiled"));

    const QVariantList marioMatches = catalog.projectsForGame(
        QStringLiteral("Super Mario 64"), QStringLiteral("N64"));
    QCOMPARE(marioMatches.size(), 2);
    QStringList marioProjectIds;
    for (const QVariant &entry : marioMatches)
        marioProjectIds.append(entry.toMap().value("id").toString());
    QVERIFY(marioProjectIds.contains(QStringLiteral("super-mario-64-recompiled")));
    QVERIFY(marioProjectIds.contains(QStringLiteral("ghostship-super-mario-64")));

    const QVariantList perfectDarkMatches = catalog.projectsForGame(
        QStringLiteral("Perfect Dark"), QStringLiteral("N64"));
    QCOMPARE(perfectDarkMatches.size(), 1);
    QCOMPARE(perfectDarkMatches.first().toMap().value("id").toString(),
             QStringLiteral("perfect-dark-recompiled"));
}

void ProjectCatalogTest::matchesNewN64ProjectsAndMultiplePorts()
{
    ProjectCatalog catalog;
    QVERIFY(catalog.isLoaded());

    const QList<QPair<QString, QString>> expected = {
        {QStringLiteral("Star Fox 64"), QStringLiteral("starfox-64-recompiled")},
        {QStringLiteral("Donkey Kong 64"), QStringLiteral("donkey-kong-64-recompiled")},
        {QStringLiteral("Mario Kart 64"), QStringLiteral("mario-kart-64-recompiled")},
        {QStringLiteral("Mario Party"), QStringLiteral("mario-party-recompiled")},
        {QStringLiteral("Mario Party 2"), QStringLiteral("mario-party-2-recompiled")},
        {QStringLiteral("Mario Party 3"), QStringLiteral("mario-party-3-recompiled")},
        {QStringLiteral("Super Smash Bros."), QStringLiteral("super-smash-bros-recompiled")},
        {QStringLiteral("Banjo-Tooie"), QStringLiteral("banjo-tooie-recompiled")},
        {QStringLiteral("Paper Mario"), QStringLiteral("paper-mario-64-recompiled")}
    };

    for (const auto &item : expected) {
        const QVariantList matches = catalog.projectsForGame(item.first, QStringLiteral("N64"));
        QVERIFY2(!matches.isEmpty(), qPrintable(item.first));
        QCOMPARE(matches.first().toMap().value(QStringLiteral("id")).toString(), item.second);
    }
}

void ProjectCatalogTest::matchesTenNewProjectsAndPlatforms()
{
    ProjectCatalog catalog;
    QVERIFY(catalog.isLoaded());
    const QList<QPair<QString, QString>> expected = {
        {QStringLiteral("Yoshi's Story"), QStringLiteral("yoshis-story-dinotale")},
        {QStringLiteral("Mega Man 64"), QStringLiteral("mega-man-64-recompiled")},
        {QStringLiteral("F-Zero X"), QStringLiteral("f-zero-x-recompiled")},
        {QStringLiteral("Mario Golf"), QStringLiteral("mario-golf-64-recompiled")},
        {QStringLiteral("The Legend of Zelda: Majora's Mask"), QStringLiteral("zelda64recomp-majoras-mask")},
        {QStringLiteral("The Legend of Zelda: Ocarina of Time"), QStringLiteral("ship-of-harkinian-ocarina-of-time")},
        {QStringLiteral("Pikmin"), QStringLiteral("open-nectar-pikmin")},
        {QStringLiteral("Pikmin 2"), QStringLiteral("open-nectar-pikmin")},
        {QStringLiteral("Super Mario Strikers"), QStringLiteral("super-mario-strikers-recompiled")},
        {QStringLiteral("The Legend of Zelda: Twilight Princess"), QStringLiteral("twilight-princess-dusklight")},
        {QStringLiteral("Luigi's Mansion"), QStringLiteral("luigis-mansion-recompiled")}
    };
    for (const auto &item : expected) {
        const QString platform = (item.second == QStringLiteral("open-nectar-pikmin")
            || item.second == QStringLiteral("super-mario-strikers-recompiled")
            || item.second == QStringLiteral("twilight-princess-dusklight")
            || item.second == QStringLiteral("luigis-mansion-recompiled"))
            ? QStringLiteral("GameCube") : QStringLiteral("N64");
        const QVariantList matches = catalog.projectsForGame(item.first, platform);
        QVERIFY2(!matches.isEmpty(), qPrintable(item.first));
        QCOMPARE(matches.first().toMap().value(QStringLiteral("id")).toString(), item.second);
    }
    QVERIFY(catalog.projectsForGame(QStringLiteral("The Legend of Zelda: Ocarina of Time"),
                                    QStringLiteral("GameCube")).isEmpty());
}

void ProjectCatalogTest::selectsOnlyPublishedLinuxPackagesForTenNewProjects()
{
    ProjectCatalog catalog;
    const auto accepts = [&catalog](const QString &id, const QString &arch,
                                    const QString &asset) {
        // These are the Linux packages, whichever system runs the test.
        return catalog.isAssetCompatible(id, QStringLiteral("linux-") + arch, asset);
    };
    QVERIFY(accepts("yoshis-story-dinotale", "x86_64", "DinoTale-0.1.8-linux.tar.gz"));
    QVERIFY(!accepts("yoshis-story-dinotale", "x86_64", "DinoTale-0.1.8-windows.zip"));
    QVERIFY(accepts("mega-man-64-recompiled", "x86_64", "MegaMan64Recompiled-v0.9.1-Linux-X64.zip"));
    QVERIFY(accepts("mega-man-64-recompiled", "aarch64", "MegaMan64Recompiled-v0.9.1-Linux-ARM64.zip"));
    QVERIFY(!accepts("mega-man-64-recompiled", "x86_64", "MegaMan64Recompiled-v0.9.1-Flatpak-X64.zip"));
    QVERIFY(accepts("f-zero-x-recompiled", "x86_64", "FZeroXRecompiled-v0.1.16-linux-x64.tar.gz"));
    QVERIFY(accepts("mario-golf-64-recompiled", "x86_64", "MarioGolfRecompiled-v0.1.74-linux-x64.tar.gz"));
    QVERIFY(accepts("zelda64recomp-majoras-mask", "x86_64", "Zelda64Recompiled-v1.2.2-Linux-X64.zip"));
    QVERIFY(accepts("zelda64recomp-majoras-mask", "aarch64", "Zelda64Recompiled-v1.2.2-Linux-ARM64.zip"));
    QVERIFY(!accepts("zelda64recomp-majoras-mask", "x86_64", "Zelda64Recompiled-v1.2.2-Linux-Flatpak-X64.zip"));
    QVERIFY(accepts("ship-of-harkinian-ocarina-of-time", "x86_64", "SoH-Dewey-Bravo.appimage"));
    QVERIFY(accepts("open-nectar-pikmin", "x86_64", "Open_Nectar-x86_64.AppImage"));
    QVERIFY(accepts("super-mario-strikers-recompiled", "x86_64", "strikers-linux-x86_64.AppImage"));
    QVERIFY(accepts("super-mario-strikers-recompiled", "aarch64", "strikers-linux-arm64.AppImage"));
    QVERIFY(accepts("twilight-princess-dusklight", "x86_64", "Dusklight-v2.0.3-linux-x86_64.AppImage"));
    QVERIFY(accepts("twilight-princess-dusklight", "aarch64", "Dusklight-v2.0.3-linux-arm64.AppImage"));
    QVERIFY(accepts("luigis-mansion-recompiled", "x86_64", "LuigisMansionRecompiled-1.1.6-linux-x86_64.tar.gz"));
    QVERIFY(!accepts("luigis-mansion-recompiled", "x86_64", "LuigisMansionRecompiled-1.1.6-windows-x64.zip"));
    const QVariantMap luigisMansion = catalog.project(QStringLiteral("luigis-mansion-recompiled"));
    const QVariantMap luigisMansionRule = luigisMansion.value(QStringLiteral("builds"))
        .toMap().value(QStringLiteral("linux-x86_64")).toMap();
    QCOMPARE(luigisMansionRule.value(QStringLiteral("executablePath")).toString(),
             QStringLiteral("LuigisMansionRecompiled.sh"));
}

void ProjectCatalogTest::selectsOnlyPublishedLinuxPackagesForNewProjects()
{
    ProjectCatalog catalog;
    const auto accepts = [&catalog](const QString &id, const QString &arch,
                                    const QString &asset) {
        // These are the Linux packages, whichever system runs the test.
        return catalog.isAssetCompatible(id, QStringLiteral("linux-") + arch, asset);
    };

    QVERIFY(accepts("starfox-64-recompiled", "x86_64",
        "Starfox64Recompiled-v1.0.3-Linux-X64-Release.zip"));
    QVERIFY(accepts("starfox-64-recompiled", "aarch64",
        "Starfox64Recompiled-v1.0.3-Linux-ARM64-Release.zip"));
    QVERIFY(!accepts("starfox-64-recompiled", "x86_64",
        "Starfox64Recompiled-v1.0.3-Flatpak-X64-Release.zip"));
    QVERIFY(accepts("donkey-kong-64-recompiled", "x86_64",
        "DK64Recompiled-Linux-X64-Release-1-0-3.zip"));
    QVERIFY(accepts("donkey-kong-64-recompiled", "aarch64",
        "DK64Recompiled-Linux-ARM64-Release-1-0-3.zip"));
    QVERIFY(accepts("mario-kart-64-recompiled", "x86_64",
        "MarioKart64Recompiled-v0.9.2-Linux-X64-Release.zip"));
    QVERIFY(accepts("mario-kart-64-recompiled", "aarch64",
        "MarioKart64Recompiled-v0.9.2-Linux-ARM64-Release.zip"));

    QVERIFY(accepts("mario-party-recompiled", "x86_64",
        "MarioPartyRecompiled-v0.2.14-linux-x64.tar.gz"));
    QVERIFY(accepts("mario-party-2-recompiled", "x86_64",
        "MarioParty2Recompiled-v0.2.17-linux-x64.tar.gz"));
    QVERIFY(accepts("mario-party-3-recompiled", "x86_64",
        "MarioParty3Recompiled-v0.2.26-linux-x64.tar.gz"));
    QVERIFY(accepts("super-smash-bros-recompiled", "x86_64",
        "SmashBrosRecompiled-v0.1.14-linux-x64.tar.gz"));
    QVERIFY(accepts("ghostship-super-mario-64", "x86_64",
        "Nautilus-Alfa-Linux.zip"));
    QVERIFY(accepts("banjo-tooie-recompiled", "x86_64",
        "BanjoTooieRecompiled-linux-x64.tar.gz"));
    const QVariantMap banjoTooie = catalog.project(QStringLiteral("banjo-tooie-recompiled"));
    const QVariantMap banjoTooieRule = banjoTooie.value(QStringLiteral("builds"))
        .toMap().value(QStringLiteral("linux-x86_64")).toMap();
    QCOMPARE(banjoTooieRule.value(QStringLiteral("executablePath")).toString(),
             QStringLiteral("run.sh"));
    QVERIFY(accepts("paper-mario-64-recompiled", "x86_64",
        "Paperboat-Mulberry-Delta-Linux.zip"));

    QVERIFY(!accepts("mario-party-recompiled", "x86_64",
        "MarioPartyRecompiled-v0.2.14-windows-x64.zip"));
    QVERIFY(!accepts("super-smash-bros-recompiled", "x86_64",
        "SmashBrosRecompiled-v0.1.14-windows-x64.zip"));
}

void ProjectCatalogTest::selectsOnlyCompatibleLinuxAssets()
{
    ProjectCatalog catalog;
    QVERIFY(catalog.isAssetCompatible(
        QStringLiteral("banjo-kazooie-recompiled"), QStringLiteral("linux-x86_64"),
        QStringLiteral("BanjoRecompiled-v1.0.2-Linux-X64.tar.gz")));
    QVERIFY(catalog.isAssetCompatible(
        QStringLiteral("banjo-kazooie-recompiled"), QStringLiteral("linux-aarch64"),
        QStringLiteral("BanjoRecompiled-v1.0.2-Linux-ARM64.tar.gz")));
    QVERIFY(!catalog.isAssetCompatible(
        QStringLiteral("banjo-kazooie-recompiled"), QStringLiteral("linux-x86_64"),
        QStringLiteral("BanjoRecompiled-v1.0.2-Windows.zip")));
    QVERIFY(!catalog.isAssetCompatible(
        QStringLiteral("banjo-kazooie-recompiled"), QStringLiteral("linux-x86_64"),
        QStringLiteral("BanjoRecompiled-v1.0.2-Linux-Flatpak-X64.zip")));
    QVERIFY(!catalog.isAssetCompatible(
        QStringLiteral("banjo-kazooie-recompiled"), QStringLiteral("riscv64"),
        QStringLiteral("BanjoRecompiled-v1.0.2-Linux-X64.tar.gz")));
    QVERIFY(catalog.isAssetCompatible(
        QStringLiteral("diddy-kong-racing-recompiled"), QStringLiteral("linux-x86_64"),
        QStringLiteral("DKR-R-1.0.15-Linux-x86_64.AppImage")));
    QVERIFY(catalog.isAssetCompatible(
        QStringLiteral("diddy-kong-racing-recompiled"), QStringLiteral("linux-aarch64"),
        QStringLiteral("DKR-R-1.0.15-Linux-aarch64.AppImage")));

    // Conker's published archive has a versioned filename and a top-level
    // directory containing ConkerRecomp.
    QVERIFY(catalog.isAssetCompatible(
        QStringLiteral("conkers-bad-fur-day-recompiled"), QStringLiteral("linux-x86_64"),
        QStringLiteral("ConkerRecompiled-V0.1.6-Linux.tar.gz")));
    QVERIFY(!catalog.isAssetCompatible(
        QStringLiteral("conkers-bad-fur-day-recompiled"), QStringLiteral("linux-x86_64"),
        QStringLiteral("ConkerRecompiled-V0.1.6-Linux-Flatpak.tar.gz")));

    // Snap64 publishes separate x86_64 and ARM64 Linux archives, alongside
    // Flatpak assets that must never be offered by RecompStation.
    QVERIFY(catalog.isAssetCompatible(
        QStringLiteral("pokemon-snap-recompiled"), QStringLiteral("linux-x86_64"),
        QStringLiteral("Snap64Recomp-1.1.7-linux-x86_64.tar.gz")));
    QVERIFY(catalog.isAssetCompatible(
        QStringLiteral("pokemon-snap-recompiled"), QStringLiteral("linux-aarch64"),
        QStringLiteral("Snap64Recomp-1.1.7-linux-arm64.tar.gz")));
    QVERIFY(!catalog.isAssetCompatible(
        QStringLiteral("pokemon-snap-recompiled"), QStringLiteral("linux-x86_64"),
        QStringLiteral("Snap64Recomp-1.1.7-linux-x86_64.flatpak")));

    QVERIFY(catalog.isAssetCompatible(
        QStringLiteral("super-mario-64-recompiled"), QStringLiteral("linux-x86_64"),
        QStringLiteral("SuperMario64Recompiled-v0.1.13-linux-x64.tar.gz")));
    QVERIFY(!catalog.isAssetCompatible(
        QStringLiteral("super-mario-64-recompiled"), QStringLiteral("linux-x86_64"),
        QStringLiteral("SuperMario64Recompiled-v0.1.13-windows-x64.zip")));
    QVERIFY(catalog.isAssetCompatible(
        QStringLiteral("perfect-dark-recompiled"), QStringLiteral("linux-x86_64"),
        QStringLiteral("PerfectDarkRecompiled-v0.1.14-linux-x64.tar.gz")));
    QVERIFY(!catalog.isAssetCompatible(
        QStringLiteral("perfect-dark-recompiled"), QStringLiteral("linux-x86_64"),
        QStringLiteral("PerfectDarkRecompiled-v0.1.14-windows-x64.zip")));
}

void ProjectCatalogTest::filtersReleaseAssetsForCurrentArchitecture()
{
    ProjectCatalog catalog;
    QVERIFY(catalog.isLoaded());

    const QVariantList assets = {
        QVariantMap{{"name", "BanjoRecompiled-v1.0.2-Linux-X64.tar.gz"},
                    {"downloadUrl", "https://example.test/linux.tar.gz"}},
        QVariantMap{{"name", "BanjoRecompiled-v1.0.2-Windows.zip"},
                    {"downloadUrl", "https://example.test/windows.zip"}},
        QVariantMap{{"name", "checksums.txt"},
                    {"downloadUrl", "https://example.test/checksums.txt"}}
    };

    const QVariantList compatible = catalog.compatibleAssets(
        QStringLiteral("banjo-kazooie-recompiled"), assets,
        QStringLiteral("linux-") + catalog.currentArchitecture());
    const QString architecture = catalog.currentArchitecture();
    if (architecture == QStringLiteral("x86_64")) {
        QCOMPARE(compatible.size(), 1);
        QCOMPARE(compatible.first().toMap().value("name").toString(),
                 QStringLiteral("BanjoRecompiled-v1.0.2-Linux-X64.tar.gz"));
    } else if (architecture == QStringLiteral("aarch64")) {
        QVERIFY(compatible.isEmpty());
    } else {
        QVERIFY(compatible.isEmpty());
    }
}

void ProjectCatalogTest::explainsMissingCompatibleAssets()
{
    ProjectCatalog catalog;
    QVERIFY(catalog.isLoaded());
    if (catalog.currentArchitecture() != QStringLiteral("x86_64"))
        QSKIP("The bundled catalog's packages are described for x86_64.");
    const QString project = QStringLiteral("banjo-kazooie-recompiled");
    auto names = [](const QStringList &list) {
        QVariantList assets;
        for (const QString &name : list)
            assets.append(QVariantMap{{"name", name}, {"downloadUrl", "https://example.test/" + name}});
        return assets;
    };
    auto explain = [&](const QStringList &list) {
        return catalog.explainNoCompatibleAsset(project, names(list), QStringLiteral("linux-x86_64"));
    };

    QVERIFY(explain({}).contains(QStringLiteral("no downloads")));
    QVERIFY(explain({"Game-Windows-x64.zip", "Game-macOS.dmg"}).contains(QStringLiteral("Windows and macOS only")));
    QVERIFY(explain({"Game-darwin-universal.zip"}).contains(QStringLiteral("macOS only")));
    QVERIFY(explain({"Game.exe"}).contains(QStringLiteral("Windows only")));
    QVERIFY(explain({"Game-Setup.msi"}).contains(QStringLiteral("Windows only")));
    QVERIFY(!explain({"Game-darwin-universal.zip"}).contains(QStringLiteral("Windows")));
    QVERIFY(explain({"Game-Linux-aarch64.tar.gz"}).contains(QStringLiteral("only for ARM")));
    QVERIFY(explain({"Game.flatpak", "Game-Windows.zip"}).contains(QStringLiteral("Flatpak")));
    QVERIFY(explain({"checksums.txt"}).contains(QStringLiteral("x86_64")));
    QVERIFY(catalog.explainNoCompatibleAsset(QStringLiteral("not-a-project"), names({"a.zip"}))
                .contains(QStringLiteral("catalog")));
}

void ProjectCatalogTest::normalizesArchitectures()
{
    QCOMPARE(ProjectCatalog::normalizeArchitecture(QStringLiteral("x86_64")),
             QStringLiteral("x86_64"));
    QCOMPARE(ProjectCatalog::normalizeArchitecture(QStringLiteral("amd64")),
             QStringLiteral("x86_64"));
    QCOMPARE(ProjectCatalog::normalizeArchitecture(QStringLiteral("arm64")),
             QStringLiteral("aarch64"));
    QVERIFY(ProjectCatalog::normalizeArchitecture(QStringLiteral("riscv64")).isEmpty());
}

namespace {
QByteArray catalogWithLaunch(const QByteArray &launch)
{
    return QByteArray(R"({"schemaVersion": 1, "projects": [{
        "id": "sample-project", "name": "Sample Recompiled", "developmentStatus": "playable",
        "platform": "N64", "gameTitles": ["Sample Game"],
        "repositoryOwner": "ExampleOrg", "repositoryName": "SampleProject",
        "builds": {"linux-x86_64": {"assetNameRegex": "^sample\\.tar\\.gz$",
                                      "packageFormat": "tar.gz", "executablePath": "sample"}})")
        + (launch.isEmpty() ? QByteArray() : QByteArray(", \"launch\": ") + launch)
        + QByteArray("}]}");
}
}

void ProjectCatalogTest::parsesLaunchRecipes()
{
    QVariantList projects;
    QString error;
    // "bios": where the launcher keeps the player's GBA BIOS.
    const QByteArray withBios = R"({"method": "selectfile", "fileExtensions": ["gba"],
        "selectFiles": [{"folder": "launcher", "file": "rom.cfg", "format": "firstline"}],
        "bios": {"system": "gba", "required": true,
                 "selectFile": {"folder": "launcher", "file": "bios.cfg", "format": "firstline"}}})";
    QVERIFY2(ProjectCatalog::parseCatalog(catalogWithLaunch(withBios), &projects, &error), qPrintable(error));
    QCOMPARE(projects.first().toMap().value("launch").toMap().value("bios").toMap()
                 .value("selectFile").toMap().value("file").toString(), QStringLiteral("bios.cfg"));
    // A flag with the game in it ("--game={gamePath}"): allowed and hands it over.
    QVERIFY2(ProjectCatalog::parseCatalog(catalogWithLaunch(
        R"({"method": "fileargument", "arguments": ["--game={gamePath}"], "fileExtensions": ["3ds"],
            "prepare": {"arguments": ["--prepare", "--game={gamePath}"], "done": "user/setup/ready.json"}})"),
        &projects, &error), qPrintable(error));
    QVERIFY(!ProjectCatalog::parseCatalog(catalogWithLaunch(
        R"({"method": "fileargument", "arguments": ["--game={other}"], "fileExtensions": ["3ds"]})"), &projects, &error));
    QVERIFY(!ProjectCatalog::parseCatalog(catalogWithLaunch(
        R"({"method": "fileargument", "arguments": ["--game=/etc/passwd"], "fileExtensions": ["3ds"]})"), &projects, &error));
    QVERIFY2(ProjectCatalog::parseCatalog(catalogWithLaunch(withBios), &projects, &error), qPrintable(error));
    // Not set: no build on first start.
    QVERIFY(!projects.first().toMap().value("buildsOnFirstStart").toBool());
    QByteArray building = catalogWithLaunch({});
    building.replace("\"platform\": \"N64\"", "\"platform\": \"N64\", \"buildsOnFirstStart\": true");
    QVERIFY2(ProjectCatalog::parseCatalog(building, &projects, &error), qPrintable(error));
    QVERIFY(projects.first().toMap().value("buildsOnFirstStart").toBool());
    for (const QByteArray &badBios : {
             QByteArray(R"({"system": "psx", "required": true, "selectFile": {"folder": "launcher", "file": "b.cfg", "format": "firstline"}})"),
             QByteArray(R"({"system": "gba", "selectFile": {"folder": "launcher", "file": "b.cfg", "format": "firstline"}})"),
             QByteArray(R"({"system": "gba", "required": true})"),
             QByteArray(R"({"system": "gba", "required": true, "placeFile": {"folder": "launcher", "file": "../bios.bin"}})"),
             QByteArray(R"({"system": "gba", "required": true, "placeFile": {"folder": "launcher", "file": "{name}"}})"),
             QByteArray(R"({"system": "gba", "required": true, "path": "/bios.bin", "placeFile": {"folder": "launcher", "file": "bios.bin"}})")}) {
        QByteArray launch = withBios;
        launch.replace(launch.indexOf("{\"system\""), launch.size() - launch.indexOf("{\"system\"") - 1, badBios);
        QVERIFY2(!ProjectCatalog::parseCatalog(catalogWithLaunch(launch), &projects, &error), badBios.constData());
    }
    QVERIFY2(ProjectCatalog::parseCatalog(catalogWithLaunch({}), &projects, &error), qPrintable(error));
    QCOMPARE(projects.first().toMap().value("launch").toMap().value("method").toString(),
             QStringLiteral("manual"));

    const QByteArray valid = R"({"method": "n64recomp", "dataFolder": "SampleRecompiled",
        "romFileName": "sample.n64.us.1.0.z64", "romName": "SAMPLE", "romXxh3": "1b67585d56e07f8c",
        "romVersion": "North America 1.0", "graphicsFile": "graphics.json"})";
    QVERIFY2(ProjectCatalog::parseCatalog(catalogWithLaunch(valid), &projects, &error), qPrintable(error));
    const QVariantMap launch = projects.first().toMap().value("launch").toMap();
    QCOMPARE(launch.value("dataFolder").toString(), QStringLiteral("SampleRecompiled"));
    QCOMPARE(launch.value("romXxh3").toString(), QStringLiteral("1B67585D56E07F8C"));

    const QList<QByteArray> invalid = {
        R"({"method": "script"})",
        R"({"method": "n64recomp", "dataFolder": "../evil", "romFileName": "a.z64", "romName": "A", "romXxh3": "1B67585D56E07F8C"})",
        R"({"method": "n64recomp", "dataFolder": ".config", "romFileName": "a.z64", "romName": "A", "romXxh3": "1B67585D56E07F8C"})",
        R"({"method": "n64recomp", "dataFolder": "Ok", "romFileName": "sub/a.z64", "romName": "A", "romXxh3": "1B67585D56E07F8C"})",
        R"({"method": "n64recomp", "dataFolder": "Ok", "romFileName": "a.exe", "romName": "A", "romXxh3": "1B67585D56E07F8C"})",
        R"({"method": "n64recomp", "dataFolder": "Ok", "romFileName": "a.z64", "romName": "A"})",
        R"({"method": "n64recomp", "dataFolder": "Ok", "romFileName": "a.z64", "romName": "A", "romXxh3": "XYZ"})",
        R"({"method": "harbourmasters", "dataFolder": "ok", "romFileName": "a.z64", "romName": "A", "dataFiles": ["../saves"]})",
        R"("n64recomp")",
        // New recipe kinds: nothing beyond flags, placeholders and folder settings.
        R"({"method": "romfolder", "dataFolder": "Ok", "romFileName": "a/b/c.z64", "romXxh3": "1B67585D56E07F8C"})",
        R"({"method": "romfolder", "dataFolder": "Ok", "romFileName": "a.z64"})",
        R"({"method": "romfolder", "dataFolder": "Ok", "romFileName": "a.z64", "romXxh3": "1B67585D56E07F8C", "environment": {"LD_PRELOAD": "{dataFolder}"}})",
        R"({"method": "romfolder", "dataFolder": "Ok", "romFileName": "a.z64", "romXxh3": "1B67585D56E07F8C", "environment": {"PATH": "{dataFolder}"}})",
        R"({"method": "romfolder", "dataFolder": "Ok", "romFileName": "a.z64", "romXxh3": "1B67585D56E07F8C", "environment": {"GAME_DIR": "/tmp"}})",
        R"({"method": "romfolder", "dataFolder": "Ok", "romFileName": "a.z64", "romXxh3": "1B67585D56E07F8C", "arguments": ["; rm -rf ~"]})",
        R"({"method": "romfolder", "dataFolder": "Ok", "romFileName": "a.z64", "romXxh3": "1B67585D56E07F8C", "arguments": ["{gamePath}"]})",
        R"({"method": "romfolder", "dataFolder": "Ok", "romFileName": "a.z64", "romXxh3": "1B67585D56E07F8C", "savesSubfolder": "../x"})",
        R"({"method": "n64recomp", "dataFolder": "Ok", "romFileName": "a.z64", "romName": "A", "romXxh3": "1B67585D56E07F8C", "arguments": ["--x"]})",
        R"({"method": "discargument", "arguments": ["--disc"]})",
        R"({"method": "discargument", "arguments": ["--disc", "{gamePath}", "--exec=/bin/sh"]})",
        R"({"method": "discargument", "arguments": ["--disc", "{gamePath}"], "fileExtensions": ["is o"]})",
        // Only HarbourMasters launchers pick the file themselves.
        R"({"method": "n64recomp", "dataFolder": "Ok", "romFileName": "a.z64", "romName": "A", "romXxh3": "1B67585D56E07F8C", "picksGameFile": true})",
        R"({"method": "harbourmasters", "dataFolder": "ok", "romName": "A"})",
        // selectfile: names only, never a path or the game on the command line.
        R"({"method": "selectfile"})",
        R"({"method": "selectfile", "arguments": ["{gamePath}"], "selectFiles": [{"folder": "launcher", "file": "rom.cfg", "format": "firstline"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "file": "../rom.cfg", "format": "firstline"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "/etc", "file": "rom.cfg", "format": "firstline"}]})",
        // setOnce: a short plain setting in a JSON key, never a path or a whole file.
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "file": "rom.cfg", "format": "firstline"}], "setOnce": []})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "file": "rom.cfg", "format": "firstline"}], "setOnce": [{"folder": "launcher", "file": "c.json", "format": "jsonkey", "key": "language", "set": "../x"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "file": "rom.cfg", "format": "firstline"}], "setOnce": [{"folder": "launcher", "file": "c.json", "format": "whole", "set": "en"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "file": "rom.cfg", "format": "firstline"}], "setOnce": [{"folder": "launcher", "file": "c.json", "format": "jsonkey", "key": "language"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "file": "rom.cfg", "format": "firstline"}], "setOnce": [{"folder": "launcher", "file": "c.json", "format": "jsonkey", "key": "image_path", "value": "folder", "set": "en"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "userdata", "file": "rom.cfg", "format": "firstline"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "file": "rom.cfg", "format": "script"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "file": "a.cfg", "format": "quotedkey"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "userdata", "appName": "a", "file": "a.cfg", "format": "whole", "folderVariable": "PATH"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "userdata", "appName": "a", "file": "a.cfg", "format": "whole", "portableMarker": "p.txt", "portableSubfolder": ".."}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "appOrg": "o", "file": "a.cfg", "format": "whole"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "userdata", "appName": "a", "file": "a.ini", "format": "keyvalue"}]})",
        R"({"method": "romfolder", "dataFolder": "Ok", "romFileName": "a.z64", "romSha1": "XYZ"})",
        R"({"method": "romfolder", "dataFolder": "Ok", "romFileName": "a.z64", "romXxh3": "1B67585D56E07F8C", "romSha1": "abe01e4aeb033b6c0836819f549c791b26cfde83"})",
        R"({"method": "romfolder", "installFolder": true, "dataFolder": "Ok", "romFileName": "a.z64", "romSha1": "abe01e4aeb033b6c0836819f549c791b26cfde83"})",
        R"({"method": "n64recomp", "installFolder": true, "dataFolder": "Ok", "romFileName": "a.z64", "romName": "A", "romXxh3": "1B67585D56E07F8C"})",
        // Plain values: a number or a file in the launcher's folder, nothing more.
        R"({"method": "discargument", "arguments": ["{gamePath}", "../outside.dol"]})",
        R"({"method": "discargument", "arguments": ["{gamePath}", "/bin/sh"]})",
        // gameVariable: a path variable only, and without it the game goes in the arguments.
        R"({"method": "fileargument", "arguments": [], "gameVariable": "PATH"})",
        R"({"method": "fileargument", "arguments": [], "gameVariable": "LD_PRELOAD"})",
        R"({"method": "fileargument", "arguments": [], "gameVariable": "WINEDLLOVERRIDES"})",
        // dataFolder: an allowed variable and a folder inside the launcher's own.
        R"({"method": "fileargument", "arguments": ["{gamePath}"], "dataFolder": {"variable": "PATH", "folder": "d"}})",
        R"({"method": "fileargument", "arguments": ["{gamePath}"], "dataFolder": {"variable": "A_DATA", "folder": "../d"}})",
        R"({"method": "fileargument", "arguments": ["{gamePath}"], "dataFolder": {"variable": "A_DATA"}})",
        // inikey sections, jsonkey keys and folder bases.
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "file": "a.ini", "format": "inikey"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "file": "a.ini", "format": "keyvalue", "key": "a", "section": "game"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "file": "a.ini", "format": "inikey", "key": "a", "section": "[x]"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "file": "a.json", "format": "jsonkey", "key": "a\"b"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "file": "a/b/c/d.json", "format": "jsonlist", "key": "a"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "file": "../c.json", "format": "jsonlist", "key": "a"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "file": "c.json", "format": "jsonlist"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "linuxBase": "config", "file": "a.cfg", "format": "whole"}]})",
        // tomlkey needs a key; "value" is "folder" or left out.
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "file": "settings.toml", "format": "tomlkey"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "file": "a.toml", "format": "tomlkey", "key": "games", "value": "file"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "launcher", "file": "a.toml", "format": "tomlkey", "key": "games", "value": 1}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "userdata", "appName": "a", "windowsBase": "system32", "file": "a.cfg", "format": "whole"}]})",
        R"({"method": "selectfile", "selectFiles": [{"folder": "userdata", "appName": "a", "linuxBase": "cache", "file": "a.cfg", "format": "whole"}]})",
        // placefile: extensions, a name in at most one subfolder, {name} last.
        R"({"method": "placefile", "placeFile": {"folder": "launcher", "file": "{name}"}})",
        R"({"method": "placefile", "fileExtensions": ["iso"], "placeFile": {"folder": "launcher", "file": "../{name}"}})",
        R"({"method": "placefile", "fileExtensions": ["iso"], "placeFile": {"folder": "launcher", "file": "a/b/{name}"}})",
        R"({"method": "placefile", "fileExtensions": ["iso"], "placeFile": {"folder": "launcher", "file": "{name}.bak"}})",
        R"({"method": "placefile", "fileExtensions": ["iso"], "placeFile": {"folder": "launcher"}})",
        R"({"method": "placefile", "fileExtensions": ["iso"], "placeFile": {"folder": "/tmp", "file": "{name}"}})",
        R"({"method": "placefile", "fileExtensions": ["iso"], "placeFile": {"folder": "launcher", "file": "{name}"}, "arguments": ["{gamePath}"]})",
        R"({"method": "placefile", "fileExtensions": ["iso"], "placeFile": {"folder": "launcher", "file": "{name}", "copy": "yes"}})",
        // setUpFile: a folder and a file, not with a prepare step, numbered
        // discs or arguments that name the placed file.
        R"({"method": "discargument", "arguments": ["{gamePath}"], "setUpFile": {"folder": "launcher"}})",
        R"({"method": "discargument", "arguments": ["{gamePath}"], "setUpFile": {"folder": "launcher", "file": "../game"}})",
        R"({"method": "discargument", "arguments": ["{gamePath}"], "prepare": {"arguments": ["{gamePath}"]}, "setUpFile": {"folder": "launcher", "file": "game"}})",
        R"({"method": "placefile", "fileExtensions": ["iso"], "placeFile": {"folder": "launcher", "file": "Disc {n}.{ext}"}, "setUpFile": {"folder": "launcher", "file": "maps"}})",
        R"({"method": "placefile", "fileExtensions": ["iso"], "placeFile": {"folder": "launcher", "file": "{name}"}, "arguments": ["{placedPath}"], "setUpFile": {"folder": "launcher", "file": "maps"}})"
    };
    for (const QByteArray &launchJson : invalid)
        QVERIFY2(!ProjectCatalog::parseCatalog(catalogWithLaunch(launchJson), &projects, &error),
                 launchJson.constData());

    // A HarbourMasters launcher with its own file picker needs no ROM file name.
    QVERIFY2(ProjectCatalog::parseCatalog(catalogWithLaunch(
        R"({"method": "harbourmasters", "dataFolder": "ok", "romName": "A", "picksGameFile": true})"), &projects, &error),
             qPrintable(error));
    QVERIFY(projects.first().toMap().value("launch").toMap().value("picksGameFile").toBool());

    const QByteArray romFolder = R"({"method": "romfolder", "dataFolder": "Sample",
        "romFileName": "rom/sample.z64", "romXxh3": "1b67585d56e07f8c", "romVersion": "North America",
        "arguments": ["{romPath}"], "environment": {"SAMPLE_DATA_DIR": "{dataFolder}"},
        "dataFiles": ["saves"], "savesSubfolder": "userdata/saves"})";
    QVERIFY2(ProjectCatalog::parseCatalog(catalogWithLaunch(romFolder), &projects, &error), qPrintable(error));
    const QVariantMap folderRecipe = projects.first().toMap().value("launch").toMap();
    QCOMPARE(folderRecipe.value("arguments").toStringList(), QStringList{QStringLiteral("{romPath}")});
    QCOMPARE(folderRecipe.value("environment").toMap().value("SAMPLE_DATA_DIR").toString(),
             QStringLiteral("{dataFolder}"));
    QCOMPARE(folderRecipe.value("savesSubfolder").toString(), QStringLiteral("userdata/saves"));

    const QByteArray disc = R"({"method": "discargument", "arguments": ["--disc", "{gamePath}"],
        "fileExtensions": ["ISO", "rvz"], "firstStartNote": "Takes a while."})";
    QVERIFY2(ProjectCatalog::parseCatalog(catalogWithLaunch(disc), &projects, &error), qPrintable(error));
    const QVariantMap discRecipe = projects.first().toMap().value("launch").toMap();
    QCOMPARE(discRecipe.value("fileExtensions").toStringList(),
             (QStringList{QStringLiteral("iso"), QStringLiteral("rvz")}));

    const QByteArray variable = R"({"method": "fileargument", "arguments": [], "gameVariable": "GAME_RETAIL_ROM",
        "fileExtensions": ["sfc"]})";
    QVERIFY2(ProjectCatalog::parseCatalog(catalogWithLaunch(variable), &projects, &error), qPrintable(error));
    QCOMPARE(projects.first().toMap().value("launch").toMap().value("gameVariable").toString(),
             QStringLiteral("GAME_RETAIL_ROM"));

    const QByteArray ini = R"({"method": "selectfile", "selectFiles": [{"folder": "userdata", "appName": "Game",
        "linuxBase": "config", "windowsBase": "local", "file": "game.ini", "format": "inikey", "key": "disc",
        "section": "game"}, {"folder": "launcher", "file": "config.json", "format": "jsonkey", "key": "backend.discPath"},
        {"folder": "launcher", "file": "session/launcher.json", "format": "jsonlist", "key": "recent_roms"}]})";
    QVERIFY2(ProjectCatalog::parseCatalog(catalogWithLaunch(ini), &projects, &error), qPrintable(error));
    const QVariantList files = projects.first().toMap().value("launch").toMap().value("selectFiles").toList();
    QCOMPARE(files.first().toMap().value("section").toString(), QStringLiteral("game"));
    QCOMPARE(files.first().toMap().value("windowsBase").toString(), QStringLiteral("local"));
    QCOMPARE(files.at(1).toMap().value("key").toString(), QStringLiteral("backend.discPath"));
    QCOMPARE(files.last().toMap().value("file").toString(), QStringLiteral("session/launcher.json"));

    const QByteArray toml = R"({"method": "selectfile", "selectFiles": [{"folder": "userdata", "appName": "mario-kart-7",
        "linuxBase": "config", "windowsBase": "roaming", "file": "settings.toml", "format": "tomlkey", "key": "games",
        "value": "folder"}]})";
    QVERIFY2(ProjectCatalog::parseCatalog(catalogWithLaunch(toml), &projects, &error), qPrintable(error));
    const QVariantMap tomlEntry =
        projects.first().toMap().value("launch").toMap().value("selectFiles").toList().first().toMap();
    QCOMPARE(tomlEntry.value("format").toString(), QStringLiteral("tomlkey"));
    QCOMPARE(tomlEntry.value("value").toString(), QStringLiteral("folder"));

    const QByteArray place = R"({"method": "placefile", "fileExtensions": ["iso", "gcm"],
        "placeFile": {"folder": "launcher", "file": "roms/{name}"}, "arguments": [],
        "windowsArguments": ["generated/main.dol", "--iso", "{placedPath}", "--max-blocks", "1000000"]})";
    QVERIFY2(ProjectCatalog::parseCatalog(catalogWithLaunch(place), &projects, &error), qPrintable(error));
    const QVariantMap placeRecipe = projects.first().toMap().value("launch").toMap();
    QCOMPARE(placeRecipe.value("placeFile").toMap().value("file").toString(), QStringLiteral("roms/{name}"));
    QCOMPARE(placeRecipe.value("windowsArguments").toStringList().at(2), QStringLiteral("{placedPath}"));
    QVERIFY(!placeRecipe.value("placeFile").toMap().value("copy").toBool());
    const QByteArray copied = R"({"method": "placefile", "fileExtensions": ["sfc"],
        "placeFile": {"folder": "launcher", "file": "Game.sfc", "copy": true}})";
    QVERIFY2(ProjectCatalog::parseCatalog(catalogWithLaunch(copied), &projects, &error), qPrintable(error));
    QVERIFY(projects.first().toMap().value("launch").toMap().value("placeFile").toMap().value("copy").toBool());
}

void ProjectCatalogTest::noGameHasMoreThanTwoProjects()
{
    // Game Details offers at most two launchers for one game (decided
    // 2026-11-26), so the catalog never lists a third project for a title.
    ProjectCatalog catalog;
    QVERIFY2(catalog.isLoaded(), qPrintable(catalog.errorString()));
    QHash<QString, QStringList> projectsByTitle;
    for (const QVariant &entry : catalog.projects()) {
        const QVariantMap project = entry.toMap();
        QSet<QString> titles;
        for (const QString &title : project.value("gameTitles").toStringList())
            titles.insert(title.toCaseFolded().simplified());
        for (const QString &title : std::as_const(titles))
            projectsByTitle[title].append(project.value("id").toString());
    }
    for (auto it = projectsByTitle.cbegin(); it != projectsByTitle.cend(); ++it)
        QVERIFY2(it.value().size() <= 2,
                 qPrintable(it.key() + QStringLiteral(": ") + it.value().join(QStringLiteral(", "))));
}

void ProjectCatalogTest::bundledLaunchRecipesAreComplete()
{
    ProjectCatalog catalog;
    QVERIFY2(catalog.isLoaded(), qPrintable(catalog.errorString()));
    int prepared = 0;
    for (const QVariant &entry : catalog.projects()) {
        const QVariantMap launch = entry.toMap().value("launch").toMap();
        const QString method = launch.value("method").toString();
        QVERIFY(!method.isEmpty());
        // Every project names the game file it needs, briefly (tools
        // such as the build tools need none).
        if (entry.toMap().value("tool").toBool())
            continue;
        const QString romFile = entry.toMap().value("romFile").toString();
        QVERIFY2(!romFile.isEmpty() && romFile.size() <= 60,
                 qPrintable(entry.toMap().value("id").toString()));
        if (method == QStringLiteral("n64recomp")) {
            QVERIFY(!launch.value("romXxh3").toString().isEmpty());
            QVERIFY(!launch.value("romVersion").toString().isEmpty());
            ++prepared;
        }
    }
    QVERIFY(prepared >= 17);
    QCOMPARE(catalog.project(QStringLiteral("pokemon-snap-recompiled"))
                 .value("launch").toMap().value("method").toString(), QStringLiteral("romfolder"));
    QCOMPARE(catalog.project(QStringLiteral("snowboard-kids-recompiled"))
                 .value("launch").toMap().value("method").toString(), QStringLiteral("romfolder"));
    QCOMPARE(catalog.project(QStringLiteral("luigis-mansion-recompiled"))
                 .value("launch").toMap().value("method").toString(), QStringLiteral("discargument"));
    for (const QString &id : {QStringLiteral("super-metroid-recompiled"), QStringLiteral("mega-man-x-recompiled")}) {
        const QVariantMap launch = catalog.project(id).value("launch").toMap();
        QCOMPARE(launch.value("method").toString(), QStringLiteral("fileargument"));
        // Their own launcher opens with the ROM selected, so settings and
        // mods stay reachable.
        QCOMPARE(launch.value("arguments").toStringList(),
                 (QStringList{QStringLiteral("--launcher"), QStringLiteral("--rom"), QStringLiteral("{gamePath}")}));
    }
    // Launchers that open with the game chosen but not started: the game
    // goes into their own settings file, never onto the command line.
    for (const QString &id : {QStringLiteral("super-mario-world-recompiled"), QStringLiteral("dkc2-recomp"),
                              QStringLiteral("dkc3-recomp"), QStringLiteral("paper-cut-ttyd"), QStringLiteral("melee-pc")}) {
        const QVariantMap launch = catalog.project(id).value("launch").toMap();
        QVERIFY2(launch.value("method").toString() == QStringLiteral("selectfile"), qPrintable(id));
        QVERIFY(!launch.value("selectFiles").toList().isEmpty());
        QVERIFY(!launch.value("arguments").toStringList().contains(QStringLiteral("{gamePath}")));
    }
    QCOMPARE(catalog.project(QStringLiteral("melee-pc")).value("launch").toMap().value("selectFiles").toList()
                 .first().toMap().value("key").toString(), QStringLiteral("disc"));
    QCOMPARE(catalog.project(QStringLiteral("banjo-kazooie-recompiled"))
                 .value("launch").toMap().value("romFileName").toString(),
             QStringLiteral("bk.n64.us.1.0.z64"));
}

void ProjectCatalogTest::detectsSystemFromKernelType()
{
    QCOMPARE(ProjectCatalog::systemForKernelType(QStringLiteral("linux")), QStringLiteral("linux"));
    QCOMPARE(ProjectCatalog::systemForKernelType(QStringLiteral("winnt")), QStringLiteral("windows"));
    QVERIFY(ProjectCatalog::systemForKernelType(QStringLiteral("darwin")).isEmpty());

    ProjectCatalog catalog;
    // The build key combines the running system and processor.
    if (!catalog.currentSystem().isEmpty() && !catalog.currentArchitecture().isEmpty()) {
        QCOMPARE(catalog.currentBuild(),
                 catalog.currentSystem() + QLatin1Char('-') + catalog.currentArchitecture());
    }
#ifdef Q_OS_LINUX
    QCOMPARE(catalog.currentSystem(), QStringLiteral("linux"));
#endif
}

namespace {
QByteArray twoSystemCatalog()
{
    return QByteArray(R"({"schemaVersion": 1, "projects": [{
        "id": "both-builds", "name": "Both Recompiled", "developmentStatus": "playable",
        "platform": "N64", "gameTitles": ["Both Game"],
        "repositoryOwner": "ExampleOrg", "repositoryName": "Both",
        "builds": {
            "linux-x86_64": {"assetNameRegex": "^Both-.*-Linux-X64\\.tar\\.gz$",
                             "packageFormat": "tar.gz", "executablePath": "Both"},
            "windows-x86_64": {"assetNameRegex": "^Both-.*-Windows-X64\\.zip$",
                               "packageFormat": "zip", "executablePath": "Both.exe"}
        }
    }, {
        "id": "windows-only", "name": "Windows Recompiled", "developmentStatus": "beta",
        "platform": "N64", "gameTitles": ["Windows Game"],
        "repositoryOwner": "ExampleOrg", "repositoryName": "WindowsOnly",
        "builds": {
            "windows-x86_64": {"assetNameRegex": "^WindowsOnly\\.exe$",
                               "packageFormat": "executable", "executablePath": "WindowsOnly.exe"}
        }
    }]})");
}

QByteArray windowsRule(const QByteArray &format, const QByteArray &executable)
{
    return QByteArray(R"({"schemaVersion": 1, "projects": [{
        "id": "rule-test", "name": "Rule Test", "developmentStatus": "playable",
        "platform": "N64", "gameTitles": ["Rule Game"],
        "repositoryOwner": "ExampleOrg", "repositoryName": "RuleTest",
        "builds": {"windows-x86_64": {"assetNameRegex": "^rule$", "packageFormat": ")")
        + format + QByteArray(R"(", "executablePath": ")") + executable + QByteArray(R"("}}}]})");
}
}

void ProjectCatalogTest::parsesBuildsPerSystem()
{
    QVariantList projects;
    QString error;
    QVERIFY2(ProjectCatalog::parseCatalog(twoSystemCatalog(), &projects, &error), qPrintable(error));
    const QVariantMap builds = projects.first().toMap().value(QStringLiteral("builds")).toMap();
    QCOMPARE(builds.keys(), (QStringList{QStringLiteral("linux-x86_64"), QStringLiteral("windows-x86_64")}));
    QCOMPARE(builds.value(QStringLiteral("windows-x86_64")).toMap().value(QStringLiteral("system")).toString(),
             QStringLiteral("windows"));


    // Unknown systems are rejected.
    QByteArray unknown = twoSystemCatalog();
    unknown.replace("linux-x86_64", "macos-x86_64");
    QVERIFY(!ProjectCatalog::parseCatalog(unknown, &projects, &error));
    QVERIFY(error.contains(QStringLiteral("build rule")));
}

void ProjectCatalogTest::acceptsOnlyPortableWindowsBuilds()
{
    QVariantList projects;
    QString error;
    QVERIFY(ProjectCatalog::parseCatalog(windowsRule("zip", "Game/Game.exe"), &projects, &error));
    QVERIFY(ProjectCatalog::parseCatalog(windowsRule("executable", "Game.exe"), &projects, &error));
    // No program name: the installer picks the download's main .exe.
    QVERIFY(ProjectCatalog::parseCatalog(windowsRule("zip", ""), &projects, &error));
    // A tar archive is fine when it names its program (tmc publishes one).
    QVERIFY(ProjectCatalog::parseCatalog(windowsRule("tar.gz", "Game.exe"), &projects, &error));
    QVERIFY(ProjectCatalog::parseCatalog(windowsRule("tar.xz", "Game/Game.exe"), &projects, &error));
    QVERIFY(!ProjectCatalog::parseCatalog(windowsRule("tar.gz", ""), &projects, &error));
    // Not portable, or not a Windows program.
    QVERIFY(!ProjectCatalog::parseCatalog(windowsRule("appimage", "Game.exe"), &projects, &error));
    QVERIFY(!ProjectCatalog::parseCatalog(windowsRule("msi", "Game.exe"), &projects, &error));
    QVERIFY(!ProjectCatalog::parseCatalog(windowsRule("zip", "Game.sh"), &projects, &error));
    QVERIFY(!ProjectCatalog::parseCatalog(windowsRule("zip", "..\\\\Game.exe"), &projects, &error));
}

void ProjectCatalogTest::choosesAssetsForTheRequestedBuild()
{
    ProjectCatalog catalog;
    QVERIFY(catalog.loadFromJson(twoSystemCatalog()));
    const QString linux = QStringLiteral("linux-x86_64");
    const QString windows = QStringLiteral("windows-x86_64");

    QCOMPARE(catalog.availableBuilds(QStringLiteral("both-builds")), (QStringList{linux, windows}));
    QCOMPARE(catalog.availableBuilds(QStringLiteral("windows-only")), QStringList{windows});

    QVERIFY(catalog.isAssetCompatible(QStringLiteral("both-builds"), linux, QStringLiteral("Both-1.0-Linux-X64.tar.gz")));
    QVERIFY(!catalog.isAssetCompatible(QStringLiteral("both-builds"), linux, QStringLiteral("Both-1.0-Windows-X64.zip")));
    QVERIFY(catalog.isAssetCompatible(QStringLiteral("both-builds"), windows, QStringLiteral("Both-1.0-Windows-X64.zip")));
    QVERIFY(!catalog.isAssetCompatible(QStringLiteral("both-builds"), windows, QStringLiteral("Both-1.0-Linux-X64.tar.gz")));
    QVERIFY(!catalog.isAssetCompatible(QStringLiteral("windows-only"), linux, QStringLiteral("WindowsOnly.exe")));

    const QVariantList assets = {
        QVariantMap{{"name", "Both-1.0-Linux-X64.tar.gz"}},
        QVariantMap{{"name", "Both-1.0-Windows-X64.zip"}},
    };
    QCOMPARE(catalog.compatibleAssets(QStringLiteral("both-builds"), assets, windows).size(), 1);
    QCOMPARE(catalog.compatibleAssets(QStringLiteral("both-builds"), assets, windows)
                 .first().toMap().value("name").toString(), QStringLiteral("Both-1.0-Windows-X64.zip"));

    // With no build given, only the running system's build is used: a Linux
    // copy never offers the Windows download, and the reverse.
    const QVariantList current = catalog.compatibleAssets(QStringLiteral("both-builds"), assets);
    if (catalog.currentBuild() == linux) {
        QCOMPARE(current.size(), 1);
        QVERIFY(current.first().toMap().value("name").toString().contains(QStringLiteral("Linux")));
        QVERIFY(catalog.compatibleAssets(QStringLiteral("windows-only"),
                                         {QVariantMap{{"name", "WindowsOnly.exe"}}}).isEmpty());
        // An architecture alone means that architecture on this system.
        QVERIFY(catalog.isAssetCompatible(QStringLiteral("both-builds"), QStringLiteral("linux-x86_64"),
                                          QStringLiteral("Both-1.0-Linux-X64.tar.gz")));
    }

    // Explanations name the build they were checked for.
    QVERIFY(catalog.explainNoCompatibleAsset(QStringLiteral("both-builds"),
                {QVariantMap{{"name", "Both-1.0-Linux-X64.tar.gz"}}}, windows)
                .contains(QStringLiteral("offers Linux only")));
    QVERIFY(catalog.explainNoCompatibleAsset(QStringLiteral("windows-only"), {}, linux)
                .contains(QStringLiteral("64-bit Linux")));
    QCOMPARE(catalog.buildLabel(windows), QStringLiteral("64-bit Windows (x86_64)"));
}


// Real file names from each project's latest release (2026-11-25): every
// Windows rule picks its Windows download, and no Linux rule picks it.
void ProjectCatalogTest::bundledWindowsBuildsMatchTheirReleases()
{
    ProjectCatalog catalog;
    QVERIFY(catalog.isLoaded());
    const QString windows = QStringLiteral("windows-x86_64");
    const QString linux = QStringLiteral("linux-x86_64");
    const QList<QPair<QString, QString>> releases = {
        {"banjo-kazooie-recompiled", "BanjoRecompiled-v1.0.2-Windows.zip"},
        {"pokemon-snap-recompiled", "Snap64Recomp-1.1.8-win64.zip"},
        {"starfox-64-recompiled", "Starfox64Recompiled-v1.0.3-Windows-RelWithDebInfo.zip"},
        {"ghostship-super-mario-64", "Nautilus-Alfa-Win64.zip"},
        {"ship-of-harkinian-ocarina-of-time", "SoH-Dewey-Bravo-Win64.zip"},
        {"twilight-princess-dusklight", "Dusklight-v2.0.3-win32-x86_64.zip"},
        {"shadow-recompiled", "ShadowRecomp-Windows-x64-v1.0.1.zip"},
        {"the-simpsons-game-recompiled", "TheSimpsonsGame-Recompiled-Windows-x64.zip"},
        {"bomberman-64-recompiled", "BM64Recompiled-Windows-RelWithDebInfo.zip"},
        {"space-station-silicon-valley-recompiled", "SSSVRecompiled_v0.2.0_Windows.zip"},
        {"mega-man-x-recompiled", "MegaManXSNESRecomp-windows-2.4.9.zip"},
    };
    for (const auto &[id, asset] : releases) {
        QVERIFY2(catalog.isAssetCompatible(id, windows, asset), qPrintable(id + " " + asset));
        QVERIFY2(!catalog.isAssetCompatible(id, linux, asset), qPrintable(id + " " + asset));
    }
    // Look-alikes in the same releases are left out.
    QVERIFY(!catalog.isAssetCompatible("shadow-recompiled", windows, "ShadowRecomp-Windows-x64-v1.0.1-PDB.zip"));
    QVERIFY(!catalog.isAssetCompatible("the-simpsons-game-recompiled", windows,
                                       "TheSimpsonsGame-Recompiled-Windows-x64-NoAVX2.zip"));
    QVERIFY(!catalog.isAssetCompatible("twilight-princess-dusklight", windows, "Dusklight-v2.0.3-win32-arm64.zip"));
    QVERIFY(!catalog.isAssetCompatible("pokemon-snap-recompiled", windows, "Snap64Recomp-1.1.8-win64.zip.sha256"));
    QVERIFY(!catalog.isAssetCompatible("bomberman-64-recompiled", windows, "BM64Recompiled-PDB-RelWithDebInfo.zip"));
    // Snowboard Kids 2 now publishes its Linux build as a .tar.gz.
    QVERIFY(catalog.isAssetCompatible("snowboard-kids-2-recompiled", linux, "SnowboardKids2Recompiled-Linux-X64.tar.gz"));
    QCOMPARE(catalog.buildRules("snowboard-kids-2-recompiled", linux).value("packageFormat").toString(),
             QStringLiteral("tar.gz"));
    // Windows builds leave the program name to the installer.
    QVERIFY(catalog.buildRules("banjo-kazooie-recompiled", windows).value("executablePath").toString().isEmpty());
    // Quest 64: Recompiled only publishes a Windows zip.
    QCOMPARE(catalog.availableBuilds("quest-64-recompiled"), QStringList{windows});

    // The build tools: a tool, with no games, named by the launchers that
    // compile the game first; never listed as a system.
    const QVariantMap tools = catalog.project("retroporting-toolchain");
    QVERIFY(tools.value("tool").toBool());
    QVERIFY(tools.value("gameTitles").toList().isEmpty());
    QVERIFY(catalog.isAssetCompatible("retroporting-toolchain", windows, "cmake-clang-v1-windows-x64.zip"));
    QVERIFY(catalog.isAssetCompatible("retroporting-toolchain", linux, "cmake-clang-v1-linux-x64.zip"));
    QVERIFY(!catalog.isAssetCompatible("retroporting-toolchain", linux, "cmake-clang-v1-macos-universal.zip"));
    QCOMPARE(catalog.project("kirby-super-star-snes-recomp").value("toolchain").toString(),
             QStringLiteral("retroporting-toolchain"));
    QVERIFY(!catalog.supportedPlatforms().contains(QStringLiteral("Tools")));
    // Their Windows copy, for Windows launchers through Wine on Linux (which
    // look for .exe tools), installed beside the Linux one.
    const QString windowsTools = QStringLiteral("retroporting-toolchain-windows");
    QVERIFY(catalog.project(windowsTools).value("tool").toBool());
    QCOMPARE(catalog.availableBuilds(windowsTools), QStringList{windows});
    QVERIFY(catalog.isAssetCompatible(windowsTools, windows, "cmake-clang-v1-windows-x64.zip"));
}

void ProjectCatalogTest::bundledLaunchersAddedInDecemberMatchTheirReleases()
{
    ProjectCatalog catalog;
    QVERIFY(catalog.isLoaded());
    const QString windows = QStringLiteral("windows-x86_64");
    const QString linux = QStringLiteral("linux-x86_64");
    // Release files as published on 2026-12-13.
    const QList<QPair<QString, QString>> windowsReleases = {
        {"bomberman-64-second-attack-recompiled", "BM64U2Recompiled-v1.0.0-Windows-X64.zip"},
        {"kamo", "KAMO-0.7.0-Windows-x64.zip"},
        {"super-mario-advance-4-recomp", "SuperMarioAdvance4Recomp-usa-windows-x64-v0.0.10.zip"},
        {"emerald-recomp", "EmeraldRecomp-emerald-windows-x64-v0.1.9.zip"},
        {"project-re-visited-re3", "Project_RE_Visited_Resident_Evil_3_v2.3.1_Win64.zip"},
        {"weltall", "Weltall-1.0.5-Windows-x64.zip"},
        {"xenogears-ex-machina", "xenogears-ex-machina-v1.26-windows-x86_64.zip"},
        {"kirbys-dream-course-recomp", "kirbysdreamcourse-recomp-v0.5.0-windows-x64.zip"},
        {"star-fox-assault-recomp", "sfa-recomp-windows-x64.zip"},
    };
    for (const auto &[id, asset] : windowsReleases)
        QVERIFY2(catalog.isAssetCompatible(id, windows, asset), qPrintable(id + " " + asset));
    const QList<QPair<QString, QString>> linuxReleases = {
        {"bomberman-64-second-attack-recompiled", "BM64U2Recompiled-v1.0.0-Linux-X64.AppImage"},
        {"weltall", "Weltall-1.0.5-Linux-x64.zip"},
        {"xenogears-ex-machina", "xenogears-ex-machina-v1.26-linux-x86_64.AppImage"},
        {"kirbys-dream-course-recomp", "kirbysdreamcourse-recomp-v0.5.0-linux-x64.tar.gz"},
        {"star-fox-assault-recomp", "sfa-recomp-linux-x86_64.tar.gz"},
    };
    for (const auto &[id, asset] : linuxReleases)
        QVERIFY2(catalog.isAssetCompatible(id, linux, asset), qPrintable(id + " " + asset));
    // Installers, sources and other builds in the same releases are left out.
    QVERIFY(!catalog.isAssetCompatible("kamo", windows, "KAMO-Setup-0.7.0.exe"));
    QVERIFY(!catalog.isAssetCompatible("xenogears-ex-machina", linux,
                                       "xenogears-ex-machina-v1.26-linux-x86_64-runtime-sources.tar.gz"));
    QVERIFY(!catalog.isAssetCompatible("bomberman-64-second-attack-recompiled", linux,
                                       "BM64U2Recompiled-v1.0.0-Linux-ARM64.AppImage"));
    QCOMPARE(catalog.availableBuilds("emerald-recomp"), QStringList{windows});

    // Each game finds its launchers; Xenogears has two, Bomberman 64 and its
    // sequel keep their own.
    QCOMPARE(catalog.projectsForGame(QStringLiteral("Xenogears"), QStringLiteral("PS1")).size(), 2);
    const QVariantList sequel = catalog.projectsForGame(
        QStringLiteral("Bomberman 64 - The Second Attack! (USA)"), QStringLiteral("N64"));
    QCOMPARE(sequel.size(), 1);
    QCOMPARE(sequel.first().toMap().value(QStringLiteral("id")).toString(),
             QStringLiteral("bomberman-64-second-attack-recompiled"));
    const QVariantList first = catalog.projectsForGame(QStringLiteral("Bomberman 64 (USA)"), QStringLiteral("N64"));
    QCOMPARE(first.size(), 1);
    QCOMPARE(first.first().toMap().value(QStringLiteral("id")).toString(), QStringLiteral("bomberman-64-recompiled"));

    // KAMO's own launch steps come from its repository.
    QCOMPARE(catalog.project(QStringLiteral("kamo")).value(QStringLiteral("launch")).toMap()
                 .value(QStringLiteral("method")).toString(),
             QStringLiteral("recomplauncher"));
    // The Xenogears launchers get every disc, numbered.
    QCOMPARE(catalog.project(QStringLiteral("xenogears-ex-machina")).value(QStringLiteral("launch")).toMap()
                 .value(QStringLiteral("placeFile")).toMap().value(QStringLiteral("file")).toString(),
             QStringLiteral("discs/Disc {n}.{ext}"));
}

void ProjectCatalogTest::parsesCleanupBeforeUninstall()
{
    const auto catalogWithLaunch = [](const QByteArray &cleanup) {
        return QByteArray(R"({"schemaVersion": 1, "projects": [{
            "id": "manager-project", "name": "Manager", "developmentStatus": "playable",
            "platform": "Wii", "gameTitles": ["Managed Game"],
            "repositoryOwner": "ExampleOrg", "repositoryName": "Manager",
            "builds": {"linux-x86_64": {"assetNameRegex": "^Manager$", "packageFormat": "executable",
                                        "executablePath": "Manager"}},
            "launch": {"method": "selectfile", "selectFiles": [{"folder": "userdata", "appName": "Manager",
                "file": "config.json", "format": "jsonkey", "key": "Game", "existingOnly": true}],
                "beforeUninstall": )") + cleanup + "}}]}";
    };
    QVariantList projects;
    QString error;
    QVERIFY2(ProjectCatalog::parseCatalog(catalogWithLaunch(R"({
        "linux": {"folder": "userdata", "appName": "Manager", "file": "Install/Setup.AppImage",
                  "arguments": ["uninstall"], "extractAppImage": true},
        "windows": {"folder": "userdata", "appName": "Manager", "file": "Install/Setup.exe",
                    "arguments": ["--silent-uninstall", "--install-dir", "{programFolder}"]}})"),
                                         &projects, &error), qPrintable(error));
    const QVariantMap launch = projects.first().toMap().value(QStringLiteral("launch")).toMap();
    QVERIFY(launch.value(QStringLiteral("selectFiles")).toList().first().toMap()
                .value(QStringLiteral("existingOnly")).toBool());
    QCOMPARE(launch.value(QStringLiteral("beforeUninstall")).toMap().value(QStringLiteral("windows")).toMap()
                 .value(QStringLiteral("arguments")).toStringList().last(),
             QStringLiteral("{programFolder}"));

    // Another system, the launcher's own folder, a path out of the folder,
    // an argument that isn't a plain word, no arguments, or {programFolder}
    // on Linux: refused.
    const QList<QByteArray> invalid{
        R"({"mac": {"folder": "userdata", "appName": "M", "file": "Setup", "arguments": ["uninstall"]}})",
        R"({"linux": {"folder": "launcher", "file": "Setup", "arguments": ["uninstall"]}})",
        R"({"linux": {"folder": "userdata", "appName": "M", "file": "../Setup", "arguments": ["uninstall"]}})",
        R"({"linux": {"folder": "userdata", "appName": "M", "file": "Setup", "arguments": ["rm -rf"]}})",
        R"({"linux": {"folder": "userdata", "appName": "M", "file": "Setup", "arguments": []}})",
        R"({"linux": {"folder": "userdata", "appName": "M", "file": "Setup", "arguments": ["{programFolder}"]}})"};
    for (const QByteArray &cleanup : invalid)
        QVERIFY2(!ProjectCatalog::parseCatalog(catalogWithLaunch(cleanup), &projects, &error), cleanup.constData());

    // Wheel Wizard: the disc once it has written its settings, and the
    // game it built removed when it is uninstalled.
    ProjectCatalog catalog;
    QVERIFY(catalog.isLoaded());
    const QVariantMap wheelWizard = catalog.project(QStringLiteral("wheel-wizard"));
    QVERIFY(wheelWizard.value(QStringLiteral("launch")).toMap().contains(QStringLiteral("beforeUninstall")));
    QCOMPARE(catalog.projectsForGame(QStringLiteral("Mario Kart Wii (USA)"), QStringLiteral("Wii")).size(), 1);
    QVERIFY(catalog.isAssetCompatible(QStringLiteral("wheel-wizard"), QStringLiteral("linux-x86_64"),
                                      QStringLiteral("WheelWizard_Linux")));
    QVERIFY(!catalog.isAssetCompatible(QStringLiteral("wheel-wizard"), QStringLiteral("linux-x86_64"),
                                       QStringLiteral("WheelWizard_arm64_Linux")));
    QVERIFY(catalog.isAssetCompatible(QStringLiteral("wheel-wizard"), QStringLiteral("windows-x86_64"),
                                      QStringLiteral("WheelWizardWindows.exe")));
}

void ProjectCatalogTest::bundledLaunchersApprovedLaterInDecemberMatchTheirReleases()
{
    ProjectCatalog catalog;
    QVERIFY(catalog.isLoaded());
    const QString windows = QStringLiteral("windows-x86_64");
    const QString linux = QStringLiteral("linux-x86_64");
    // Release files as checked on 2026-12-02 and 2026-12-13.
    const QList<QPair<QString, QString>> windowsReleases = {
        {"desert-strike-snes-recomp", "desertstrike-0.1.7-windows-x64.zip"},
        {"battletoads-in-battlemaniacs-snes-recomp", "battletoads-0.2.0-windows-x64.zip"},
        {"street-fighter-ii-turbo-snes-recomp", "sf2turbo-0.1.6-windows-x64.zip"},
        {"super-castlevania-iv-snes-recomp", "supercastlevania4-0.1.6-windows-x64.zip"},
        {"flashback-snes-recomp", "flashback-0.1.5-windows-x64.zip"},
        {"looney-tunes-b-ball-recomp", "looneytunesbball-0.2.0-windows-x64.zip"},
        {"strike-gunner-stg-recomp", "strikegunnerstg-0.3.0-windows-x64.zip"},
        {"incredible-crash-dummies-recomp", "IncredibleCrashDummies-SNESRecomp-windows-x64-v0.2.0.zip"},
        {"rock-n-roll-racing-pc", "RockAndRollRacingPC-windows.zip"},
        {"lagoon-companion", "Lagoon-Companion-0.6.4-win-x64.zip"},
        {"second-hunt", "SecondHunt-0.5.3-beta-windows-x64.zip"},
        {"ie3-ogre-recomp", "ie3ogre-recomp-0.1.41-windows.zip"},
    };
    for (const auto &[id, asset] : windowsReleases)
        QVERIFY2(catalog.isAssetCompatible(id, windows, asset), qPrintable(id + " " + asset));
    QVERIFY(catalog.isAssetCompatible("tmnt-iv-turtles-in-time-pc", linux,
                                      "TMNT-IV-Turtles-in-Time-PC-v1.0.2-linux-x86_64.tar.gz"));
    // Checked again on 2026-12-16: TMNT IV's portable Windows zip, EBA's
    // one-off Linux build and PokéPark 2's zip.
    QVERIFY(catalog.isAssetCompatible("tmnt-iv-turtles-in-time-pc", windows,
                                      "TMNT-IV-Turtles-in-Time-PC-v1.0.3-windows-x86_64.zip"));
    QVERIFY(!catalog.isAssetCompatible("tmnt-iv-turtles-in-time-pc", windows,
                                       "TMNT-IV-Turtles-in-Time-PC-v1.0.3-windows-x86_64.zip.sha256"));
    // EBA's only Linux build is v1.3.4 (decided 2026-12-19: Windows launcher only).
    QVERIFY(!catalog.isAssetCompatible("eba-recomp", linux, "eba-recomp-linux-v1.3.4-x86_64.tar.gz"));
    QVERIFY(catalog.isAssetCompatible("pokepark-2-wiicompiled", windows, "PokePark2-v0.2.0-beta-Windows.zip"));
    QVERIFY(!catalog.isAssetCompatible("pokepark-2-wiicompiled", windows, "PokePark2.apk"));
    // TMNT IV's Windows installer is never offered.
    QVERIFY(!catalog.isAssetCompatible("tmnt-iv-turtles-in-time-pc", windows,
                                       "TMNT-IV-Turtles-in-Time-PC-Setup-v1.0.2.exe"));
    QVERIFY(!catalog.isAssetCompatible("second-hunt", windows, "SecondHunt-0.5.3-beta.apk"));

    // The launchers that build the game with Windows tools say so.
    for (const QString id : {QStringLiteral("looney-tunes-b-ball-recomp"),
                             QStringLiteral("incredible-crash-dummies-recomp"), QStringLiteral("ie3-ogre-recomp")})
        QVERIFY2(catalog.project(id).value(QStringLiteral("needsWindows")).toBool(), qPrintable(id));
    QVERIFY(!catalog.project("rock-n-roll-racing-pc").value(QStringLiteral("needsWindows")).toBool());
    QVERIFY(!catalog.project("desert-strike-snes-recomp").value(QStringLiteral("needsWindows")).toBool());
    // mpolizel's launchers added 2026-12-23 (zip names from their release scripts).
    for (const auto &[id, asset] : QList<QPair<QString, QString>>{
             {"super-mario-kart-snes-recomp", "supermariokart-0.2.4-windows-x64.zip"},
             {"simpsons-barts-nightmare-snes-recomp", "bartsnightmare-0.1.11-windows-x64.zip"},
             {"dk2-snes-recomp", "donkeykongcountry2-0.2.5-windows-x64.zip"},
             {"dk3-snes-recomp", "donkeykongcountry3-0.2.5-windows-x64.zip"}}) {
        QVERIFY2(catalog.isAssetCompatible(id, windows, asset), qPrintable(id + " " + asset));
        QVERIFY2(catalog.project(id).value(QStringLiteral("buildsOnFirstStart")).toBool(), qPrintable(id));
    }
    QCOMPARE(catalog.projectsForGame(QStringLiteral("Super Mario Kart (USA)"), QStringLiteral("SNES")).size(), 1);
    // GameCube batch 1 (2026-12-24): each matches its release's downloads (from the release lists).
    for (const auto &[id, linuxAsset, windowsAsset] : QList<std::tuple<QString, QString, QString>>{
             {"beach-spikers-recomp", "BeachSpikers-1.0.8-x86_64.AppImage", "BeachSpikers-Windows.zip"},
             {"billy-hatcher-qilinrecomp", "BillyHatcher--QilinRecomp-0.5.2-linux-x86_64.tar.gz",
              "BillyHatcher--QilinRecomp-0.5.2-windows-x64.zip"},
             {"f-zero-glinux", "F-ZERO-GLINUX-0.9.5-glibc2.35-x86_64.AppImage", "F-ZERO-GLINUX-0.9.5-windows-x64.zip"},
             {"fepor-recomp", "fepor-recomp-0.3.5-linux-x64.tar.xz", "fepor-recomp-0.3.5-windows-x64.zip"},
             {"hmmmgc", "HarvestMoonMM-native-v0.5.2-linux-x64.tar.gz", "HarvestMoonMM-native-v0.5.2-windows-x64.zip"},
             {"hwvx-sdl", "hwvx-0.5-linux-x86_64.tar.gz", "hwvx-0.5-windows-x86_64.zip"}}) {
        QVERIFY2(catalog.isAssetCompatible(id, linux, linuxAsset), qPrintable(id + " " + linuxAsset));
        QVERIFY2(catalog.isAssetCompatible(id, windows, windowsAsset), qPrintable(id + " " + windowsAsset));
    }
    // GameCube batch 2 (2026-12-26): each matches its newest release's downloads.
    for (const auto &[id, linuxAsset, windowsAsset] : QList<std::tuple<QString, QString, QString>>{
             {"dw4-pc", "", "DW4_PC-0.3.2-windows-x64.zip"},
             {"geist-recompiled", "", "GeistRecompiled-v2.12.zip"},
             {"kirby-air-ride-recompiled", "", "KirbyAirRideRecompiled-1.3.1-windows-x64.zip"},
             {"toadstool-retour", "ToadstoolReTour-linux-x64.tar.xz", "ToadstoolReTour-windows-x64.zip"},
             {"partyboard-zeranemesis", "PartyBoard-v0.21.1-linux-x86_64.AppImage", "PartyBoard-win-x64.zip"},
             {"mp7-recomp", "MP7Recomp-v0.3.9-Linux-x64.tar.xz", "MP7Recomp-v0.3.9-Windows-x64.zip"}}) {
        if (!linuxAsset.isEmpty())
            QVERIFY2(catalog.isAssetCompatible(id, linux, linuxAsset), qPrintable(id + " " + linuxAsset));
        QVERIFY2(catalog.isAssetCompatible(id, windows, windowsAsset), qPrintable(id + " " + windowsAsset));
    }
    // GameCube batch 3 (2026-12-28).
    for (const auto &[id, linuxAsset, windowsAsset] : QList<std::tuple<QString, QString, QString>>{
             {"twin-snakes-recomp", "TwinSnakesRecomp-v1.2.0-linux-x86_64.AppImage", "TwinSnakesRecomp-v1.2.0-windows-x64.zip"},
             {"nfl-blitz-2003-pc", "NFLBlitz2003-linux-x64.tar.xz", ""},
             {"pn03-winport", "", "PN03_WinPort_v2.5.0_win64.zip"},
             {"caelum", "caelum-v1.1.1-linux-x86_64.tar.xz", "caelum-v1.1.1-windows-x64.zip"},
             {"orre-launcher", "Colosseum-Launcher.AppImage", "Colosseum-Launcher-0.7.1-win-portable.exe"}}) {
        if (!linuxAsset.isEmpty())
            QVERIFY2(catalog.isAssetCompatible(id, linux, linuxAsset), qPrintable(id + " " + linuxAsset));
        if (!windowsAsset.isEmpty())
            QVERIFY2(catalog.isAssetCompatible(id, windows, windowsAsset), qPrintable(id + " " + windowsAsset));
    }
    // GameCube batch 4 (2026-12-29).
    for (const auto &[id, linuxAsset, windowsAsset] : QList<std::tuple<QString, QString, QString>>{
             {"rpbb-static-recomp", "", "RocketPower-Recomp-v0.2.2-Windows-x64.zip"},
             {"ssne-native", "", "SSNE-Native-1.2.7-Windows-x64.zip"},
             {"skies-of-arcadia-legends-recomp", "SkiesOfArcadiaLegends-v0.95.5-beta-x86_64.AppImage", "SkiesOfArcadiaLegends-v0.95.5-beta-windows.zip"},
             {"recompheroes", "SonicHeroes-Linux.tar.gz", "SonicHeroes-PC.zip"},
             {"spongebob-recomp", "", "SpongeBobRecomp-v0.1.8-Windows-x64.zip"},
             {"recompful-joe", "", "RecompfulJoe-1.4.2-windows-x64.zip"},
             {"recompful-joe-2", "", "RecompfulJoe2-1.1.1-windows-x64.zip"}}) {
        if (!linuxAsset.isEmpty())
            QVERIFY2(catalog.isAssetCompatible(id, linux, linuxAsset), qPrintable(id + " " + linuxAsset));
        QVERIFY2(catalog.isAssetCompatible(id, windows, windowsAsset), qPrintable(id + " " + windowsAsset));
    }
    QVERIFY(!catalog.isAssetCompatible("ssne-native", linux, "SSNE-Native-1.2.7-Linux-x86_64.tar.gz"));
    QVERIFY(!catalog.isAssetCompatible("skies-of-arcadia-legends-recomp", windows, "SkiesOfArcadiaLegends-v0.95.5-beta-android.apk"));
    QCOMPARE(catalog.projectsForGame(QStringLiteral("Viewtiful Joe"), QStringLiteral("GameCube")).size(), 1);
    // Wii batch 1 (2026-12-29).
    for (const auto &[id, linuxAsset, windowsAsset] : QList<std::tuple<QString, QString, QString>>{
             {"dragons-lair-trilogy-recomp", "DLTrilogy-v1.1.1-linux-x86_64.tar.gz", "DLTrilogy-v1.1.1-win64.zip"},
             {"geometry-wars-wii-recomp", "", "GeometryWarsGalaxies-v0.5-win64.zip"},
             {"ghost-squad-recomp", "GhostSquad-v0.2-linux-x64.tar.gz", "GhostSquad-v0.2-win64.zip"},
             {"gunslingers-recomp", "Gunslingers-v0.1.0-linux-x64.tar.gz", "Gunslingers-v0.1.0-win64.zip"},
             {"lost-in-shadow-recomp", "LostInShadow-v0.1-linux-x64.tar.gz", "LostInShadow-v0.1-win64.zip"},
             {"otherm-recomp", "OtherMRecompiled-v1.0.7-x86_64.AppImage", "OtherMRecompiled-v1.0.7-windows-x64.zip"}}) {
        if (!linuxAsset.isEmpty())
            QVERIFY2(catalog.isAssetCompatible(id, linux, linuxAsset), qPrintable(id + " " + linuxAsset));
        QVERIFY2(catalog.isAssetCompatible(id, windows, windowsAsset), qPrintable(id + " " + windowsAsset));
    }
    QCOMPARE(catalog.projectsForGame(QStringLiteral("Metroid: Other M"), QStringLiteral("Wii")).size(), 1);
    // NFL Blitz is Linux only (its Windows compile needs Visual Studio Build Tools); Orre Launcher is
    // Pokémon XD's one launcher (the XD PC Port was taken out, user 2026-12-29).
    QVERIFY(!catalog.isAssetCompatible("nfl-blitz-2003-pc", windows, "NFLBlitz2003-windows-x64.zip"));
    // Clash of Ninja Recomp taken out until a launcher plays these games through (user, 2026-12-29).
    QVERIFY(catalog.projectsForGame(QStringLiteral("Naruto: Gekitou Ninja Taisen! 4"), QStringLiteral("GameCube")).isEmpty());
    // The library names it "P.N.03: Product Number" (user's screenshot, 2026-12-28).
    QCOMPARE(catalog.projectsForGame(QStringLiteral("P.N.03: Product Number"), QStringLiteral("GameCube")).size(), 1);
    const QVariantList xd = catalog.projectsForGame(QStringLiteral("Pokémon XD: Gale of Darkness"), QStringLiteral("GameCube"));
    QCOMPARE(xd.size(), 1);
    QCOMPARE(xd.value(0).toMap().value(QStringLiteral("id")).toString(), QStringLiteral("orre-launcher"));
    QVERIFY(!catalog.isAssetCompatible("twin-snakes-recomp", linux, "TwinSnakesRecomp-v1.2.0-linux-x86_64-compat.AppImage"));
    QVERIFY(!catalog.isAssetCompatible("twin-snakes-recomp", windows, "TwinSnakesRecomp-v1.2.0-windows-x64-compat.zip"));
    QVERIFY(!catalog.isAssetCompatible("orre-launcher", windows, "Colosseum-Launcher-Setup-0.7.1.exe"));
    QVERIFY(!catalog.isAssetCompatible("geist-recompiled", windows, "Geist_Enhanced_HD.zip"));
    QVERIFY(!catalog.isAssetCompatible("kirby-air-ride-recompiled", windows, "KarMapEditor-1.3.1-windows-x64.zip"));
    QVERIFY(catalog.project("command-mission-recomp").isEmpty()); // taken out (user, 2026-12-28)
    // Party Board by zeranemesis replaces mariopartyrd's Windows-only one (user, 2026-12-28).
    QCOMPARE(catalog.projectsForGame(QStringLiteral("Mario Party 4 (USA)"), QStringLiteral("GameCube")).size(), 1);
    QVERIFY(!catalog.isAssetCompatible("billy-hatcher-qilinrecomp", linux, "BillyHatcher--QilinRecomp-0.5.2-linux-arm64.tar.gz"));
    QVERIFY(!catalog.isAssetCompatible("hwvx-sdl", linux, "HWVX-0.5-aarch64.AppImage"));
    // Harvest Moon's and Caelum's Linux builds alone have folder links (their compilers' sysroots).
    QCOMPARE(catalog.project("caelum").value(QStringLiteral("builds")).toMap()
                 .value(QStringLiteral("linux-x86_64")).toMap().value(QStringLiteral("folderLinks")).toStringList().size(), 3);
    QCOMPARE(catalog.project("hmmmgc").value(QStringLiteral("builds")).toMap()
                 .value(QStringLiteral("linux-x86_64")).toMap().value(QStringLiteral("folderLinks")).toStringList().size(), 2);
    // Digimon Rumble Arena 2: the Windows launcher only (its Linux one needs Python with Tkinter),
    // set to English the first time.
    QVERIFY(catalog.isAssetCompatible("digimon-ra2-recomp", windows, "DigimonRA2_PC_Windows_x64.zip"));
    QVERIFY(!catalog.isAssetCompatible("digimon-ra2-recomp", linux, "DigimonRA2_PC_Linux_x64.zip"));
    const QVariantMap digimonLanguage = catalog.project("digimon-ra2-recomp").value(QStringLiteral("launch")).toMap()
                                            .value(QStringLiteral("setOnce")).toList().value(0).toMap();
    QCOMPARE(digimonLanguage.value(QStringLiteral("key")).toString(), QStringLiteral("language"));
    QCOMPARE(digimonLanguage.value(QStringLiteral("set")).toString(), QStringLiteral("en"));
    QVERIFY(catalog.project("hwvx-sdl").value(QStringLiteral("launch")).toMap()
                .value(QStringLiteral("otherFileNote")).toString().contains(QStringLiteral("Convert File")));
    // Layton builds once: its data folder (and the file that says it's built) in its own folder.
    QVERIFY(catalog.isAssetCompatible("layton-miracle-mask", linux, "LaytonMiracleMask-v1.2-linux-x64.AppImage"));
    QVERIFY(!catalog.isAssetCompatible("layton-miracle-mask", linux, "LaytonMiracleMask-v1.2-linux-x64.tar.gz"));
    QCOMPARE(catalog.project("layton-miracle-mask").value(QStringLiteral("launch")).toMap()
                 .value(QStringLiteral("dataFolder")).toMap().value(QStringLiteral("variable")).toString(),
             QStringLiteral("RECOMPLAUNCHER_DATA"));
    QCOMPARE(catalog.projectsForGame(QStringLiteral("Donkey Kong Country 2 (USA)"), QStringLiteral("SNES")).size(), 2);

    QCOMPARE(catalog.projectsForGame(QStringLiteral("Metroid Prime Hunters (USA)"), QStringLiteral("DS")).size(), 1);
    QCOMPARE(catalog.projectsForGame(QStringLiteral("Super Castlevania IV (USA)"), QStringLiteral("SNES")).size(), 1);
    QVERIFY(catalog.isAssetCompatible("eba-recomp", windows, "eba-recomp-v1.3.1-windows-x64.zip"));
    QVERIFY(catalog.isAssetCompatible("digimon-super-xros-wars-recomp", windows,
                                      "DigimonSuperXrosWarsRecomp-win64-0.1.1.zip"));
    QVERIFY(catalog.isAssetCompatible("cdos-nintendods-recomp", windows,
                                      "CastlevaniaDawnOfSorrowRecomp-v1.4.0-Windows-x64.zip"));
    // One launcher for three games.
    for (const QString title : {QStringLiteral("Elite Beat Agents (USA)"), QStringLiteral("Osu! Tatakae! Ouendan (Japan)"),
                                QStringLiteral("Osu! Tatakae! Ouendan 2 (Japan)")})
        QCOMPARE(catalog.projectsForGame(title, QStringLiteral("DS")).size(), 1);

    // EarthBound Companion took Phase Distorter's place: still two launchers.
    QCOMPARE(catalog.projectsForGame(QStringLiteral("EarthBound (USA)"), QStringLiteral("SNES")).size(), 2);
    QVERIFY(catalog.project(QStringLiteral("phase-distorter")).isEmpty());
    QVERIFY(catalog.isAssetCompatible("earthbound-companion", linux, "EarthBound-Companion-Linux-x64.tar.gz"));
    QVERIFY(catalog.isAssetCompatible("earthbound-companion", windows, "EarthBound-Companion-Windows-v1.0.37.zip"));
}

void ProjectCatalogTest::acceptsFlatpakBuilds()
{
    const auto catalogWithBuild = [](const QByteArray &build) {
        return QByteArray(R"({"schemaVersion": 1, "projects": [{
            "id": "flatpak-project", "name": "Flatpak Recompiled", "developmentStatus": "playable",
            "platform": "SNES", "gameTitles": ["Flatpak Game"],
            "repositoryOwner": "ExampleOrg", "repositoryName": "FlatpakProject",
            "builds": {"linux-x86_64": )") + build + "}}]}";
    };
    QVariantList projects;
    QString error;
    QVERIFY2(ProjectCatalog::parseCatalog(catalogWithBuild(R"({
        "assetNameRegex": "^Game-x86_64\\.flatpak$", "packageFormat": "flatpak",
        "flatpakAppId": "org.example.GameRecomp"})"), &projects, &error), qPrintable(error));
    const QVariantMap rule = projects.first().toMap().value(QStringLiteral("builds")).toMap()
                                 .value(QStringLiteral("linux-x86_64")).toMap();
    QCOMPARE(rule.value(QStringLiteral("packageFormat")).toString(), QStringLiteral("flatpak"));
    QCOMPARE(rule.value(QStringLiteral("flatpakAppId")).toString(), QStringLiteral("org.example.GameRecomp"));

    // No app ID, a malformed one, a program path beside it, or an app ID on
    // another kind of build: refused.
    const QList<QByteArray> invalid{
        R"({"assetNameRegex": "\\.flatpak$", "packageFormat": "flatpak"})",
        R"({"assetNameRegex": "\\.flatpak$", "packageFormat": "flatpak", "flatpakAppId": "GameRecomp"})",
        R"({"assetNameRegex": "\\.flatpak$", "packageFormat": "flatpak", "flatpakAppId": "org.example.Game;rm"})",
        R"({"assetNameRegex": "\\.flatpak$", "packageFormat": "flatpak", "flatpakAppId": "org.example.Game",
            "executablePath": "Game"})",
        R"({"assetNameRegex": "\\.zip$", "packageFormat": "zip", "executablePath": "Game",
            "flatpakAppId": "org.example.Game"})"};
    for (const QByteArray &build : invalid)
        QVERIFY2(!ProjectCatalog::parseCatalog(catalogWithBuild(build), &projects, &error), build.constData());

    // Go Go Ackman's v1.0.1 files (2026-12-06).
    ProjectCatalog catalog;
    QVERIFY(catalog.isAssetCompatible(QStringLiteral("gogoackman-recompiled"), QStringLiteral("linux-x86_64"),
                                      QStringLiteral("GoGoAckmanRecompiled-1.0.1-Linux-x86_64.flatpak")));
    QVERIFY(!catalog.isAssetCompatible(QStringLiteral("gogoackman-recompiled"), QStringLiteral("linux-x86_64"),
                                       QStringLiteral("GoGoAckmanRecompiled-1.0.1-Windows-x86-64.zip")));
    QVERIFY(catalog.isAssetCompatible(QStringLiteral("gogoackman-recompiled"), QStringLiteral("windows-x86_64"),
                                      QStringLiteral("GoGoAckmanRecompiled-1.0.1-Windows-x86-64.zip")));
    QVERIFY(!catalog.isAssetCompatible(QStringLiteral("gogoackman-recompiled"), QStringLiteral("windows-x86_64"),
                                       QStringLiteral("GoGoAckmanRecompiled-1.0.1-Linux-x86_64.flatpak")));
    // A zip holding the bundle names it as executablePath (Unleashed Recompiled).
    QVERIFY2(ProjectCatalog::parseCatalog(catalogWithBuild(R"({
        "assetNameRegex": "^Game-Flatpak\\.zip$", "packageFormat": "flatpak",
        "flatpakAppId": "org.example.GameRecomp", "executablePath": "org.example.GameRecomp.flatpak"})"),
        &projects, &error), qPrintable(error));
    QVERIFY(catalog.isAssetCompatible(QStringLiteral("unleashed-recompiled"), QStringLiteral("linux-x86_64"),
                                      QStringLiteral("UnleashedRecomp-Flatpak.zip")));
    QVERIFY(catalog.isAssetCompatible(QStringLiteral("unleashed-recompiled"), QStringLiteral("windows-x86_64"),
                                      QStringLiteral("UnleashedRecomp-Windows.zip")));
    QVERIFY(!catalog.isAssetCompatible(QStringLiteral("unleashed-recompiled"), QStringLiteral("linux-x86_64"),
                                       QStringLiteral("UnleashedRecomp-Windows.zip")));
    QCOMPARE(catalog.buildRules(QStringLiteral("unleashed-recompiled"), QStringLiteral("linux-x86_64"))
                 .value(QStringLiteral("executablePath")).toString(),
             QStringLiteral("io.github.hedge_dev.unleashedrecomp.flatpak"));
    QCOMPARE(catalog.buildRules(QStringLiteral("gogoackman-recompiled"), QStringLiteral("linux-x86_64"))
                 .value(QStringLiteral("flatpakAppId")).toString(),
             QStringLiteral("org.snesrecomp.AckmanRecomp"));
}

QTEST_GUILESS_MAIN(ProjectCatalogTest)
#include "ProjectCatalogTest.moc"
