#include "historymodel.h"

#include "controlgroup.h"
#include "files.h"
#include "text.h"

#include <KConfig>
#include <KConfigGroup>
#include <QDateTime>
#include <QDir>
#include <QFutureWatcher>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QtConcurrentRun>

#include <algorithm>
#include <unistd.h>
#include <utility>

using namespace Qt::StringLiterals;

namespace
{
constexpr int s_days = 30; // as Windows does

qint64 now()
{
    return QDateTime::currentMSecsSinceEpoch() * 1000;
}

QString unitKey(const QString &unit, bool ofUser)
{
    return (ofUser ? u"user:"_s : u"system:"_s) + unit;
}

/** That has others inside, which are counted by themselves. */
bool isContainer(const QString &unit)
{
    return !(unit.endsWith(".service"_L1) || unit.endsWith(".scope"_L1)) || unit.startsWith("user@"_L1);
}

double step(double value, std::initializer_list<double> limits)
{
    int level = 0;
    for (const double limit : limits) {
        level += value >= limit ? 1 : 0;
    }
    return double(level) / limits.size();
}

QHash<QString, qint64> readNumbers(const KConfigGroup &group)
{
    QHash<QString, qint64> result;
    const QStringList keys = group.keyList();
    for (const QString &key : keys) {
        result.insert(key, group.readEntry(key, qint64(0)));
    }
    return result;
}

void writeNumbers(KConfigGroup group, const QHash<QString, qint64> &numbers)
{
    group.deleteGroup();
    for (const auto &[key, number] : numbers.asKeyValueRange()) {
        group.writeEntry(key, number);
    }
}
}

HistoryModel::HistoryModel(const Places &places, const AppCatalog *catalog, QObject *parent)
    : TableModel(parent)
    , m_places(places)
    , m_catalog(catalog)
    , m_day(QDate::currentDate())
    , m_saved(now() / 1000)
{
    const KConfig file(m_places.file, KConfig::SimpleConfig);
    const QDate first = m_day.addDays(-s_days);
    m_since = std::max(file.group(u"History"_s).readEntry("Since", qint64(0)), first.startOfDay().toMSecsSinceEpoch() * 1000);
    m_last = m_since;
    m_baseline = readNumbers(file.group(u"Baseline"_s));
    const QStringList groups = file.groupList();
    for (const QString &name : groups) {
        const QDate day = QDate::fromString(name, u"'Network' yyyy-MM-dd"_s);
        if (!day.isValid() || day < first) {
            continue;
        }
        const QHash<QString, qint64> bytes = readNumbers(file.group(name));
        if (day == m_day) {
            m_today = bytes;
            continue;
        }
        for (const auto &[key, count] : bytes.asKeyValueRange()) {
            m_before[key] += count;
        }
    }
    connect(this, &TableModel::activeChanged, this, [this] {
        // Something may have opened and ended meanwhile.
        if (isActive()) {
            askJournal();
        }
    });
}

HistoryModel::~HistoryModel()
{
    save();
}

HistoryModel::Places HistoryModel::standard()
{
    Places places;
    places.file = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/taskmanager/history"_L1;
    return places;
}

QString HistoryModel::family(const QString &unit)
{
    // What changes each time: 1234, 1a2b3c4d…, p1234, and what goes after the @.
    static const QRegularExpression random(u"^(\\d+|[a-z]\\d+|(?=[a-z]*\\d)[0-9a-f]{4,}|r[0-9a-f]{8,}|[0-9a-f]{8,})$"_s);
    QString name = unit.section(u'.', 0, -2).section(u'@', 0, 0);
    QStringList parts = name.split(u'-');
    while (parts.size() > 1 && random.match(parts.last()).hasMatch()) {
        parts.removeLast();
    }
    return parts.join(u'-');
}

