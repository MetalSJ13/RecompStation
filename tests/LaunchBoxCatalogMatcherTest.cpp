#include <QtTest>

#include "metadata/LaunchBoxCatalogMatcher.h"

class LaunchBoxCatalogMatcherTest : public QObject
{
    Q_OBJECT

private:
    static LaunchBoxGameRecord game(int id, const QString &name,
                                    const QString &platform)
    {
        LaunchBoxGameRecord record;
        record.databaseId = id;
        record.name = name;
        record.platform = platform;
        return record;
    }

private slots:
    void ignores3dsDumpListMarkers()
    {
        // A decrypted 3DS dump named after its release list.
        QCOMPARE(LaunchBoxCatalogMatcher::normalizedTitle(QStringLiteral(
                     "0487 - Legend of Zelda, The - A Link Between Worlds (Europe) (En,Fr,De,Es,It) Decrypted.3ds")),
                 LaunchBoxCatalogMatcher::normalizedTitle(QStringLiteral("The Legend of Zelda: A Link Between Worlds")));
        QCOMPARE(LaunchBoxCatalogMatcher::normalizedTitle(QStringLiteral("Kid Icarus - Uprising (USA) (Decrypted).cci")),
                 LaunchBoxCatalogMatcher::normalizedTitle(QStringLiteral("Kid Icarus: Uprising")));
        QCOMPARE(LaunchBoxCatalogMatcher::normalizedTitle(QStringLiteral("Mario Kart 7 (Europe).zcci")),
                 LaunchBoxCatalogMatcher::normalizedTitle(QStringLiteral("Mario Kart 7")));
        // A number that is the game's own name stays.
        QVERIFY(LaunchBoxCatalogMatcher::normalizedTitle(QStringLiteral("1080 Snowboarding"))
                .startsWith(QStringLiteral("1080")));
        QCOMPARE(LaunchBoxCatalogMatcher::normalizedTitle(QStringLiteral("1942 - Joint Strike")),
                 QStringLiteral("1942 joint strike"));
        QCOMPARE(LaunchBoxCatalogMatcher::normalizedTitle(QStringLiteral("007 - GoldenEye (USA)")),
                 QStringLiteral("007 goldeneye"));
        QCOMPARE(LaunchBoxCatalogMatcher::normalizedTitle(QStringLiteral("1234 - Pilotwings Resort (USA) Decrypted.cia")),
                 LaunchBoxCatalogMatcher::normalizedTitle(QStringLiteral("Pilotwings Resort")));
    }

    void ignoresMultiRegionTagsInTitles()
    {
        QCOMPARE(LaunchBoxCatalogMatcher::normalizedTitle(QStringLiteral("Super Metroid (Japan, USA) (En,Ja)")),
                 LaunchBoxCatalogMatcher::normalizedTitle(QStringLiteral("Super Metroid")));
        QCOMPARE(LaunchBoxCatalogMatcher::normalizedTitle(QStringLiteral("Pikmin (USA, Europe)")),
                 LaunchBoxCatalogMatcher::normalizedTitle(QStringLiteral("Pikmin")));
    }

