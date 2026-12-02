#include <QtTest>

#include "core/ScreenshotManager.h"
#include "metadata/TheGamesDbClient.h"
#include "metadata/MetadataManager.h"
#include "metadata/MetadataPlatformMapping.h"

#include <QDateTime>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>

class MetadataProviderTest : public QObject
{
    Q_OBJECT

private slots:
    void reportsMissingApiKeyWithoutMakingARequest()
    {
        TheGamesDbClient client(QStringLiteral(""));
        QVERIFY(!client.isConfigured());

        QSignalSpy failureSpy(&client, &MetadataProvider::requestFailed);
        QVERIFY(failureSpy.isValid());

        client.searchGames(QStringLiteral("Super Mario 64"));

        QCOMPARE(failureSpy.count(), 1);
        const QList<QVariant> arguments = failureSpy.takeFirst();
        QCOMPARE(arguments.at(0).toInt(), 1);
        QVERIFY(arguments.at(1).toString().contains(
            QStringLiteral("Settings > Metadata")));
    }

    void readsRemainingAllowance()
    {
        QCOMPARE(TheGamesDbClient::remainingAllowance(
                     R"({"code":200,"remaining_monthly_allowance":1842,"extra_allowance":10})"), 1852);
        QCOMPARE(TheGamesDbClient::remainingAllowance(R"({"code":200})"), -1);
        QCOMPARE(TheGamesDbClient::remainingAllowance("not json"), -1);
    }

    void setApiKeyConfiguresTheClient()
    {
        TheGamesDbClient client{QString()};
        QVERIFY(!client.isConfigured());
        client.setApiKey(QStringLiteral("  key0123456789abcdef  "));
        QVERIFY(client.isConfigured());
        client.setApiKey(QString());
        QVERIFY(!client.isConfigured());
    }

    void rejectsEmptySearchTerm()
    {
        TheGamesDbClient client(QStringLiteral("test-key"));
        QSignalSpy failureSpy(&client, &MetadataProvider::requestFailed);
        QVERIFY(failureSpy.isValid());

        client.searchGames(QStringLiteral("   "));

        QCOMPARE(failureSpy.count(), 1);
        QVERIFY(failureSpy.takeFirst().at(1).toString().contains(
            QStringLiteral("game title")));
    }

