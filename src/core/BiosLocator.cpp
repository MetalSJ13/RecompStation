#include "BiosLocator.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>

#include <algorithm>

const char *const BiosLocator::kGbaBiosSha1 = "300c20df6731a33952ded8c436f7f186d25d3492";
// SCPH-1001, as psxrecomp names it (generated/SCPH1001_dispatch.c).
const char *const BiosLocator::kPs1BiosSha256 = "71af94d1e47a68c11e8fdb9f8368040601514a42a5a399cda48c7d3bff1e99d3";

namespace {
struct CheckedFile
{
    qint64 size = -1;
    QDateTime modified;
    bool isBios = false;
};

QMutex cacheMutex;
QHash<QString, CheckedFile> checkedFiles;
}

bool BiosLocator::knowsSystem(const QString &system)
{
    return system == QStringLiteral("gba") || system == QStringLiteral("ps1");
}

QString BiosLocator::libraryFolder(const QString &system)
{
    return system == QStringLiteral("ps1") ? QStringLiteral("PS1") : QStringLiteral("GBA");
}

QString BiosLocator::displayName(const QString &system)
{
    return system == QStringLiteral("ps1") ? QStringLiteral("PS1 BIOS") : QStringLiteral("GBA BIOS");
}

namespace {
qint64 biosSize(const QString &system)
{
    return system == QStringLiteral("ps1") ? BiosLocator::kPs1BiosSize
        : system == QStringLiteral("gba") ? BiosLocator::kGbaBiosSize : -1;
}
}

bool BiosLocator::isBios(const QString &system, const QString &path)
{
    const qint64 size = biosSize(system);
    const QFileInfo info(path);
    if (size < 0 || !info.isFile() || info.size() != size)
        return false;
    const QString key = system + QLatin1Char(':') + info.absoluteFilePath();
    {
        QMutexLocker lock(&cacheMutex);
        const auto found = checkedFiles.constFind(key);
        if (found != checkedFiles.constEnd() && found->size == info.size()
            && found->modified == info.lastModified())
            return found->isBios;
    }
    QFile file(info.absoluteFilePath());
    bool isBios = false;
    if (file.open(QIODevice::ReadOnly)) {
        const QByteArray bytes = file.read(size + 1);
        if (bytes.size() == size) {
            isBios = system == QStringLiteral("ps1")
                ? QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex() == kPs1BiosSha256
                : QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex() == kGbaBiosSha1;
        }
    }
    QMutexLocker lock(&cacheMutex);
    checkedFiles.insert(key, CheckedFile{info.size(), info.lastModified(), isBios});
    return isBios;
}

QString BiosLocator::findBios(const QString &system, const QString &folder)
{
    const qint64 size = biosSize(system);
    if (size < 0 || folder.isEmpty() || !QFileInfo(folder).isDir())
        return {};
    QStringList candidates;
    QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        if (it.fileInfo().size() == size)
            candidates.append(it.filePath());
    }
    std::sort(candidates.begin(), candidates.end());
    for (const QString &candidate : std::as_const(candidates)) {
        if (isBios(system, candidate))
            return QFileInfo(candidate).absoluteFilePath();
    }
    return {};
}
