#pragma once

#include <QColor>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QNetworkAccessManager>
#include <QString>

class DatabaseManager;

class ArtworkManager : public QObject
{
    Q_OBJECT

public:
    explicit ArtworkManager(DatabaseManager *database,
                            const QString &artworkDirectory,
                            QObject *parent = nullptr);

    Q_INVOKABLE void downloadArtwork(int gameId, const QString &artworkUrl);

    // A cover's main colour, for the light behind the selected game (mockup
    // Cover-Tinted-Glow, user 2027-01-02): read once from a tiny copy of the
    // image and remembered. An invalid colour when there is no cover or it
    // has no clear colour (nearly all white, grey or black): as "#rrggbb", or
    // empty, and the interface then keeps the theme's accent. path may be a
    // file path or a file: URL.
    Q_INVOKABLE QString coverColor(const QString &path);
    // The colour itself, from any image: the strongest hue family's average,
    // made bright enough to glow. Public for the tests.
    static QColor dominantColor(const QImage &image);

signals:
    void artworkSaved(int gameId, const QString &localPath);
    void artworkFailed(int gameId, const QString &message);

private:
    DatabaseManager *m_database = nullptr;
    QString m_artworkDirectory;
    QNetworkAccessManager m_network;
    QHash<QString, QColor> m_coverColors;
};
