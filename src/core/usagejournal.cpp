#include "usagejournal.h"

#include <memory>
#include <systemd/sd-journal.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace
{
/** Empty if the entry does not have it. */
QByteArray field(sd_journal *journal, const char *name)
{
    const void *data = nullptr;
    size_t size = 0;
    if (sd_journal_get_data(journal, name, &data, &size) < 0) {
        return {};
    }
    // It comes as NAME=value.
    const QByteArrayView whole(static_cast<const char *>(data), qsizetype(size));
    return whole.sliced(whole.indexOf('=') + 1).toByteArray();
}
}

UsageJournal::Result UsageJournal::read(qint64 after)
{
    Result result;
    sd_journal *opened = nullptr;
    if (sd_journal_open(&opened, SD_JOURNAL_LOCAL_ONLY) < 0) {
        return result;
    }
    const std::unique_ptr<sd_journal, decltype(&sd_journal_close)> journal(opened, sd_journal_close);
    // From this user's systemd. The journal itself may have some odd line from long before.
    const QByteArray user = "_UID=" + QByteArray::number(getuid());
    sd_journal_add_match(journal.get(), "_COMM=systemd", 0);
    sd_journal_add_match(journal.get(), user.constData(), 0);
    uint64_t oldest = 0;
    if (sd_journal_seek_head(journal.get()) < 0 || sd_journal_next(journal.get()) <= 0 || sd_journal_get_realtime_usec(journal.get(), &oldest) < 0) {
        return result;
    }
    result.oldest = qint64(oldest);
    // SD_MESSAGE_UNIT_RESOURCES, and also from that of the system.
    sd_journal_add_match(journal.get(), "MESSAGE_ID=ae8f7b866b0347b9af31fe1c80b127c0", 0);
    sd_journal_add_match(journal.get(), "_UID=0", 0);
    sd_journal_seek_realtime_usec(journal.get(), uint64_t(after) + 1);
    while (sd_journal_next(journal.get()) > 0) {
        uint64_t moment = 0;
        if (sd_journal_get_realtime_usec(journal.get(), &moment) < 0 || qint64(moment) <= after) {
            continue;
        }
        UsageRecord record;
        record.ended = qint64(moment);
        QByteArray unit = field(journal.get(), "USER_UNIT");
        record.ofUser = !unit.isEmpty();
        if (!record.ofUser) {
            unit = field(journal.get(), "UNIT");
        }
        record.unit = QString::fromUtf8(unit);
        record.cpuTime = field(journal.get(), "CPU_USAGE_NSEC").toLongLong() / 1'000'000;
        if (!record.unit.isEmpty() && record.cpuTime > 0) {
            result.records.append(record);
        }
    }
    return result;
}