HistoryModel::Owner HistoryModel::ownerOf(const QString &unit, bool ofUser)
{
    Owner owner;
    owner.unit = unit;
    owner.ofUser = ofUser;
    if (ofUser) {
        owner.application = ControlGroup::parse(u"/user.slice/user-0.slice/user@0.service/"_s + unit).application;
    }
    owner.key = owner.application.isEmpty() ? unitKey(family(unit), ofUser) : "app:"_L1 + owner.application;
    return owner;
}

QHash<QString, HistoryModel::Open> HistoryModel::readOpen() const
{
    QHash<QString, Open> result;
    for (auto unit = m_snapshot->units.keyBegin(); unit != m_snapshot->units.keyEnd(); ++unit) {
        const ControlGroup control = ControlGroup::parse(*unit);
        const bool ofUser = control.manager == ControlGroup::User;
        if (control.unit.isEmpty() || isContainer(control.unit) || (ofUser && control.uid != getuid())) {
            continue;
        }
        const QByteArray content = Files::read(m_places.sys + "/fs/cgroup"_L1 + control.path + "/cpu.stat"_L1);
        // The first line is "usage_usec 123".
        const qint64 cpuTime = content.left(content.indexOf('\n')).split(' ').value(1).toLongLong() / 1000;
        result.insert(unitKey(control.unit, ofUser), {ownerOf(control.unit, ofUser), cpuTime});
    }
    return result;
}

void HistoryModel::setSnapshot(const SnapshotPtr &snapshot)
{
    // The network has to be counted even if nobody is looking.
    for (const ProcessSample &process : snapshot->processes) {
        if (process.networkBytes <= 0) {
            continue;
        }
        const ControlGroup control = ControlGroup::parse(process.cgroup);
        const bool ofUser = control.manager == ControlGroup::User;
        if (!control.unit.isEmpty() && (!ofUser || control.uid == getuid())) {
            const Owner owner = ownerOf(control.unit, ofUser);
            m_owners.insert(owner.key, owner);
            m_today[owner.key] += process.networkBytes;
            m_unsaved = true;
        }
    }
    rollNetwork();
    m_fresh |= !snapshot->brief;
    TableModel::setSnapshot(snapshot);
}

void HistoryModel::rollNetwork()
{
    if (m_day != QDate::currentDate()) {
        save();
        for (const auto &[key, bytes] : m_today.asKeyValueRange()) {
            m_before[key] += bytes;
        }
        m_today.clear();
        m_day = QDate::currentDate();
    }
    if (now() / 1000 - m_saved > 60'000) {
        save();
    }
}

void HistoryModel::save()
{
    m_saved = now() / 1000;
    if (!m_unsaved) {
        return;
    }
    m_unsaved = false;
    QDir().mkpath(m_places.file.section(u'/', 0, -2));
    KConfig file(m_places.file, KConfig::SimpleConfig);
    writeNumbers(file.group(u"Network "_s + m_day.toString(Qt::ISODate)), m_today);
    const QStringList groups = file.groupList();
    for (const QString &name : groups) {
        const QDate day = QDate::fromString(name, u"'Network' yyyy-MM-dd"_s);
        if (day.isValid() && day < m_day.addDays(-s_days)) {
            file.deleteGroup(name);
        }
    }
    file.syncNow();
}

void HistoryModel::clear()
{
    m_since = m_last = now();
    m_unsaved = false;
    m_ended.clear();
    m_leaving.clear();
    m_before.clear();
    m_today.clear();
    m_baseline.clear();
    if (m_snapshot) {
        m_open = readOpen();
        for (const auto &[unit, open] : m_open.asKeyValueRange()) {
            m_baseline.insert(unit, open.cpuTime);
        }
    }
    QDir().mkpath(m_places.file.section(u'/', 0, -2));
    KConfig file(m_places.file, KConfig::SimpleConfig);
    const QStringList groups = file.groupList();
    for (const QString &name : groups) {
        file.deleteGroup(name);
    }
    file.group(u"History"_s).writeEntry("Since", m_since);
    writeNumbers(file.group(u"Baseline"_s), m_baseline);
    file.syncNow();
    Q_EMIT sinceChanged();
    refresh();
}

