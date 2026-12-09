#include <QtTest>

#include "metadata/LaunchBoxCatalogDatabase.h"
#include "metadata/LaunchBoxCatalogManager.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>

// The LaunchBox card's note: systems the installed catalog has no games for
// (downloaded before RecompStation supported them), and Update catalog
// clearing it once the catalog covers them.
class LaunchBoxCatalogManagerTest : public QObject
{
    Q_OBJECT

private:
    static bool writeFile(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(contents) == contents.size();
    }

    // A catalog at <data>/metadata/launchbox/catalog.sqlite with one game
    // for each LaunchBox platform named.
    static bool writeCatalog(const QString &dataDirectory, const QStringList &platforms, QString *error = nullptr)
    {
        const QString root = QDir(dataDirectory).filePath(QStringLiteral("xml"));
        QDir().mkpath(root);
        QByteArray platformXml("<LaunchBox>");
        QByteArray metadataXml("<LaunchBox>");
        int id = 100;
        for (const QString &platform : platforms) {
            platformXml += "<Platform><Name>" + platform.toUtf8() + "</Name><Alternate>" + platform.toUtf8()
                + "</Alternate></Platform>";
            metadataXml += "<Game><DatabaseID>" + QByteArray::number(++id) + "</DatabaseID><Name>Game "
                + QByteArray::number(id) + "</Name><Platform>" + platform.toUtf8() + "</Platform></Game>";
        }
        platformXml += "</LaunchBox>";
        metadataXml += "</LaunchBox>";
        if (!writeFile(root + "/Platforms.xml", platformXml) || !writeFile(root + "/Files.xml", "<LaunchBox><File><Platform>" + platforms.first().toUtf8()
                + "</Platform><FileName>Game 101</FileName><GameName>Game 101</GameName></File></LaunchBox>")
            || !writeFile(root + "/Metadata.xml", metadataXml))
            return false;
        const QString folder = QDir(dataDirectory).filePath(QStringLiteral("metadata/launchbox"));
        QDir().mkpath(folder);
        const QString path = QDir(folder).filePath(QStringLiteral("catalog.sqlite"));
        QFile::remove(path);
        LaunchBoxCatalogDatabase catalog;
        const bool ok = catalog.open(path)
            && catalog.rebuildFromXmlFiles(root + "/Platforms.xml", root + "/Files.xml", root + "/Metadata.xml");
        if (!ok && error)
            *error = catalog.lastError();
        catalog.close();
        return ok;
    }

private slots:
    void namesSystemsTheCatalogLacksUntilItCoversThem()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        // A catalog from before PS2 was supported: N64 games only.
        QString error;
        QVERIFY2(writeCatalog(directory.path(), {QStringLiteral("Nintendo 64")}, &error), qPrintable(error));

        LaunchBoxCatalogManager manager(directory.path());
        QVERIFY(manager.catalogAvailable());
        QSignalSpy changed(&manager, &LaunchBoxCatalogManager::missingSystemsChanged);
        manager.setIndexedPlatforms({QStringLiteral("N64"), QStringLiteral("PS2")});
        QCOMPARE(manager.missingSystems(), QStringList{QStringLiteral("PS2")});
        QCOMPARE(changed.count(), 1);

        // Update catalog rebuilds it, then reads again which systems it
        // covers: the note goes.
        QVERIFY2(writeCatalog(directory.path(), {QStringLiteral("Nintendo 64"), QStringLiteral("Sony Playstation 2")}, &error),
                 qPrintable(error));
        manager.refreshMissingSystems();
        QVERIFY(manager.missingSystems().isEmpty());
        QCOMPARE(changed.count(), 2);
    }

    void saysNothingWithoutACatalog()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        LaunchBoxCatalogManager manager(directory.path());
        manager.setIndexedPlatforms({QStringLiteral("N64"), QStringLiteral("PS2")});
        QVERIFY(manager.missingSystems().isEmpty());
    }
};

QTEST_GUILESS_MAIN(LaunchBoxCatalogManagerTest)
#include "LaunchBoxCatalogManagerTest.moc"
