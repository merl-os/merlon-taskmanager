#include "processreader.h"

#include "files.h"

#include <QFile>
#include <QFileInfo>

#include <charconv>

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

/** What seldom changes is looked at once in so many readings, in each one that of some processes. */
constexpr quint64 s_checkEvery = 8;

/** Where each figure of "stat" is, from what goes after the name. */
enum Field {
    Parent = 1,
    Flags = 6,
    MinorFaults = 7,
    MajorFaults = 9,
    UserTime = 11,
    KernelTime = 12,
    Niceness = 16,
    Threads = 17,
    StartTime = 19,
    VirtualMemory = 20,
    ResidentMemory = 21,
    Policy = 38,
    FieldCount,
};

/** Takes the next word of a text away from it. */
QByteArrayView nextWord(QByteArrayView &text)
{
    qsizetype start = 0;
    while (start < text.size() && (text[start] == ' ' || text[start] == '\n')) {
        ++start;
    }
    qsizetype end = start;
    while (end < text.size() && text[end] != ' ' && text[end] != '\n') {
        ++end;
    }
    const QByteArrayView word = text.sliced(start, end - start);
    text = text.sliced(end);
    return word;
}

/** Those below zero come out right when they are turned into a number with sign. */
quint64 number(QByteArrayView word)
{
    const bool negative = word.startsWith('-');
    quint64 result = 0;
    for (const char digit : negative ? word.sliced(1) : word) {
        if (digit < '0' || digit > '9') {
            break;
        }
        result = result * 10 + (digit - '0');
    }
    return negative ? -result : result;
}

/** Fills in what it has read and written. @return how much of it was on disk */
std::optional<quint64> parseIo(QByteArrayView io, ProcessSample &sample)
{
    if (io.isEmpty()) {
        return {};
    }
    quint64 disk = 0;
    while (true) {
        const QByteArrayView name = nextWord(io);
        if (name.isEmpty()) {
            return disk;
        }
        const quint64 value = number(nextWord(io));
        if (name == "read_bytes:" || name == "write_bytes:") {
            disk += value;
        } else if (name == "syscr:") {
            sample.reads = value;
        } else if (name == "syscw:") {
            sample.writes = value;
        } else if (name == "rchar:") {
            sample.readBytes = value;
        } else if (name == "wchar:") {
            sample.writtenBytes = value;
        }
    }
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
    , m_folder(QFile::encodeName(root) + '/')
{
}

const char *ProcessReader::path(qint64 pid, const char *file)
{
    char digits[24];
    const auto end = std::to_chars(digits, digits + sizeof digits, pid).ptr;
    m_path.resize(0); // which keeps its room, unlike clear()
    m_path.append(m_folder).append(digits, end - digits).append(file);
    return m_path.constData();
}

QString ProcessReader::controlGroup(qint64 pid)
{
    // "0::/path": the only line with the version of control groups that systemd uses.
    return Files::line(m_root + u'/' + QString::number(pid) + "/cgroup"_L1).section(u"::"_s, 1).section(u'\n', 0, 0);
}

void ProcessReader::closeFiles()
{
    for (auto &[pid, known] : m_known) {
        known.stat.close();
        known.io.close();
        known.handles.close();
    }
}

void ProcessReader::readMemory(qint64 pid, ProcessSample &sample)
{
    static const qint64 page = sysconf(_SC_PAGESIZE);
    const QByteArray statm = Files::read(m_root + u'/' + QString::number(pid) + "/statm"_L1);
    QByteArrayView rest = statm;
    quint64 fields[6] = {};
    for (quint64 &field : fields) {
        const QByteArrayView word = nextWord(rest);
        if (word.isEmpty()) {
            return;
        }
        field = number(word);
    }
    sample.sharedMemory = qint64(fields[2]) * page;
    sample.memory = std::max(0LL, qint64(fields[1]) * page - sample.sharedMemory);
    sample.committed = qint64(fields[5]) * page;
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
    ++m_round;
    QList<ProcessSample> result;
    DIR *directory = opendir(m_folder.constData());
    if (!directory) {
        return result;
    }
    result.reserve(m_known.size() + 16);
    char buffer[4096];
    while (const dirent *entry = readdir(directory)) {
        if (entry->d_name[0] < '0' || entry->d_name[0] > '9') {
            continue;
        }
        const qint64 pid = atoll(entry->d_name);
        Known &known = m_known[pid];
        // The name goes in parentheses and may contain anything, also more parentheses.
        const QByteArrayView stat = known.stat.read(path(pid, "/stat"), buffer);
        const qsizetype open = stat.indexOf('(');
        const qsizetype close = stat.lastIndexOf(')');
        if (open < 0 || close < open) {
            continue; // it has just ended
        }
        QByteArrayView rest = stat.sliced(close + 1);
        const bool stopped = rest.startsWith(" T");
        quint64 fields[FieldCount] = {};
        int count = 0;
        for (QByteArrayView word = nextWord(rest); count < FieldCount && !word.isEmpty(); word = nextWord(rest)) {
            fields[count++] = number(word);
        }
        if (count <= StartTime) {
            continue;
        }
        const QByteArrayView name = stat.sliced(open + 1, close - open - 1);
        const quint64 startTime = fields[StartTime];
        const quint64 ticks = fields[UserTime] + fields[KernelTime];

        const bool isNew = known.readings == 0 || known.sample.startTime != startTime;
        if (isNew) {
            // Nothing of the previous one with that pid, but for the file that has just been opened.
            KeptFile file = std::move(known.stat);
            known = {};
            known.stat = std::move(file);
        }
        const bool settled = known.readings >= s_settledAfter;
        const bool due = !settled || (m_round + pid) % s_checkEvery == 0;
        ProcessSample &sample = known.sample;
        sample.pid = pid;
        sample.parent = fields[Parent];
        sample.startTime = startTime;
        sample.kernel = fields[Flags] & s_kernelThread;
        sample.stopped = stopped;
        sample.niceness = int(fields[Niceness]);
        sample.threads = int(fields[Threads]);
        sample.realTime = fields[Policy] == SCHED_FIFO || fields[Policy] == SCHED_RR;
        sample.cpuTime = ticks * 1000 / hertz;
        const qint64 faults = fields[MinorFaults] + fields[MajorFaults];
        sample.newPageFaults = isNew ? 0 : faults - sample.pageFaults;
        sample.pageFaults = faults;
        if (!settled || name != known.name) {
            known.name = name.toByteArray();
            sample.name = QString::fromUtf8(name);
            readIdentity(m_root + u'/' + QString::number(pid), sample);
        }
        std::optional<quint64> bytes;
        if (!sample.kernel) {
            if (due) {
                sample.cgroup = controlGroup(pid);
            }
            // The rest of its memory does not change without any of these.
            const std::array space{fields[VirtualMemory], fields[ResidentMemory], fields[MinorFaults], fields[MajorFaults]};
            if (due || space != known.space) {
                readMemory(pid, sample);
                known.space = space;
            }
            // Those of other users do not let us, and seldom change their mind.
            if (due || known.bytes) {
                bytes = parseIo(known.io.read(path(pid, "/io"), buffer), sample);
                // Since Linux 6.2 its size is how many there are inside, which saves counting them.
                sample.handles = known.handles.sizeOfFolder(path(pid, "/fd")).value_or(0);
            }
        }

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
    std::erase_if(m_known, [this](const auto &entry) {
        return entry.second.round != m_round;
    });
    return result;
}