qint64 HistoryModel::withoutBaseline(const QString &unit, qint64 cpuTime) const
{
    const qint64 before = m_baseline.value(unit);
    // With less than before, it is another one with the same name, that started later.
    return cpuTime >= before ? cpuTime - before : cpuTime;
}

void HistoryModel::askJournal()
{
    if (m_asking) {
        m_due = true;
        return;
    }
    m_asking = true;
    m_due = false;
    // Finding the first one in a large journal can take more than a moment.
    auto watcher = new QFutureWatcher<UsageJournal::Result>(this);
    connect(watcher, &QFutureWatcher<UsageJournal::Result>::finished, this, [this, watcher, since = m_since] {
        watcher->deleteLater();
        m_asking = false;
        if (since == m_since) { // it may have been cleared meanwhile
            add(watcher->result());
        }
        if (m_due) {
            askJournal();
        }
    });
    watcher->setFuture(QtConcurrent::run(m_places.journal, m_last));
}

void HistoryModel::add(const UsageJournal::Result &result)
{
    bool rebased = false;
    for (const UsageRecord &record : result.records) {
        m_last = std::max(m_last, record.ended);
        if (isContainer(record.unit)) {
            continue;
        }
        const Owner owner = ownerOf(record.unit, record.ofUser);
        const QString unit = unitKey(record.unit, record.ofUser);
        m_owners.insert(owner.key, owner);
        m_ended[owner.key] += withoutBaseline(unit, record.cpuTime);
        m_leaving.remove(unit);
        rebased |= m_baseline.remove(unit) > 0; // the next one with that name starts from nothing
    }
    if (rebased) {
        KConfig file(m_places.file, KConfig::SimpleConfig);
        writeNumbers(file.group(u"Baseline"_s), m_baseline);
        file.syncNow();
    }
    if (!m_asked) {
        // What the journal has already forgotten is not in the history.
        m_asked = true;
        m_since = std::max(m_since, result.oldest > 0 ? result.oldest : now());
        m_last = std::max(m_last, m_since);
        Q_EMIT sinceChanged();
    }
    refresh();
}

void HistoryModel::rebuild()
{
    if (!m_snapshot) {
        return;
    }
    // Once for each one, and not every time that the rows are made again.
    if (std::exchange(m_fresh, false)) {
        lookAtOpen();
    }

    QHash<QString, qint64> times = m_ended;
    for (const auto *units : {&m_open, &m_leaving}) {
        for (const auto &[unit, one] : units->asKeyValueRange()) {
            m_owners.insert(one.owner.key, one.owner);
            times[one.owner.key] += withoutBaseline(unit, one.cpuTime);
        }
    }
    for (const auto *bytes : {&m_before, &m_today}) {
        for (auto key = bytes->keyBegin(); key != bytes->keyEnd(); ++key) {
            times[*key]; // it may have used the network and nothing else worth writing down
        }
    }

    QList<Row> rows;
    for (const auto &[key, cpuTime] : times.asKeyValueRange()) {
        Row row;
        row.key = key;
        row.cpuTime = cpuTime;
        row.network = m_before.value(key) + m_today.value(key);
        const QString application = key.startsWith("app:"_L1) ? key.sliced(4) : QString();
        const auto app = m_catalog->app(application);
        if (!m_all && (!app || app->hidden)) {
            continue;
        }
        if (app) {
            row.name = app->name;
            row.icon = app->icon;
        } else if (!application.isEmpty()) {
            row.name = application; // no longer installed
        } else {
            const Owner owner = m_owners.value(key);
            row.service = true;
            row.name = key.section(u':', 1);
            // systemd only knows what those that are open are.
            const QString unit = unitKey(owner.unit, owner.ofUser);
            if (m_open.contains(unit) && family(owner.unit) == owner.unit.section(u'.', 0, -2)) {
                const QString description = m_catalog->description(owner.unit, owner.ofUser);
                row.name = description.isEmpty() ? row.name : description;
            }
        }
        if (matches(row.name)) {
            rows.append(row);
        }
    }
    std::ranges::sort(rows, std::bind_front(&HistoryModel::isLess, this));
    show(m_rows, rows);
}

