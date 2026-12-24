#pragma once

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

/** A folder that is made to look like /proc or /sys. */
class FakeFiles
{
public:
    QString path(const QString &name = {}) const
    {
        return m_folder.filePath(name);
    }
    void write(const QString &name, const QByteArray &content) const
    {
        QDir().mkpath(path(name).section(u'/', 0, -2));
        QFile file(path(name));
        if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size()) {
            qFatal("Could not write %s", qPrintable(file.fileName()));
        }
    }
    void remove(const QString &name) const
    {
        QDir(path(name)).removeRecursively();
    }

private:
    QTemporaryDir m_folder;
};
