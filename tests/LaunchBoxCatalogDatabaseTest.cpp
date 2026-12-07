#include <QtTest>
#include <QFileInfo>

#include "metadata/LaunchBoxCatalogDatabase.h"
#include "metadata/LaunchBoxCatalogMatcher.h"

#include <QFile>
#include <QTemporaryDir>
#include <atomic>

class LaunchBoxCatalogDatabaseTest : public QObject
{
    Q_OBJECT

private:
    static bool writeFile(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return false;
        return file.write(contents) == contents.size();
    }

    static bool writeCatalog(const QString &root, bool malformedMetadata = false)
    {
        const QByteArray platforms = R"xml(
            <LaunchBox>
                <Platform><Name>Nintendo 64</Name><Alternate>N64</Alternate></Platform>
                <Platform><Name>Sony Playstation</Name><Alternate>PS1</Alternate></Platform>
            </LaunchBox>
        )xml";
        const QByteArray files = R"xml(
            <LaunchBox>
                <File><Platform>Nintendo 64</Platform>
                    <FileName>Banjo-Kazooie (USA) (Rev A)</FileName>
                    <GameName>Banjo-Kazooie (USA) (Rev A)</GameName></File>
                <File><Platform>Nintendo 64</Platform>
                    <FileName>Banjo-Kazooie (USA) (Rev A)</FileName>
                    <GameName>Banjo-Kazooie (USA) (Rev A)</GameName></File>
            </LaunchBox>
        )xml";
        const QByteArray metadata = malformedMetadata
            ? QByteArray("<LaunchBox><Game><DatabaseID>broken</LaunchBox>")
            : QByteArray(R"xml(
                <LaunchBox>
                    <Game><DatabaseID>162</DatabaseID><Name>Banjo-Kazooie</Name>
                        <Platform>Nintendo 64</Platform><ReleaseYear>1998</ReleaseYear>
                        <Overview>Bear and bird adventure.</Overview><Developer>Rare</Developer>
                        <Publisher>Nintendo</Publisher></Game>
                    <Game><DatabaseID>163</DatabaseID><Name>Banjo-Kazooie</Name>
                        <Platform>Nintendo 64</Platform><ReleaseType>ROM Hack</ReleaseType></Game>
                    <GameImage><DatabaseID>162</DatabaseID>
                        <FileName>banjo-front-na.jpg</FileName>
                        <Type>Box - Front</Type><Region>North America</Region>
                        <CRC32>2977056290</CRC32></GameImage>
                    <GameImage><DatabaseID>162</DatabaseID>
                        <FileName>banjo-gameplay.png</FileName>
                        <Type>Screenshot - Gameplay</Type><Region>World</Region></GameImage>
                    <GameImage><DatabaseID>163</DatabaseID>
                        <FileName>romhack-cover.jpg</FileName>
                        <Type>Box - Front</Type><Region>Europe</Region></GameImage>
                    <Game><DatabaseID>164</DatabaseID><Name>Banjo-Kazooie</Name>
                        <Platform>Nintendo DS</Platform></Game>
                    <Game><DatabaseID>165</DatabaseID><Name>Banjo-Kazooie (Rev B)</Name>
                        <Platform>Nintendo 64</Platform></Game>
                </LaunchBox>
            )xml");
        return writeFile(root + "/Platforms.xml", platforms)
            && writeFile(root + "/Files.xml", files)
            && writeFile(root + "/Metadata.xml", metadata);
    }

