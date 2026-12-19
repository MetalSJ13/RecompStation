#include "DiscSets.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTextStream>

#include <algorithm>

namespace DiscSets {

DiscTag parseDiscTag(const QString &name)
{
    // In brackets anywhere: "(Disc 2)", "(Disc 2 of 3)", "[Disk 1]", "(CD2)".
    static const QRegularExpression bracketed(
        QStringLiteral(R"(\s*[\(\[]\s*(?:disc|disk|cd)\s*([0-9]{1,2})(?:\s*(?:of|/)\s*([0-9]{1,2}))?\s*[\)\]])"),
        QRegularExpression::CaseInsensitiveOption);
    // At the end without brackets: "Game - Disc 1", "Game Disc 1", "Game CD1".
    static const QRegularExpression trailing(
        QStringLiteral(R"((?:\s*-\s*|\s+)(?:disc|disk|cd)\s*([0-9]{1,2})(?:\s*(?:of|/)\s*([0-9]{1,2}))?\s*$)"),
        QRegularExpression::CaseInsensitiveOption);

    DiscTag tag;
    QRegularExpressionMatch match = bracketed.match(name);
    if (!match.hasMatch())
        match = trailing.match(name);
    if (!match.hasMatch())
        return tag;
    const int number = match.captured(1).toInt();
    if (number < 1)
        return tag;
    QString title = name;
    title.remove(match.capturedStart(0), match.capturedLength(0));
    title = title.simplified();
    if (title.isEmpty())
        return tag;
    tag.found = true;
    tag.number = number;
    tag.total = match.captured(2).toInt();
    tag.title = title;
    return tag;
}

QList<Game> group(const QStringList &paths)
{
    QStringList sorted = paths;
    std::sort(sorted.begin(), sorted.end(), [](const QString &a, const QString &b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });

    QList<Game> games;
    QHash<QString, int> setIndex;  // lower-case title -> index in games
    for (const QString &path : std::as_const(sorted)) {
        const QFileInfo info(path);
        const DiscTag tag = parseDiscTag(info.completeBaseName().trimmed());
        if (!tag.found) {
            Game single;
            single.title = info.completeBaseName().trimmed();
            single.path = path;
            games.append(single);
            continue;
        }
        const QString key = tag.title.toLower();
        auto existing = setIndex.constFind(key);
        if (existing == setIndex.constEnd()) {
            Game set;
            set.title = tag.title;
            set.total = tag.total;
            set.discs.append({tag.number, path});
            setIndex.insert(key, games.size());
            games.append(set);
            continue;
        }
        Game &set = games[existing.value()];
        set.total = qMax(set.total, tag.total);
        const bool taken = std::any_of(set.discs.cbegin(), set.discs.cend(),
                                       [&](const Disc &disc) { return disc.number == tag.number; });
        if (!taken)
            set.discs.append({tag.number, path});
    }

    for (Game &game : games) {
        if (game.discs.isEmpty())
            continue;
        std::sort(game.discs.begin(), game.discs.end(),
                  [](const Disc &a, const Disc &b) { return a.number < b.number; });
        game.path = game.discs.first().path;
    }
    return games;
}

QStringList playlistEntries(const QString &playlistPath)
{
    QFile file(playlistPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    const QDir folder = QFileInfo(playlistPath).absoluteDir();
    QStringList entries;
    QTextStream stream(&file);
    int lines = 0;
    while (!stream.atEnd() && ++lines <= 64) {
        const QString line = stream.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        const QString path = QDir::cleanPath(folder.absoluteFilePath(QDir::fromNativeSeparators(line)));
        if (QFileInfo(path).isFile() && !entries.contains(path))
            entries.append(path);
    }
    return entries;
}

Game playlistGame(const QString &playlistPath, const QStringList &entries)
{
    Game game;
    game.title = QFileInfo(playlistPath).completeBaseName().trimmed();
    const DiscTag tag = parseDiscTag(game.title);
    if (tag.found)
        game.title = tag.title;
    for (int i = 0; i < entries.size(); ++i)
        game.discs.append({i + 1, entries.at(i)});
    game.total = entries.size();
    if (!game.discs.isEmpty())
        game.path = game.discs.first().path;
    return game;
}

QString toJson(const Game &game)
{
    if (game.discs.isEmpty())
        return {};
    QJsonArray discs;
    for (const Disc &disc : game.discs)
        discs.append(QJsonObject{{QStringLiteral("number"), disc.number},
                                 {QStringLiteral("path"), disc.path}});
    return QString::fromUtf8(QJsonDocument(QJsonObject{
        {QStringLiteral("total"), qMax(game.total, game.discs.last().number)},
        {QStringLiteral("discs"), discs}}).toJson(QJsonDocument::Compact));
}

QStringList cueTrackFiles(const QString &cuePath)
{
    QStringList tracks;
    QFile cue(cuePath);
    if (cue.size() > 64 * 1024 || !cue.open(QIODevice::ReadOnly))
        return tracks;
    static const QRegularExpression fileLine(QStringLiteral(R"re(^\s*FILE\s+"([^"]+)")re"),
                                             QRegularExpression::CaseInsensitiveOption);
    for (const QByteArray &line : cue.readAll().split('\n')) {
        const QRegularExpressionMatch match = fileLine.match(QString::fromUtf8(line));
        const QString name = match.hasMatch() ? match.captured(1) : QString();
        if (!name.isEmpty() && !name.contains(QLatin1Char('/')) && !name.contains(QLatin1Char('\\'))
            && name != QStringLiteral("..") && !tracks.contains(name))
            tracks.append(name);
    }
    return tracks;
}

QStringList missingParts(const QString &imagePath, bool cueSiblings)
{
    const QFileInfo image(imagePath);
    const QString extension = image.suffix().toLower();
    QStringList missing;
    if (extension == QStringLiteral("cue")) {
        for (const QString &track : cueTrackFiles(image.absoluteFilePath())) {
            if (!QFileInfo::exists(image.dir().filePath(track)))
                missing.append(track);
        }
    } else if (cueSiblings && (extension == QStringLiteral("bin") || extension == QStringLiteral("img"))) {
        missing.append(QStringLiteral(".cue"));
    }
    return missing;
}

} // namespace DiscSets
