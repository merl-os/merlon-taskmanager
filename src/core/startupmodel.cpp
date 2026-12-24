#include "startupmodel.h"

#include "controlgroup.h"
#include "packages.h"
#include "text.h"

#include <KDirWatch>
#include <KLocalizedString>
#include <KShell>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QLocale>
#include <QStandardPaths>

#include <functional>

using namespace Qt::StringLiterals;

StartupModel::StartupModel(const Startup &startup, const AppCatalog *catalog, Packages *packages, QObject *parent)
    : TableModel(parent)
    , m_startup(startup)
    , m_catalog(catalog)
    , m_packages(packages)
    , m_watch(new KDirWatch(this))
{
    if (m_packages) {
        connect(m_packages, &Packages::changed, this, &StartupModel::refresh);
    }
    for (const QString &folder : m_startup.folders()) {
        m_watch->addDir(folder);
    }
    for (const QString &file : m_startup.measures()) {
        m_watch->addFile(file);
    }
    m_delay.setSingleShot(true);
    m_delay.setInterval(100);
    connect(&m_delay, &QTimer::timeout, this, [this] {
        m_read = false;
        refresh();
    });
    const auto again = qOverload<>(&QTimer::start);
    connect(m_watch, &KDirWatch::dirty, &m_delay, again);
    connect(m_watch, &KDirWatch::created, &m_delay, again);
    connect(m_watch, &KDirWatch::deleted, &m_delay, again);
}

void StartupModel::askBiosTime()
{
    const auto watch = [this](const QString &property, auto done) {
        auto message =
            QDBusMessage::createMethodCall(u"org.freedesktop.systemd1"_s, u"/org/freedesktop/systemd1"_s, u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
        message << u"org.freedesktop.systemd1.Manager"_s << property;
        auto watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, done] {
            watcher->deleteLater();
            const QDBusPendingReply<QDBusVariant> reply = *watcher;
            done(reply.isError() ? 0 : reply.value().variant().toULongLong());
        });
    };
    // Both count backwards, from the moment when Linux started.
    watch(u"FirmwareTimestampMonotonic"_s, [this, watch](quint64 firmware) {
        watch(u"LoaderTimestampMonotonic"_s, [this, firmware](quint64 loader) {
            if (firmware > loader) {
                m_biosTime = double(firmware - loader) / 1e6;
                Q_EMIT biosTimeChanged();
            }
        });
    });
}

void StartupModel::rebuild()
{
    if (!m_read) {
        m_entries = m_startup.read();
        m_read = true;
    }
    QSet<QString> running;
    if (m_snapshot) {
        for (const ProcessSample &process : m_snapshot->processes) {
            const ControlGroup control = ControlGroup::parse(process.cgroup);
            if (!control.application.isEmpty()) {
                running.insert(control.application);
            }
        }
    }
    QList<Row> rows;
    for (const StartupEntry &entry : std::as_const(m_entries)) {
        Row row;
        row.key = entry.id;
        row.entry = entry;
        if (entry.icon.isEmpty()) {
            const auto app = m_catalog->app(entry.id);
            row.entry.icon = app ? app->icon : QString();
        }
        row.publisher = m_packages ? m_packages->of(entry.file).vendor : QString();
        row.impact = impact(entry);
        row.running = running.contains(entry.id);
        if (matches(entry.name) || matches(row.publisher)) {
            rows.append(row);
        }
    }
    std::ranges::sort(rows, std::bind_front(&StartupModel::isLess, this));
    show(m_rows, rows);
}

StartupModel::Level StartupModel::impact(const StartupEntry &entry)
{
    if (!entry.enabled) {
        return None;
    }
    if (!entry.cost) {
        return NotMeasured;
    }
    // The limits of Windows.
    const qint64 cpu = entry.cost->cpu;
    const qint64 disk = entry.cost->disk.value_or(0);
    return cpu > 1000 || disk > 3 * 1024 * 1024 ? High : cpu >= 300 || disk >= 300 * 1024 ? Medium : Low;
}