private slots:
    // Looking a game up before the catalog is downloaded must not create an
    // empty catalog that then counts as downloaded.
    void readingNeverCreatesTheCatalog()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + "/metadata/launchbox/catalog.sqlite";
        LaunchBoxCatalogDatabase reader;
        QVERIFY(!reader.openForReading(path));
        QVERIFY(!QFileInfo::exists(path));

        {
            LaunchBoxCatalogDatabase writer;
            QVERIFY(writer.open(path));
        }
        QVERIFY(reader.openForReading(path));
        QVERIFY(reader.isOpen());
    }
    void buildsIndexedCatalogAndSupportsIndexedLookups()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QVERIFY(writeCatalog(directory.path()));

        // Verify the exact fixture file independently before exercising the
        // catalog's SQL insertion path.
        QList<LaunchBoxGameImageRecord> parsedImages;
        QString imageParseError;
        QVERIFY2(LaunchBoxXmlParser::parseGameImagesFile(
                     directory.path() + "/Metadata.xml",
                     [&](const LaunchBoxGameImageRecord &image) {
                         parsedImages.append(image);
                         return true;
                     }, &imageParseError), qPrintable(imageParseError));
        QCOMPARE(parsedImages.size(), 3);
        QCOMPARE(parsedImages.at(0).databaseId, 162);
        QCOMPARE(parsedImages.at(0).fileName, QStringLiteral("banjo-front-na.jpg"));
        QCOMPARE(parsedImages.at(0).type, QStringLiteral("Box - Front"));
        QCOMPARE(parsedImages.at(1).databaseId, 162);
        QCOMPARE(parsedImages.at(1).fileName, QStringLiteral("banjo-gameplay.png"));
        QCOMPARE(parsedImages.at(1).type, QStringLiteral("Screenshot - Gameplay"));
        QCOMPARE(parsedImages.at(2).databaseId, 163);
        QCOMPARE(parsedImages.at(2).fileName, QStringLiteral("romhack-cover.jpg"));
        QCOMPARE(parsedImages.at(2).type, QStringLiteral("Box - Front"));
        QVERIFY(!parsedImages.at(1).crc32.isNull());
        QVERIFY(parsedImages.at(1).crc32.isEmpty());
        QVERIFY(!parsedImages.at(2).crc32.isNull());
        QVERIFY(parsedImages.at(2).crc32.isEmpty());

        LaunchBoxCatalogDatabase catalog;
        QVERIFY2(catalog.open(directory.path() + "/launchbox.sqlite"),
                 qPrintable(catalog.lastError()));
        QVERIFY2(catalog.rebuildFromXmlFiles(
                     directory.path() + "/Platforms.xml",
                     directory.path() + "/Files.xml",
                     directory.path() + "/Metadata.xml"),
                 qPrintable(catalog.lastError()));

        QCOMPARE(catalog.platformCount(), 2);
        QCOMPARE(catalog.fileAssociationCount(), 1);
        QCOMPARE(catalog.gameCount(), 4);
        QCOMPARE(catalog.gameImageCount(), 3);
        QVERIFY(!catalog.indexedAt().isEmpty());

        const auto associations = catalog.findFileAssociations(
            "N64", "Banjo-Kazooie (USA) (Rev A).z64");
        QCOMPARE(associations.size(), 1);
        QCOMPARE(associations.first().gameName,
                 QStringLiteral("Banjo-Kazooie (USA) (Rev A)"));
        QVERIFY(catalog.findFileAssociations(
            "N64", "Banjo-Kazooie (Europe) (Rev A).z64").isEmpty());
        QVERIFY(catalog.findFileAssociations(
            "N64", "Banjo-Kazooie (USA) (Rev B).z64").isEmpty());

        const auto matches = catalog.findGamesByTitle("N64", "Banjo-Kazooie");
        QCOMPARE(matches.size(), 2);
        QCOMPARE(matches.at(0).databaseId, 162);
        QCOMPARE(matches.at(0).releaseYear, 1998);
        QCOMPARE(matches.at(0).developer, QStringLiteral("Rare"));
        QCOMPARE(matches.at(1).databaseId, 163);

        const auto revisionInsensitive = catalog.findGamesByRevisionInsensitiveTitle(
            "N64", "Banjo-Kazooie (USA) (Rev A)");
        QCOMPARE(revisionInsensitive.size(), 3);
        QCOMPARE(revisionInsensitive.at(0).databaseId, 162);
        QCOMPARE(revisionInsensitive.at(1).databaseId, 163);
        QCOMPARE(revisionInsensitive.at(2).databaseId, 165);

        const auto images = catalog.imagesByDatabaseId(162);
        QCOMPARE(images.size(), 2);
        QCOMPARE(images.at(0).databaseId, 162);
        QCOMPARE(images.at(0).fileName, QStringLiteral("banjo-front-na.jpg"));
        QCOMPARE(images.at(0).type, QStringLiteral("Box - Front"));
        QCOMPARE(images.at(0).region, QStringLiteral("North America"));
        QCOMPARE(images.at(0).crc32, QStringLiteral("2977056290"));
        QCOMPARE(images.at(1).fileName, QStringLiteral("banjo-gameplay.png"));
        QVERIFY(catalog.imagesByDatabaseId(999).isEmpty());

        LaunchBoxGameRecord byId;
        QVERIFY(catalog.gameByDatabaseId(164, &byId));
        QCOMPARE(byId.platform, QStringLiteral("Nintendo DS"));
        QVERIFY(!catalog.gameByDatabaseId(999, &byId));
        QVERIFY(catalog.findGamesByTitle("PS1", "Banjo-Kazooie").isEmpty());
        QVERIFY(catalog.findGamesByTitle("64DD", "Banjo-Kazooie").isEmpty());
    }

    void platformFilterKeepsOnlySupportedPlatforms()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString root = directory.path();
        QVERIFY(writeFile(root + "/Platforms.xml", R"xml(
            <LaunchBox>
                <Platform><Name>Nintendo 64</Name></Platform>
                <Platform><Name>Sega Saturn</Name></Platform>
            </LaunchBox>)xml"));
        QVERIFY(writeFile(root + "/Files.xml", R"xml(
            <LaunchBox>
                <File><Platform>Nintendo 64</Platform><FileName>Banjo-Kazooie (USA)</FileName>
                    <GameName>Banjo-Kazooie</GameName></File>
                <File><Platform>Sega Saturn</Platform><FileName>Nights (USA)</FileName>
                    <GameName>Nights into Dreams</GameName></File>
            </LaunchBox>)xml"));
        QVERIFY(writeFile(root + "/Metadata.xml", R"xml(
            <LaunchBox>
                <Game><DatabaseID>162</DatabaseID><Name>Banjo-Kazooie</Name>
                    <Platform>Nintendo 64</Platform></Game>
                <Game><DatabaseID>900</DatabaseID><Name>Nights into Dreams</Name>
                    <Platform>Sega Saturn</Platform></Game>
                <GameImage><DatabaseID>162</DatabaseID><FileName>banjo.jpg</FileName>
                    <Type>Box - Front</Type></GameImage>
                <GameImage><DatabaseID>900</DatabaseID><FileName>nights.jpg</FileName>
                    <Type>Box - Front</Type></GameImage>
            </LaunchBox>)xml"));

        LaunchBoxCatalogDatabase catalog;
        QVERIFY(catalog.open(root + "/catalog.sqlite"));
        catalog.setPlatformFilter({QStringLiteral("Nintendo 64")});
        QVERIFY2(catalog.rebuildFromXmlFiles(root + "/Platforms.xml", root + "/Files.xml",
                                             root + "/Metadata.xml"),
                 qPrintable(catalog.lastError()));
        QCOMPARE(catalog.platformCount(), 2);
        QCOMPARE(catalog.fileAssociationCount(), 1);
        QCOMPARE(catalog.gameCount(), 1);
        QCOMPARE(catalog.gameImageCount(), 1);
        LaunchBoxGameRecord game;
        QVERIFY(catalog.gameByDatabaseId(162, &game));
        QVERIFY(!catalog.gameByDatabaseId(900, &game));
        // The platform list keeps both; only Nintendo 64 has games.
        QCOMPARE(catalog.platformsWithGames(), QStringList{QStringLiteral("Nintendo 64")});
    }

    // Games LaunchBox knows by another name, or with the words in another
    // order (user's Windows test, 2026-12-07).
    void findsGamesByAlternateNamesAndLooseTitles()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString root = directory.path();
        QVERIFY(writeFile(root + "/Platforms.xml", R"xml(
            <LaunchBox>
                <Platform><Name>Nintendo 64</Name></Platform>
                <Platform><Name>Super Nintendo Entertainment System</Name></Platform>
                <Platform><Name>Nintendo DS</Name></Platform>
            </LaunchBox>)xml"));
        QVERIFY(writeFile(root + "/Files.xml", R"xml(
            <LaunchBox>
                <File><Platform>Nintendo 64</Platform><FileName>GoldenEye 007 (USA)</FileName>
                    <GameName>GoldenEye 007</GameName></File>
            </LaunchBox>)xml"));
        QVERIFY(writeFile(root + "/Metadata.xml", R"xml(
            <LaunchBox>
                <Game><DatabaseID>10</DatabaseID><Name>GoldenEye 007</Name>
                    <Platform>Nintendo 64</Platform></Game>
                <Game><DatabaseID>20</DatabaseID><Name>Final Fantasy VI</Name>
                    <Platform>Super Nintendo Entertainment System</Platform></Game>
                <Game><DatabaseID>21</DatabaseID><Name>Final Fantasy III</Name>
                    <Platform>Nintendo DS</Platform></Game>
                <Game><DatabaseID>30</DatabaseID><Name>Mario vs. Donkey Kong: Mini-Land Mayhem!</Name>
                    <Platform>Nintendo DS</Platform></Game>
                <GameAlternateName><DatabaseID>20</DatabaseID>
                    <AlternateName>Final Fantasy III</AlternateName><Region>North America</Region></GameAlternateName>
            </LaunchBox>)xml"));

        LaunchBoxCatalogDatabase catalog;
        QVERIFY(catalog.open(root + "/catalog.sqlite"));
        QVERIFY2(catalog.rebuildFromXmlFiles(root + "/Platforms.xml", root + "/Files.xml",
                                             root + "/Metadata.xml"),
                 qPrintable(catalog.lastError()));

        // On SNES, "Final Fantasy III" is Final Fantasy VI; the DS game of that
        // name is another system's, so it isn't found there.
        const QList<LaunchBoxGameRecord> ff3 =
            catalog.findGamesByAlternateTitle(QStringLiteral("SNES"), QStringLiteral("Final Fantasy III (USA)"));
        QCOMPARE(ff3.size(), 1);
        QCOMPARE(ff3.first().databaseId, 20);

        const QList<LaunchBoxGameRecord> goldenEye =
            catalog.findGamesByLooseTitle(QStringLiteral("N64"), QStringLiteral("007 - GoldenEye (USA).n64"));
        QCOMPARE(goldenEye.size(), 1);
        QCOMPARE(goldenEye.first().databaseId, 10);

        const QList<LaunchBoxGameRecord> mayhem = catalog.findGamesByLooseTitle(
            QStringLiteral("DS"),
            QStringLiteral("Mario vs. Donkey Kong - Mini-Land Mayhem! (USA) (En,Fr,Es) (Rev 1) (NDSi Enhanced)"));
        QCOMPARE(mayhem.size(), 1);
        QCOMPARE(mayhem.first().databaseId, 30);
    }

    void failedRebuildPreservesPreviouslyIndexedCatalog()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QVERIFY(writeCatalog(directory.path()));

        LaunchBoxCatalogDatabase catalog;
        QVERIFY(catalog.open(directory.path() + "/launchbox.sqlite"));
        QVERIFY(catalog.rebuildFromXmlFiles(
            directory.path() + "/Platforms.xml",
            directory.path() + "/Files.xml",
            directory.path() + "/Metadata.xml"));
        const QString originalIndexedAt = catalog.indexedAt();
        QCOMPARE(catalog.gameCount(), 4);

        QVERIFY(writeCatalog(directory.path(), true));
        QVERIFY(!catalog.rebuildFromXmlFiles(
            directory.path() + "/Platforms.xml",
            directory.path() + "/Files.xml",
            directory.path() + "/Metadata.xml"));
        QVERIFY(!catalog.lastError().isEmpty());
        QCOMPARE(catalog.gameCount(), 4);
        QCOMPARE(catalog.gameImageCount(), 3);
        QCOMPARE(catalog.indexedAt(), originalIndexedAt);
        QCOMPARE(catalog.findGamesByTitle("N64", "Banjo-Kazooie").size(), 2);
    }

    void cancellationRollsBackTheCatalogTransaction()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QVERIFY(writeCatalog(directory.path()));

        LaunchBoxCatalogDatabase catalog;
        QVERIFY(catalog.open(directory.path() + "/launchbox.sqlite"));
        QVERIFY(catalog.rebuildFromXmlFiles(
            directory.path() + "/Platforms.xml",
            directory.path() + "/Files.xml",
            directory.path() + "/Metadata.xml"));
        const QString originalIndexedAt = catalog.indexedAt();

        std::atomic_bool cancelled{true};
        QVERIFY(!catalog.rebuildFromXmlFiles(
            directory.path() + "/Platforms.xml",
            directory.path() + "/Files.xml",
            directory.path() + "/Metadata.xml", &cancelled));
        QVERIFY(catalog.lastError().contains(QStringLiteral("cancelled")));
        QCOMPARE(catalog.gameCount(), 4);
        QCOMPARE(catalog.gameImageCount(), 3);
        QCOMPARE(catalog.indexedAt(), originalIndexedAt);
    }

    void rejectsMissingSourceWithoutDestroyingCatalog()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QVERIFY(writeCatalog(directory.path()));

        LaunchBoxCatalogDatabase catalog;
        QVERIFY(catalog.open(directory.path() + "/launchbox.sqlite"));
        QVERIFY(catalog.rebuildFromXmlFiles(
            directory.path() + "/Platforms.xml",
            directory.path() + "/Files.xml",
            directory.path() + "/Metadata.xml"));
        QVERIFY(!catalog.rebuildFromXmlFiles(
            directory.path() + "/Platforms.xml",
            directory.path() + "/missing.xml",
            directory.path() + "/Metadata.xml"));
        QCOMPARE(catalog.gameCount(), 4);
    }

    void requiresOpenDatabaseAndValidOutput()
    {
        LaunchBoxCatalogDatabase catalog;
        QVERIFY(!catalog.rebuildFromXmlFiles({}, {}, {}));
        QVERIFY(!catalog.gameByDatabaseId(1, nullptr));
    }
};

QTEST_GUILESS_MAIN(LaunchBoxCatalogDatabaseTest)
#include "LaunchBoxCatalogDatabaseTest.moc"
