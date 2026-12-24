#include "files.h"

#include <QFile>

#include <algorithm>

#include <fcntl.h>
#include <unistd.h>

QByteArray Files::read(const QString &path, qsizetype limit)
{
    // Not QFile: this is called hundreds of times per second.
    const int file = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_CLOEXEC);
    if (file < 0) {
        return {};
    }
    QByteArray result;
    char buffer[8192];
    ssize_t size = 0;
    while ((limit < 0 || result.size() < limit) && (size = ::read(file, buffer, limit < 0 ? sizeof buffer : std::min<size_t>(limit, sizeof buffer))) > 0) {
        result.append(buffer, size);
    }
    ::close(file);
    return result;
}

QString Files::line(const QString &path)
{
    return QString::fromUtf8(read(path).trimmed());
}

qint64 Files::number(const QString &path, qint64 otherwise)
{
    bool ok = false;
    const qint64 value = read(path).trimmed().toLongLong(&ok);
    return ok ? value : otherwise;
}