bool StartupModel::isLess(const Row &a, const Row &b) const
{
    const auto compareCosts = [&a, &b](auto value) {
        return compare(a.entry.cost ? value(*a.entry.cost) : -1, b.entry.cost ? value(*b.entry.cost) : -1);
    };
    int order = 0;
    switch (sortColumn()) {
    case Publisher:
        order = compareNames(a.publisher, b.publisher);
        break;
    case Status:
        order = compare(b.entry.enabled, a.entry.enabled);
        break;
    case Impact:
        order = compare(int(a.impact), int(b.impact));
        break;
    case Type:
        order = compare(b.entry.ofSystem, a.entry.ofSystem);
        break;
    case Time:
        order = compareCosts([](const StartupCost &cost) {
            return cost.time.value_or(-1);
        });
        break;
    case Cpu:
        order = compareCosts([](const StartupCost &cost) {
            return cost.cpu;
        });
        break;
    case Disk:
        order = compareCosts([](const StartupCost &cost) {
            return cost.disk.value_or(-1);
        });
        break;
    case Running:
        order = compare(b.running, a.running);
        break;
    case Command:
        order = compareNames(a.entry.command, b.entry.command);
        break;
    }
    if (order != 0) {
        return sortDescending() ? order > 0 : order < 0;
    }
    const int names = compareNames(a.entry.name, b.entry.name);
    if (names != 0) {
        return sortColumn() == Name && sortDescending() ? names > 0 : names < 0;
    }
    return a.key < b.key;
}

bool StartupModel::startsWithLargest(int column) const
{
    return column == Impact || column == Time || column == Cpu || column == Disk;
}

int StartupModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QString StartupModel::keyAt(int row) const
{
    return m_rows[row].key;
}

QVariant StartupModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Row &row = m_rows[index.row()];
    switch (role) {
    case KeyRole:
        return row.key;
    case IconRole:
        return row.entry.icon;
    case Qt::DisplayRole:
    case NameRole:
        return row.entry.name;
    case PublisherRole:
        return row.publisher;
    case StatusRole:
        return row.entry.enabled ? i18nc("@item state of an application that opens by itself", "Enabled")
                                 : i18nc("@item state of an application that opens by itself", "Disabled");
    case ImpactRole:
        return row.impact == High  ? i18nc("@item how much an application slows the startup", "High")
            : row.impact == Medium ? i18nc("@item how much an application slows the startup", "Medium")
            : row.impact == Low    ? i18nc("@item how much an application slows the startup", "Low")
            : row.impact == None   ? i18nc("@item how much an application slows the startup", "None")
                                   : i18nc("@item how much an application slows the startup", "Not measured");
    case TypeRole:
        return row.entry.ofSystem ? i18nc("@item for whom an application opens by itself", "All users")
                                  : i18nc("@item for whom an application opens by itself", "This user");
    case TimeRole:
        if (!row.entry.cost || !row.entry.cost->time) {
            return QString();
        }
        return row.entry.cost->finished
            // Never 0: it did open.
            ? i18nc("@item seconds that an application takes to open", "%1 s", QLocale().toString(std::max(0.1, double(*row.entry.cost->time) / 1000), 'f', 1))
            : i18nc("@item an application takes longer than that to open", "More than 1 min");
    case CpuRole:
        return row.entry.cost ? i18nc("@item milliseconds", "%1 ms", Text::count(row.entry.cost->cpu)) : QString();
    case DiskRole:
        return row.entry.cost && row.entry.cost->disk ? Text::size(*row.entry.cost->disk) : QString();
    case RunningRole:
        return row.running ? i18nc("@item state of a process", "Running") : QString();
    case CommandRole:
        return row.entry.command.simplified();
    }
    return {};
}

QHash<int, QByteArray> StartupModel::roleNames() const
{
    return {
        {KeyRole, "key"},
        {IconRole, "icon"},
        {NameRole, "name"},
        {PublisherRole, "publisher"},
        {StatusRole, "status"},
        {ImpactRole, "impact"},
        {TypeRole, "type"},
        {TimeRole, "time"},
        {CpuRole, "cpu"},
        {DiskRole, "disk"},
        {RunningRole, "running"},
        {CommandRole, "command"},
    };
}

QVariantMap StartupModel::selection() const
{
    const int index = selectedRow();
    if (index < 0) {
        return {};
    }
    const StartupEntry &entry = m_rows[index].entry;
    const QStringList words = KShell::splitArgs(entry.command);
    return {
        {u"key"_s, entry.id},
        {u"name"_s, entry.name},
        {u"file"_s, entry.file},
        {u"executable"_s, words.isEmpty() ? QString() : QStandardPaths::findExecutable(words.first())},
        {u"enabled"_s, entry.enabled},
        {u"removable"_s, !entry.ofSystem},
    };
}

void StartupModel::setEnabled(const QString &key, bool enabled)
{
    changed(m_startup.setEnabled(key, enabled));
}

void StartupModel::add(const Program &program)
{
    QString key;
    const QString failure = m_startup.add(program, &key);
    changed(failure);
    if (failure.isEmpty()) {
        select(key);
    }
}

void StartupModel::remove(const QString &key)
{
    changed(m_startup.remove(key));
}

void StartupModel::changed(const QString &failure)
{
    if (!failure.isEmpty()) {
        Q_EMIT failed(failure);
    }
    m_read = false;
    refresh();
}
