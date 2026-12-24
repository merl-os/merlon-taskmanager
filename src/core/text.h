#pragma once

#include <QString>

#include <utility>

/** Figures as the Task Manager of Windows writes them, in the user's language. */
namespace Text
{
/** @param fraction from 0 to 1. Zero never has decimals. */
QString percent(double fraction, int decimals = 0);
/** "07": without the sign and always with two figures, as in the lists of processes. */
QString shortPercent(double fraction);
/** "2,052 K" */
QString kilobytes(qint64 bytes);
/** "12,345" */
QString count(qint64 number);
/** "0:07:59" */
QString clock(qint64 seconds);
/** "66.3 MB" */
QString megabytes(qint64 bytes);
/** "0.1 MB/s", from bytes per second */
QString diskRate(double bytes);
/** "0.1 Mbps", from bytes per second */
QString networkRate(double bytes);
/** With the unit that suits it, in powers of 1024 as in Windows: "19.1 GB". */
QString size(qint64 bytes, int decimals = 1);
/** "8.0 KB/s" */
QString rate(double bytes);
/** "8.0 Kbps", from bytes per second */
QString bitRate(double bytes);
/** Two of them in the same unit, which only the second one says: "8.0" and "0.4 Mbps". */
std::pair<QString, QString> bitRates(double first, double second);
QString frequency(double hertz);
/** days:hours:minutes:seconds */
QString uptime(qint64 seconds);
}
