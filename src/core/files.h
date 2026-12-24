#pragma once

#include <QByteArray>
#include <QString>

/** Small files of /proc and /sys, which say they are empty and must be read in one go. */
namespace Files
{
/** @param limit how much of it is wanted, if not everything */
QByteArray read(const QString &path, qsizetype limit = -1);
/** Without the line break. */
QString line(const QString &path);
qint64 number(const QString &path, qint64 otherwise = 0);
}
