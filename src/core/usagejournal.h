#pragma once

#include <QList>
#include <QString>

/** What a unit of systemd had taken when it ended. */
struct UsageRecord {
    QString unit; ///< such as app-org.kde.dolphin-1234.scope
    bool ofUser = false;
    qint64 cpuTime = 0; ///< ms
    qint64 ended = 0; ///< µs since 1970
};

/**
 * systemd writes in the journal the processor time of every service and application when it
 * ends. That makes a history without anything having to run all the time to keep it.
 */
namespace UsageJournal
{
struct Result {
    QList<UsageRecord> records;
    qint64 oldest = 0; ///< µs since 1970: how far back the journal goes. 0 if it cannot be read
};
/** Those of this user and of the system that ended after that moment. It may take a while. */
Result read(qint64 after);
}