    void mapsOnlyExplicitCanonicalPlatforms()
    {
        QCOMPARE(LaunchBoxCatalogMatcher::canonicalPlatformForInternalName("N64"),
                 QStringLiteral("Nintendo 64"));
        QCOMPARE(LaunchBoxCatalogMatcher::canonicalPlatformForInternalName("PS1"),
                 QStringLiteral("Sony Playstation"));
        QCOMPARE(LaunchBoxCatalogMatcher::canonicalPlatformForInternalName("GameCube"),
                 QStringLiteral("Nintendo GameCube"));
        QCOMPARE(LaunchBoxCatalogMatcher::canonicalPlatformForInternalName("Wii"),
                 QStringLiteral("Nintendo Wii"));
        QCOMPARE(LaunchBoxCatalogMatcher::canonicalPlatformForInternalName("Xbox"),
                 QStringLiteral("Microsoft Xbox"));
        QCOMPARE(LaunchBoxCatalogMatcher::canonicalPlatformForInternalName("Xbox 360"),
                 QStringLiteral("Microsoft Xbox 360"));
        QCOMPARE(LaunchBoxCatalogMatcher::canonicalPlatformForInternalName("GB"),
                 QStringLiteral("Nintendo Game Boy"));
        QCOMPARE(LaunchBoxCatalogMatcher::canonicalPlatformForInternalName("GBC"),
                 QStringLiteral("Nintendo Game Boy Color"));
        QCOMPARE(LaunchBoxCatalogMatcher::canonicalPlatformForInternalName("GBA"),
                 QStringLiteral("Nintendo Game Boy Advance"));
        QCOMPARE(LaunchBoxCatalogMatcher::canonicalPlatformForInternalName("DS"),
                 QStringLiteral("Nintendo DS"));
        QCOMPARE(LaunchBoxCatalogMatcher::canonicalPlatformForInternalName("3DS"),
                 QStringLiteral("Nintendo 3DS"));
        QCOMPARE(LaunchBoxCatalogMatcher::canonicalPlatformForInternalName("SNES"),
                 QStringLiteral("Super Nintendo Entertainment System"));
        QCOMPARE(LaunchBoxCatalogMatcher::canonicalPlatformForInternalName("PS2"),
                 QStringLiteral("Sony Playstation 2"));
        QCOMPARE(LaunchBoxCatalogMatcher::canonicalPlatformForInternalName("Wii U"),
                 QStringLiteral("Nintendo Wii U"));
        QVERIFY(LaunchBoxCatalogMatcher::canonicalPlatformForInternalName("Nintendo 64").isEmpty());
        QVERIFY(LaunchBoxCatalogMatcher::canonicalPlatformForInternalName("64DD").isEmpty());
    }

    void matchesFilenameAssociationBeforeTitleFallback()
    {
        const QList<LaunchBoxFileAssociation> associations = {
            {QStringLiteral("Nintendo 64"),
             QStringLiteral("Banjo-Kazooie (USA) (Rev A)"),
             QStringLiteral("Banjo-Kazooie (USA) (Rev A)")}
        };
        const QList<LaunchBoxGameRecord> games = {
            game(162, "Banjo-Kazooie (USA) (Rev A)", "Nintendo 64"),
            game(163, "Banjo-Kazooie", "Nintendo 64")
        };

        const auto result = LaunchBoxCatalogMatcher::matchByFileAssociation(
            "N64", "Banjo-Kazooie (USA) (Rev A).z64",
            associations, games);
        QVERIFY(result.isMatch());
        QCOMPARE(result.index, 0);
        QCOMPARE(games.at(result.index).databaseId, 162);
    }

    void fileAssociationRequiresMatchingRegionAndRevisionTokens()
    {
        const QList<LaunchBoxFileAssociation> associations = {
            {"Nintendo 64", "Game (USA) (Rev A)", "Game (USA) (Rev A)"}
        };
        const QList<LaunchBoxGameRecord> games = {
            game(1, "Game", "Nintendo 64")
        };
        const auto wrongRegion = LaunchBoxCatalogMatcher::matchByFileAssociation(
            "N64", "Game (Europe) (Rev A).z64", associations, games);
        QCOMPARE(wrongRegion.status, LaunchBoxMatchResult::Status::NoMatch);
        const auto wrongRevision = LaunchBoxCatalogMatcher::matchByFileAssociation(
            "N64", "Game (USA) (Rev B).z64", associations, games);
        QCOMPARE(wrongRevision.status, LaunchBoxMatchResult::Status::NoMatch);
    }