void HistoryModel::lookAtOpen()
{
    const QHash<QString, Open> open = readOpen();
    for (const auto &[unit, last] : std::as_const(m_open).asKeyValueRange()) {
        if (!open.contains(unit)) {
            m_leaving.insert(unit, last);
        }
    }
    m_open = open;
    // systemd does not always write down those that took next to nothing.
    for (auto unit = m_leaving.begin(); unit != m_leaving.end();) {
        if (++unit->rounds > 10) {
            m_ended[unit->owner.key] += withoutBaseline(unit.key(), unit->cpuTime);
            unit = m_leaving.erase(unit);
        } else {
            ++unit;
        }
    }
    if (!m_asking && (!m_asked || !m_leaving.isEmpty())) {
        askJournal();
    }
}

bool HistoryModel::isLess(const Row &a, const Row &b) const
{
    const int order = sortColumn() == CpuTime ? compare(a.cpuTime, b.cpuTime) : sortColumn() == Network ? compare(a.network, b.network) : 0;
    if (order != 0) {
        return sortDescending() ? order > 0 : order < 0;
    }
    const int names = compareNames(a.name, b.name);
    if (names != 0) {
        return sortColumn() == Name && sortDescending() ? names > 0 : names < 0;
    }
    return a.key < b.key;
}

bool HistoryModel::startsWithLargest(int column) const
{
    return column != Name;
}

int HistoryModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QString HistoryModel::keyAt(int row) const
{
    return m_rows[row].key;
}

QVariant HistoryModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Row &row = m_rows[index.row()];
    switch (role) {
    case KeyRole:
        return row.key;
    case IconRole:
        return row.icon;
    case ServiceRole:
        return row.service;
    case Qt::DisplayRole:
    case NameRole:
        return row.name;
    case CpuTimeRole:
        return Text::clock(row.cpuTime / 1000);
    case CpuTimeHeatRole:
        return step(row.cpuTime / 1000., {1, 60, 600, 3600, 6 * 3600, 24 * 3600});
    case NetworkRole:
        return Text::megabytes(row.network);
    case NetworkHeatRole:
        return step(row.network, {100e3, 10e6, 100e6, 1e9, 10e9, 50e9});
    }
    return {};
}

QHash<int, QByteArray> HistoryModel::roleNames() const
{
    return {
        {KeyRole, "key"},
        {IconRole, "icon"},
        {ServiceRole, "service"},
        {NameRole, "name"},
        {CpuTimeRole, "cpuTime"},
        {CpuTimeHeatRole, "cpuTimeHeat"},
        {NetworkRole, "network"},
        {NetworkHeatRole, "networkHeat"},
    };
}

QVariantMap HistoryModel::selection() const
{
    const int index = selectedRow();
    return index < 0 ? QVariantMap() : QVariantMap{{u"key"_s, m_rows[index].key}, {u"name"_s, m_rows[index].name}};
}

bool HistoryModel::showsAllProcesses() const
{
    return m_all;
}

void HistoryModel::setAllProcesses(bool all)
{
    if (all != m_all) {
        m_all = all;
        refresh();
        Q_EMIT allProcessesChanged();
    }
}

QString HistoryModel::sinceText() const
{
    return QLocale().toString(since(), QLocale::ShortFormat);
}

QDate HistoryModel::since() const
{
    return QDateTime::fromMSecsSinceEpoch(m_since / 1000).date();
}
