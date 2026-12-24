#include "processreader.h"

#include "files.h"

#include <QFile>
#include <QFileInfo>

#include <dirent.h>
#include <sched.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace
{
constexpr quint64 s_kernelThread = 0x00200000; // PF_KTHREAD
/** A process changes its name, user and command line soon after it is born. */
constexpr int s_settledAfter = 3;

/** Fills in what it has read and written. @return how much of it was on disk */
std::optional<quint64> readIo(const QString &folder, ProcessSample &sample)
{
    const QByteArray io = Files::read(folder + "/io"_L1);
    if (io.isEmpty()) {
        return {};
    }
    quint64 disk = 0;
    for (const QByteArray &line : io.split('\n')) {
        const qsizetype colon = line.indexOf(':');
        const QByteArrayView name = QByteArrayView(line).first(std::max<qsizetype>(0, colon));
        const quint64 value = line.sliced(colon + 1).trimmed().toULongLong();
        if (name == "read_bytes" || name == "write_bytes") {
            disk += value;
        } else if (name == "syscr") {
            sample.reads = value;
        } else if (name == "syscw") {
            sample.writes = value;
        } else if (name == "rchar") {
            sample.readBytes = value;
        } else if (name == "wchar") {
            sample.writtenBytes = value;
        }
    }
    return disk;
}

/** From the header of the program, as in elf.h. */
ProcessSample::Architecture architecture(const QString &file)
{
    const QByteArray header = Files::read(file, 20);
    if (header.size() < 20
        || !header.startsWith("\x7f"
                              "ELF")) {
        return ProcessSample::Unknown;
    }
    // Two bytes in the order of the program, which here is always from the smallest one.
    switch (uchar(header[18]) | uchar(header[19]) << 8) {
    case 62:
        return ProcessSample::X64;
    case 3:
        return ProcessSample::X86;
    case 183:
        return ProcessSample::Arm64;
    case 40:
        return ProcessSample::Arm;
    default:
        return ProcessSample::Other;
    }
}

QString baseName(const QString &path)
{
    return path.sliced(path.lastIndexOf(u'/') + 1);
}
}

ProcessReader::ProcessReader(const QString &root)
    : m_root(root)
{
}

void ProcessReader::readIdentity(const QString &folder, ProcessSample &sample) const
{
    struct stat status = {};
    if (::stat(QFile::encodeName(folder).constData(), &status) == 0) {
        sample.uid = status.st_uid;
    }
    if (sample.kernel) {
        return;
    }
    sample.executable = QFile::symLinkTarget(folder + "/exe"_L1);
    // The file of a program that was updated while it was running.
    if (sample.executable.endsWith(" (deleted)"_L1)) {
        sample.executable.chop(10);
    }
    QByteArray command = Files::read(folder + "/cmdline"_L1);
    const QString program = QString::fromUtf8(command.constData()); // up to the first null
    if (sample.architecture == ProcessSample::Unknown) {
        sample.architecture = architecture(folder + "/exe"_L1);
    }
    if (sample.architecture == ProcessSample::Unknown && program.startsWith(u'/')) {
        // Of another user: it only says what it was called with.
        sample.architecture = architecture(program);
    }
    bool ok = false;
    const uint session = Files::line(folder + "/sessionid"_L1).toUInt(&ok);
    sample.session = ok && session != uint(-1) ? int(session) : -1;
    command.replace('\0', ' ');
    sample.command = QString::fromUtf8(command.trimmed());
    // The kernel only keeps 15 characters of the name.
    if (sample.name.size() >= 15) {
        for (const QString &full : {baseName(sample.executable), baseName(program)}) {
            if (full.startsWith(sample.name)) {
                sample.name = full;
                break;
            }
        }
    }
}