    void resolvesRevisionedFileAssociationToUniqueCanonicalMetadataTitle()
    {
        const QList<LaunchBoxFileAssociation> associations = {
            {"Nintendo 64", "Banjo-Kazooie (USA) (Rev A)",
             "Banjo-Kazooie (USA) (Rev A)"}
        };
        const QList<LaunchBoxGameRecord> games = {
            game(162, "Banjo-Kazooie", "Nintendo 64")
        };
        const auto result = LaunchBoxCatalogMatcher::matchByFileAssociation(
            "N64", "Banjo-Kazooie (USA) (Rev A).z64",
            associations, games);
        QVERIFY(result.isMatch());
        QCOMPARE(games.at(result.index).databaseId, 162);
    }

    void leavesRevisionFallbackAmbiguousWhenMultipleRecordsExist()
    {
        const QList<LaunchBoxFileAssociation> associations = {
            {"Nintendo 64", "Game (USA) (Rev A)", "Game (Rev A)"}
        };
        const QList<LaunchBoxGameRecord> games = {
            game(1, "Game", "Nintendo 64"),
            game(2, "Game (Rev B)", "Nintendo 64")
        };
        const auto result = LaunchBoxCatalogMatcher::matchByFileAssociation(
            "N64", "Game (USA) (Rev A).z64", associations, games);
        QCOMPARE(result.status, LaunchBoxMatchResult::Status::Ambiguous);
    }

    void preservesRevisionDistinctionsDuringFallback()
    {
        const QList<LaunchBoxGameRecord> games = {
            game(1, "Game Title", "Nintendo 64"),
            game(2, "Game Title (Rev 1)", "Nintendo 64")
        };
        const auto result = LaunchBoxCatalogMatcher::matchByTitle(
            "N64", "Game Title (Rev 1) (USA).z64", games);
        QVERIFY(result.isMatch());
        QCOMPARE(result.index, 1);
    }

    void matchesTitlesSpacedDifferently()
    {
        // The dump says "Super Bomber Man 5"; LaunchBox, "Super Bomberman 5".
        const QList<LaunchBoxGameRecord> games = {
            game(1, "Super Bomberman 4", "Super Nintendo Entertainment System"),
            game(2, "Super Bomberman 5", "Super Nintendo Entertainment System")
        };
        const auto result = LaunchBoxCatalogMatcher::matchByTitle(
            "SNES", "Super Bomber Man 5 (Japan).sfc", games);
        QVERIFY(result.isMatch());
        QCOMPARE(result.index, 1);
    }

    void requiresExactPlatformAndTitleForFallback()
    {
        const QList<LaunchBoxGameRecord> games = {
            game(1, "Super Mario 64", "Nintendo 64"),
            game(2, "Super Mario 64", "Nintendo DS"),
            game(3, "Super Mario 64 DS", "Nintendo 64")
        };
        const auto result = LaunchBoxCatalogMatcher::matchByTitle(
            "N64", "Super Mario 64", games);
        QVERIFY(result.isMatch());
        QCOMPARE(result.index, 0);
    }

    void rejectsAmbiguousFilenameAssociations()
    {
        const QList<LaunchBoxFileAssociation> associations = {
            {"Nintendo 64", "Game (USA)", "Game A"},
            {"Nintendo 64", "Game (USA)", "Game B"}
        };
        const QList<LaunchBoxGameRecord> games = {
            game(1, "Game A", "Nintendo 64"),
            game(2, "Game B", "Nintendo 64")
        };
        const auto result = LaunchBoxCatalogMatcher::matchByFileAssociation(
            "N64", "Game (USA).z64", associations, games);
        QCOMPARE(result.status, LaunchBoxMatchResult::Status::Ambiguous);
        QVERIFY(!result.isMatch());
    }

    void rejectsDuplicateMetadataMatches()
    {
        const QList<LaunchBoxFileAssociation> associations = {
            {"Nintendo 64", "Game (USA)", "Game"}
        };
        const QList<LaunchBoxGameRecord> games = {
            game(1, "Game", "Nintendo 64"),
            game(2, "Game", "Nintendo 64")
        };
        const auto result = LaunchBoxCatalogMatcher::matchByFileAssociation(
            "N64", "Game (USA).z64", associations, games);
        QCOMPARE(result.status, LaunchBoxMatchResult::Status::Ambiguous);
    }

