#include <QtTest>

#include "core/ArtworkManager.h"
#include "database/DatabaseManager.h"

#include <QSignalSpy>
#include <QTemporaryDir>

class ArtworkManagerTest : public QObject
{
    Q_OBJECT

private slots:
    // The cover colour: the strongest hue family wins over white and grey,
    // a colourless cover gives no colour, and the result is bright.
    void findsACoversMainColour()
    {
        QImage cover(40, 60, QImage::Format_ARGB32);
        cover.fill(Qt::white);
        for (int y = 12; y < 60; ++y)
            for (int x = 0; x < 40; ++x)
                cover.setPixelColor(x, y, y < 40 ? QColor(170, 30, 30) : QColor(40, 40, 40));
        const QColor red = ArtworkManager::dominantColor(cover);
        QVERIFY(red.isValid());
        QVERIFY(red.hsvHue() < 20 || red.hsvHue() > 340);
        QVERIFY(red.valueF() > 0.85);

        QImage grey(40, 60, QImage::Format_ARGB32);
        grey.fill(QColor(200, 200, 200));
        QVERIFY(!ArtworkManager::dominantColor(grey).isValid());
        QVERIFY(!ArtworkManager::dominantColor(QImage()).isValid());
    }

    void rejectsNonHttpsArtworkUrls()
    {
        QTemporaryDir temporaryDirectory;
        QVERIFY(temporaryDirectory.isValid());

        DatabaseManager database;
        QVERIFY(database.initialize(temporaryDirectory.path() + "/library.sqlite"));
        QVERIFY(database.registerGame(QStringLiteral("Test Game"),
                                      QStringLiteral("N64"),
                                      temporaryDirectory.path() + "/Test.z64"));
        const int gameId = database.games().first().toMap().value("id").toInt();

        ArtworkManager artworkManager(&database,
                                      temporaryDirectory.path() + "/artwork");
        QSignalSpy failedSpy(&artworkManager, &ArtworkManager::artworkFailed);
        QVERIFY(failedSpy.isValid());

        artworkManager.downloadArtwork(gameId, QStringLiteral("http://example.test/cover.jpg"));

        QCOMPARE(failedSpy.count(), 1);
        QVERIFY(failedSpy.first().at(1).toString().contains(QStringLiteral("HTTPS")));
        QVERIFY(database.games().first().toMap().value("artworkPath").toString().isEmpty());
    }

    void rejectsInvalidGameIds()
    {
        QTemporaryDir temporaryDirectory;
        QVERIFY(temporaryDirectory.isValid());

        DatabaseManager database;
        QVERIFY(database.initialize(temporaryDirectory.path() + "/library.sqlite"));
        ArtworkManager artworkManager(&database,
                                      temporaryDirectory.path() + "/artwork");
        QSignalSpy failedSpy(&artworkManager, &ArtworkManager::artworkFailed);
        QVERIFY(failedSpy.isValid());

        artworkManager.downloadArtwork(0, QStringLiteral("https://cdn.example.test/cover.jpg"));

        QCOMPARE(failedSpy.count(), 1);
        QVERIFY(failedSpy.first().at(1).toString().contains(QStringLiteral("valid HTTPS")));
    }
};

QTEST_GUILESS_MAIN(ArtworkManagerTest)
#include "ArtworkManagerTest.moc"