QList<ProcessSample> ProcessReader::read(double elapsed, int cores)
{
    static const double hertz = sysconf(_SC_CLK_TCK);
    static const qint64 page = sysconf(_SC_PAGESIZE);
    ++m_round;
    QList<ProcessSample> result;
    DIR *directory = opendir(QFile::encodeName(m_root).constData());
    if (!directory) {
        return result;
    }
    while (const dirent *entry = readdir(directory)) {
        if (entry->d_name[0] < '0' || entry->d_name[0] > '9') {
            continue;
        }
        const qint64 pid = atoll(entry->d_name);
        const QString folder = m_root + u'/' + QString::number(pid);
        // The name goes in parentheses and may contain anything, also more parentheses.
        const QByteArray stat = Files::read(folder + "/stat"_L1);
        const qsizetype open = stat.indexOf('(');
        const qsizetype close = stat.lastIndexOf(')');
        if (open < 0 || close < open) {
            continue; // it has just ended
        }
        const QList<QByteArray> fields = stat.sliced(close + 1).simplified().split(' ');
        if (fields.size() < 20) {
            continue;
        }
        const quint64 startTime = fields[19].toULongLong();
        const quint64 ticks = fields[11].toULongLong() + fields[12].toULongLong();
        const QString name = QString::fromUtf8(stat.sliced(open + 1, close - open - 1));

        Known &known = m_known[pid];
        const bool isNew = known.readings == 0 || known.sample.startTime != startTime;
        if (isNew) {
            known = {};
        }
        ProcessSample &sample = known.sample;
        sample.pid = pid;
        sample.parent = fields[1].toLongLong();
        sample.startTime = startTime;
        sample.kernel = fields[6].toULongLong() & s_kernelThread;
        sample.stopped = fields[0] == "T";
        sample.niceness = fields[16].toInt();
        sample.threads = fields[17].toInt();
        const int policy = fields.size() > 38 ? fields[38].toInt() : SCHED_OTHER;
        sample.realTime = policy == SCHED_FIFO || policy == SCHED_RR;
        sample.cpuTime = ticks * 1000 / hertz;
        const qint64 faults = fields[7].toLongLong() + fields[9].toLongLong();
        sample.newPageFaults = isNew ? 0 : faults - sample.pageFaults;
        sample.pageFaults = faults;
        if (known.readings < s_settledAfter || !sample.name.startsWith(name)) {
            sample.name = name;
            readIdentity(folder, sample);
        }
        if (!sample.kernel) {
            // "0::/path": the only line with the version of control groups that systemd uses.
            sample.cgroup = Files::line(folder + "/cgroup"_L1).section(u"::"_s, 1).section(u'\n', 0, 0);
            const QList<QByteArray> statm = Files::read(folder + "/statm"_L1).split(' ');
            if (statm.size() > 5) {
                sample.sharedMemory = statm[2].toLongLong() * page;
                sample.memory = std::max(0LL, statm[1].toLongLong() * page - sample.sharedMemory);
                sample.committed = statm[5].toLongLong() * page;
            }
            // Since Linux 6.2 its size is how many there are inside, which saves counting them.
            struct stat status = {};
            sample.handles = ::stat(QFile::encodeName(folder + "/fd"_L1).constData(), &status) == 0 ? status.st_size : 0;
        }

        const std::optional<quint64> bytes = sample.kernel ? std::nullopt : readIo(folder, sample);
        const bool rates = !isNew && elapsed > 0;
        sample.cpu = rates && ticks > known.ticks ? std::min(1.0, (ticks - known.ticks) / (hertz * elapsed * std::max(1, cores))) : 0;
        sample.disk.reset();
        if (bytes) {
            sample.disk = rates && known.bytes && *bytes > *known.bytes ? (*bytes - *known.bytes) / elapsed : 0;
        }
        known.ticks = ticks;
        known.bytes = bytes;
        known.round = m_round;
        ++known.readings;
        result.append(sample);
    }
    closedir(directory);
    m_known.removeIf([this](const auto &entry) {
        return entry.value().round != m_round;
    });
    return result;
}