    void doesNotUseCrossPlatformOrAmbiguousAliases()
    {
        const QList<LaunchBoxFileAssociation> associations = {
            {"Nintendo 64DD", "Game (USA)", "Game"},
            {"Nintendo DS", "Game (USA)", "Game"}
        };
        const QList<LaunchBoxGameRecord> games = {
            game(1, "Game", "Nintendo 64DD")
        };
        const auto result = LaunchBoxCatalogMatcher::matchByFileAssociation(
            "N64", "Game (USA).z64", associations, games);
        QCOMPARE(result.status, LaunchBoxMatchResult::Status::NoMatch);
    }

    void rejectsUnsupportedPlatforms()
    {
        const auto result = LaunchBoxCatalogMatcher::matchByTitle(
            "64DD", "Game", {});
        QCOMPARE(result.status, LaunchBoxMatchResult::Status::UnsupportedPlatform);
    }

    void exactFilenameNormalizationPreservesRegionLanguageAndRevision()
    {
        const QString usaRevA = LaunchBoxCatalogMatcher::normalizedFileName(
            "Banjo-Kazooie (USA) (Rev A).z64");
        QCOMPARE(usaRevA, LaunchBoxCatalogMatcher::normalizedFileName(
                             "BANJO KAZOOIE USA REV A"));
        QVERIFY(usaRevA != LaunchBoxCatalogMatcher::normalizedFileName(
                              "Banjo-Kazooie (Europe) (Rev A).z64"));
        QVERIFY(usaRevA != LaunchBoxCatalogMatcher::normalizedFileName(
                              "Banjo-Kazooie (USA) (Rev B).z64"));
    }

    void stripsRegionsAndLanguageTagsButPreservesRevisionTags()
    {
        QCOMPARE(LaunchBoxCatalogMatcher::normalizedTitle("Banjo-Kazooie (USA).z64"),
                 LaunchBoxCatalogMatcher::normalizedTitle("Banjo Kazooie"));
        QCOMPARE(LaunchBoxCatalogMatcher::normalizedTitle("Mario Kart Wii (USA) (En,Fr,Es).rvz"),
                 LaunchBoxCatalogMatcher::normalizedTitle("Mario Kart Wii"));
        QVERIFY(LaunchBoxCatalogMatcher::normalizedTitle("Game (Rev A)")
                != LaunchBoxCatalogMatcher::normalizedTitle("Game"));
    }

    void titleFallbackCanResolveUniqueCanonicalTitleWhenRevisionIsMissing()
    {
        const QList<LaunchBoxGameRecord> games = {
            game(1, "Banjo-Kazooie", "Nintendo 64")
        };
        const auto result = LaunchBoxCatalogMatcher::matchByTitle(
            "N64", "Banjo-Kazooie (USA) (Rev A)", games);
        QVERIFY(result.isMatch());
        QCOMPARE(games.at(result.index).databaseId, 1);
    }

    void titleFallbackPrefersExactRevisionWhenBothExist()
    {
        const QList<LaunchBoxGameRecord> games = {
            game(1, "Game", "Nintendo 64"),
            game(2, "Game (Rev 1)", "Nintendo 64")
        };
        const auto result = LaunchBoxCatalogMatcher::matchByTitle(
            "N64", "Game (Rev 1) (USA)", games);
        QVERIFY(result.isMatch());
        QCOMPARE(games.at(result.index).databaseId, 2);
    }

    void titleFallbackKeepsRevisionInsensitiveDuplicatesAmbiguous()
    {
        const QList<LaunchBoxGameRecord> games = {
            game(1, "Game", "Nintendo 64"),
            game(2, "Game (Rev 2)", "Nintendo 64")
        };
        const auto result = LaunchBoxCatalogMatcher::matchByTitle(
            "N64", "Game (Rev 1) (USA)", games);
        QCOMPARE(result.status, LaunchBoxMatchResult::Status::Ambiguous);
    }

