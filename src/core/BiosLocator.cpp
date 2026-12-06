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

bool BiosLocator::isGbaBios(const QString &path)
{
    const QFileInfo info(path);
    if (!info.isFile() || info.size() != kGbaBiosSize)
        return false;
    const QString key = info.absoluteFilePath();
    {
        QMutexLocker lock(&cacheMutex);
        const auto found = checkedFiles.constFind(key);
        if (found != checkedFiles.constEnd() && found->size == info.size()
            && found->modified == info.lastModified())
            return found->isBios;
    }
    QFile file(key);
    bool isBios = false;
    if (file.open(QIODevice::ReadOnly)) {
        const QByteArray bytes = file.read(kGbaBiosSize + 1);
        isBios = bytes.size() == kGbaBiosSize
            && QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex() == kGbaBiosSha1;
    }
    QMutexLocker lock(&cacheMutex);
    checkedFiles.insert(key, CheckedFile{info.size(), info.lastModified(), isBios});
    return isBios;
}

QString BiosLocator::findGbaBios(const QString &folder)
{
    if (folder.isEmpty() || !QFileInfo(folder).isDir())
        return {};
    QStringList candidates;
    QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        if (it.fileInfo().size() == kGbaBiosSize)
            candidates.append(it.filePath());
    }
    std::sort(candidates.begin(), candidates.end());
    for (const QString &candidate : std::as_const(candidates)) {
        if (isGbaBios(candidate))
            return QFileInfo(candidate).absoluteFilePath();
    }
    return {};
}