    void parsesGameSearchResponse()
    {
        const QByteArray json = R"({
            "code": 200,
            "status": "Success",
            "include": {
                "boxart": {
                    "base_url": {"original": "https://cdn.example.test/original/"},
                    "data": {"4": [{"side": "front", "filename": "banjo-front.jpg", "resolution": "1000x1500"}]}
                }
            },
            "data": {
                "count": 1,
                "games": { "4": {
                    "id": 4,
                    "game_title": "Star Fox 64",
                    "release_date": "1997-06-30",
                    "platform": 3,
                    "overview": "A space combat game.",
                    "rating": "E - Everyone",
                    "developers": [6037],
                    "publishers": [3],
                    "genres": [1, 8]
                }}
            }
        })";

        QList<GameMetadata> results;
        QString error;
        QVERIFY2(TheGamesDbClient::parseSearchResponse(json, &results, &error),
                 qPrintable(error));

        QCOMPARE(results.size(), 1);
        const GameMetadata game = results.first();
        QCOMPARE(game.provider, QStringLiteral("thegamesdb"));
        QCOMPARE(game.providerGameId, 4);
        QCOMPARE(game.title, QStringLiteral("Star Fox 64"));
        QCOMPARE(game.releaseDate, QDate(1997, 6, 30));
        QCOMPARE(game.platformId, 3);
        QCOMPARE(game.overview, QStringLiteral("A space combat game."));
        QCOMPARE(game.artworkUrl,
                 QStringLiteral("https://cdn.example.test/original/banjo-front.jpg"));
        QCOMPARE(game.artworkPixelCount, 1500000);
        QCOMPARE(game.developerIds, QList<int>{6037});
        QCOMPARE(game.publisherIds, QList<int>{3});
        QCOMPARE(game.genreIds, (QList<int>{1, 8}));
    }

    void fallsBackToAvailableArtworkWhenFrontCoverIsMissing()
    {
        const QByteArray json = R"({
            "include": {
                "boxart": {
                    "base_url": {"thumb": "https://cdn.example.test/thumb/"},
                    "data": {"10": [{"side": "back", "filename": "game-back.jpg"}]}
                }
            },
            "data": {
                "games": [{"id": 10, "game_title": "Metroid Prime 3"}]
            }
        })";

        QList<GameMetadata> results;
        QString error;
        QVERIFY2(TheGamesDbClient::parseSearchResponse(json, &results, &error),
                 qPrintable(error));
        QCOMPARE(results.size(), 1);
        QCOMPARE(results.first().artworkUrl,
                 QStringLiteral("https://cdn.example.test/thumb/game-back.jpg"));
        QCOMPARE(results.first().artworkPixelCount, 0);
    }

    void acceptsArrayGamePayloadsToo()
    {
        const QByteArray json = R"({"data":{"games":[{"id":9,"game_title":"Example"}]}})";
        QList<GameMetadata> results;
        QString error;
        QVERIFY2(TheGamesDbClient::parseSearchResponse(json, &results, &error), qPrintable(error));
        QCOMPARE(results.size(), 1);
        QCOMPARE(results.first().providerGameId, 9);
    }

    void rejectsMalformedOrUnexpectedResponses()
    {
        QList<GameMetadata> results;
        QString error;

        QVERIFY(!TheGamesDbClient::parseSearchResponse(
            QByteArray("{invalid"), &results, &error));
        QVERIFY(!error.isEmpty());

        QVERIFY(!TheGamesDbClient::parseSearchResponse(
            QByteArray(R"({"data":{}})"), &results, &error));
        QVERIFY(error.contains(QStringLiteral("data.games")));
    }

    void parsesTheGamesDbPlatformCatalog()
    {
        const QByteArray json = R"json({
            "code": 200,
            "status": "Success",
            "data": {
                "count": 4,
                "platforms": {
                    "3": {"id": 3, "name": "Nintendo 64", "alias": "nintendo-64"},
                    "7": {"id": 7, "name": "Sony Playstation", "alias": "sony-playstation"},
                    "10": {"id": 10, "name": "Nintendo GameCube", "alias": "nintendo-gamecube"},
                    "11": {"id": 11, "name": "Nintendo Wii", "alias": "nintendo-wii"},
                    "14": {"id": 14, "name": "Microsoft Xbox", "alias": "microsoft-xbox"},
                    "15": {"id": 15, "name": "Microsoft Xbox 360", "alias": "microsoft-xbox-360"},
                    "4": {"id": 4, "name": "Nintendo Game Boy", "alias": "nintendo-gameboy"},
                    "41": {"id": 41, "name": "Nintendo Game Boy Color", "alias": "nintendo-gameboy-color"},
                    "5": {"id": 5, "name": "Nintendo Game Boy Advance", "alias": "nintendo-gameboy-advance"},
                    "6": {"id": 6, "name": "Super Nintendo (SNES)", "alias": "super-nintendo-snes"},
                    "8": {"id": 8, "name": "Sony Playstation 2", "alias": "sony-playstation-2"},
                    "38": {"id": 38, "name": "Nintendo Wii U", "alias": "nintendo-wii-u"},
                    "20": {"id": 20, "name": "Nintendo DS", "alias": "nintendo-ds"},
                    "4912": {"id": 4912, "name": "Nintendo 3DS", "alias": "nintendo-3ds"}
                }
            }
        })json";

        QList<TheGamesDbPlatform> platforms;
        QString error;
        QVERIFY2(MetadataPlatformMapping::parsePlatformCatalog(json, &platforms, &error),
                 qPrintable(error));
        QCOMPARE(platforms.size(), 14);
        QCOMPARE(MetadataPlatformMapping::platformIdForInternalName(
                     QStringLiteral("N64"), platforms), 3);
        QCOMPARE(MetadataPlatformMapping::platformIdForInternalName(
                     QStringLiteral("PS1"), platforms), 7);
        QCOMPARE(MetadataPlatformMapping::platformIdForInternalName(
                     QStringLiteral("GameCube"), platforms), 10);
        QCOMPARE(MetadataPlatformMapping::platformIdForInternalName(
                     QStringLiteral("Wii"), platforms), 11);
        QCOMPARE(MetadataPlatformMapping::platformIdForInternalName(
                     QStringLiteral("Xbox"), platforms), 14);
        QCOMPARE(MetadataPlatformMapping::platformIdForInternalName(
                     QStringLiteral("Xbox 360"), platforms), 15);
        // Similar names must not match each other (PS1/PS2, GB/GBC/GBA, Wii/Wii U).
        QCOMPARE(MetadataPlatformMapping::platformIdForInternalName(
                     QStringLiteral("GB"), platforms), 4);
        QCOMPARE(MetadataPlatformMapping::platformIdForInternalName(
                     QStringLiteral("GBC"), platforms), 41);
        QCOMPARE(MetadataPlatformMapping::platformIdForInternalName(
                     QStringLiteral("GBA"), platforms), 5);
        QCOMPARE(MetadataPlatformMapping::platformIdForInternalName(
                     QStringLiteral("SNES"), platforms), 6);
        QCOMPARE(MetadataPlatformMapping::platformIdForInternalName(
                     QStringLiteral("PS2"), platforms), 8);
        QCOMPARE(MetadataPlatformMapping::platformIdForInternalName(
                     QStringLiteral("Wii U"), platforms), 38);
        // DS and 3DS must not match each other.
        QCOMPARE(MetadataPlatformMapping::platformIdForInternalName(
                     QStringLiteral("DS"), platforms), 20);
        QCOMPARE(MetadataPlatformMapping::platformIdForInternalName(
                     QStringLiteral("3DS"), platforms), 4912);
    }

    void rejectsInvalidPlatformCatalog()
    {
        QList<TheGamesDbPlatform> platforms;
        QString error;
        QVERIFY(!MetadataPlatformMapping::parsePlatformCatalog(
            QByteArray(R"({"data":{}})"), &platforms, &error));
        QVERIFY(error.contains(QStringLiteral("data.platforms")));
    }

    void disabledProviderDoesNotStartSearchRequests()
    {
        TheGamesDbClient client(QStringLiteral("test-key"));
        MetadataManager manager(&client, nullptr, false);

        QVERIFY(!manager.isProviderEnabled());
        QVERIFY(!manager.isConfigured());
        QVERIFY(!manager.platformsLoading());

        QSignalSpy failedSpy(&manager, &MetadataManager::searchFailed);
        QVERIFY(failedSpy.isValid());

        manager.searchGames(QStringLiteral("Super Mario 64"));

        QCOMPARE(failedSpy.count(), 1);
        QVERIFY(failedSpy.takeFirst().at(0).toString().contains(
            QStringLiteral("disabled")));
        QVERIFY(!manager.isSearching());
    }

    void managerExposesProviderConfigurationAndErrors()
    {
        TheGamesDbClient client(QStringLiteral(""));
        MetadataManager manager(&client);

        QVERIFY(!manager.isConfigured());
        QVERIFY(!manager.isSearching());

        QSignalSpy failedSpy(&manager, &MetadataManager::searchFailed);
        QVERIFY(failedSpy.isValid());

        manager.searchGames(QStringLiteral("Super Mario 64"));

        QCOMPARE(failedSpy.count(), 1);
        QVERIFY(!manager.isSearching());
        QVERIFY(manager.errorString().contains(
            QStringLiteral("Settings > Metadata")));
        QVERIFY(manager.results().isEmpty());
    }

    void usesARecentSavedPlatformListWithoutARequest()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/platforms.json");
        TheGamesDbClient client(QStringLiteral("key"));
        client.setPlatformCachePath(path);
        QVERIFY(!client.loadCachedPlatforms());  // Nothing saved yet.

        QFile cache(path);
        QVERIFY(cache.open(QIODevice::WriteOnly));
        cache.write(R"json({"data": {"platforms": {
            "3": {"id": 3, "name": "Nintendo 64", "alias": "nintendo-64"}}}})json");
        cache.close();

        int loadedCount = 0;
        qsizetype platformCount = 0;
        connect(&client, &MetadataProvider::platformsLoaded, this,
                [&](const QList<TheGamesDbPlatform> &platforms) {
            ++loadedCount;
            platformCount = platforms.size();
        });
        QVERIFY(client.loadCachedPlatforms());
        QCOMPARE(loadedCount, 1);
        QCOMPARE(platformCount, qsizetype(1));

        // An old copy is fetched again instead.
        QVERIFY(cache.open(QIODevice::ReadWrite));
        QVERIFY(cache.setFileTime(
            QDateTime::currentDateTime().addDays(-TheGamesDbClient::PlatformCacheDays - 1),
            QFileDevice::FileModificationTime));
        cache.close();
        QVERIFY(!client.loadCachedPlatforms());
    }

    void managerStartsReadyFromTheSavedPlatformList()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path() + QStringLiteral("/platforms.json");
        QFile cache(path);
        QVERIFY(cache.open(QIODevice::WriteOnly));
        cache.write(R"json({"data": {"platforms": {
            "3": {"id": 3, "name": "Nintendo 64", "alias": "nintendo-64"}}}})json");
        cache.close();

        TheGamesDbClient client(QStringLiteral("key"));
        client.setPlatformCachePath(path);
        MetadataManager manager(&client, nullptr, true);
        QCOMPARE(manager.connectionState(), QStringLiteral("ready"));
        QVERIFY(!manager.platformsLoading());
        QCOMPARE(manager.metadataPlatformId(QStringLiteral("N64")), 3);
    }

    void readsScreenshotsForSeveralGamesAndTheNextPage()
    {
        const QByteArray json = R"json({
            "code": 200,
            "data": {
                "count": 3,
                "base_url": {"original": "https://cdn.thegamesdb.net/images/original/"},
                "images": {
                    "101": [
                        {"id": 1, "type": "screenshot", "filename": "screenshots/101-1.jpg"},
                        {"id": 2, "type": "fanart", "filename": "fanart/101-1.jpg"}
                    ],
                    "202": [
                        {"id": 3, "type": "screenshot", "filename": "screenshots/202-1.jpg"},
                        {"id": 4, "type": "screenshot", "filename": "screenshots/202-2.jpg"}
                    ]
                }
            },
            "pages": {
                "previous": null,
                "current": "https://api.thegamesdb.net/v1/Games/Images?games_id=101,202&page=1",
                "next": "https://api.thegamesdb.net/v1/Games/Images?games_id=101,202&page=2"
            },
            "remaining_monthly_allowance": 900
        })json";

        QHash<int, QStringList> screenshots;
        int nextPage = -1;
        QString error;
        QVERIFY2(ScreenshotManager::parseImagesResponse(json, &screenshots, &nextPage, &error),
                 qPrintable(error));
        QCOMPARE(nextPage, 2);
        QCOMPARE(screenshots.value(101),
                 QStringList{QStringLiteral("https://cdn.thegamesdb.net/images/original/screenshots/101-1.jpg")});
        QCOMPARE(screenshots.value(202).size(), 2);
        QVERIFY(!screenshots.contains(303));

        const QByteArray lastPage = R"json({"data": {"images": {}}, "pages": {"next": null}})json";
        QVERIFY(ScreenshotManager::parseImagesResponse(lastPage, &screenshots, &nextPage));
        QCOMPARE(nextPage, 0);
        QVERIFY(!ScreenshotManager::parseImagesResponse("not json", &screenshots, &nextPage));
    }
};

QTEST_GUILESS_MAIN(MetadataProviderTest)
#include "MetadataProviderTest.moc"