    // A revision tag on the dump ("(Rev 1)") with two LaunchBox entries of
    // the game: the one people use is picked, as without the tag.
    void revisionTaggedDumpPicksTheEntryThatClearlyStandsOut()
    {
        LaunchBoxGameRecord main = game(2363, "Pokémon Ruby Version", "Nintendo Game Boy Advance");
        main.communityRatingCount = QStringLiteral("263");
        main.releaseType = QStringLiteral("Released");
        LaunchBoxGameRecord stub = game(470184, "Pokémon: Ruby Version", "Nintendo Game Boy Advance");
        stub.communityRatingCount = QStringLiteral("9");
        stub.releaseType = QStringLiteral("Released");
        const auto result = LaunchBoxCatalogMatcher::matchByTitle(
            "GBA", "Pokemon - Ruby Version (Europe) (Rev 1)", {stub, main});
        QVERIFY(result.isMatch());
        QCOMPARE(result.index, 1);
    }

    void sameNameDuplicatePicksTheEntryThatClearlyStandsOut()
    {
        LaunchBoxGameRecord main = game(1, "Super Mario World", "Super Nintendo Entertainment System");
        main.communityRatingCount = QStringLiteral("412");
        LaunchBoxGameRecord stub = game(2, "Super Mario World", "Super Nintendo Entertainment System");
        stub.communityRatingCount = QStringLiteral("3");
        auto result = LaunchBoxCatalogMatcher::matchByTitle(
            "SNES", "Super Mario World (USA)", {stub, main});
        QVERIFY(result.isMatch());
        QCOMPARE(result.index, 1);

        // Released beats an unreleased entry, whatever the ratings.
        stub.releaseType = QStringLiteral("Released");
        main.releaseType = QStringLiteral("Unreleased");
        result = LaunchBoxCatalogMatcher::matchByTitle(
            "SNES", "Super Mario World (USA)", {stub, main});
        QVERIFY(result.isMatch());
        QCOMPARE(result.index, 0);

        // Close in ratings: still ambiguous.
        LaunchBoxGameRecord other = game(3, "Super Mario World", "Super Nintendo Entertainment System");
        other.communityRatingCount = QStringLiteral("200");
        main.releaseType.clear();
        result = LaunchBoxCatalogMatcher::matchByTitle(
            "SNES", "Super Mario World (USA)", {main, other});
        QCOMPARE(result.status, LaunchBoxMatchResult::Status::Ambiguous);
    }

    void dropsABrandInFrontOfTheTitle()
    {
        QCOMPARE(LaunchBoxCatalogMatcher::withoutBrandPrefix(
                     QStringLiteral("Nickelodeon The SpongeBob SquarePants Movie (USA) (Rev 1)")),
                 QStringLiteral("The SpongeBob SquarePants Movie (USA) (Rev 1)"));
        QCOMPARE(LaunchBoxCatalogMatcher::withoutBrandPrefix(QStringLiteral("Disney's Tarzan (USA)")),
                 QStringLiteral("Tarzan (USA)"));
        QCOMPARE(LaunchBoxCatalogMatcher::withoutBrandPrefix(
                     QStringLiteral("Disney-Pixar Finding Nemo")),
                 QStringLiteral("Finding Nemo"));
        QVERIFY(LaunchBoxCatalogMatcher::withoutBrandPrefix(QStringLiteral("Pikmin")).isEmpty());
        QVERIFY(LaunchBoxCatalogMatcher::withoutBrandPrefix(QStringLiteral("Disney")).isEmpty());
        QCOMPARE(LaunchBoxCatalogMatcher::looseTitleKey(QStringLiteral(
                     "The SpongeBob SquarePants Movie (USA) (Rev 1)")),
                 LaunchBoxCatalogMatcher::looseTitleKey(QStringLiteral("The SpongeBob SquarePants Movie")));
    }
};

QTEST_GUILESS_MAIN(LaunchBoxCatalogMatcherTest)
#include "LaunchBoxCatalogMatcherTest.moc"
