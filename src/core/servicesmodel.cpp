#include "servicesmodel.h"

#include "controlgroup.h"

#include <KLocalizedString>

#include <functional>
#include <unistd.h>

using namespace Qt::StringLiterals;

void ServicesModel::setServices(const QList<Service> &services)
{
    m_services = services;
    if (!isFrozen()) {
        refresh();
    }
}

void ServicesModel::rebuild()
{
    // The first process of each one: the one that systemd started.
    QHash<QString, const ProcessSample *> first;
    if (m_snapshot) {
        for (const ProcessSample &process : m_snapshot->processes) {
            if (process.kernel) {
                continue;
            }
            const ControlGroup control = ControlGroup::parse(process.cgroup);
            if (control.manager == ControlGroup::User && control.uid != getuid()) {
                continue;
            }
            const ProcessSample *&known = first[(control.manager == ControlGroup::User ? "user:"_L1 : "system:"_L1) + control.unit];
            if (!known || std::pair(process.startTime, process.pid) < std::pair(known->startTime, known->pid)) {
                known = &process;
            }
        }
    }
    QList<Row> rows;
    for (const Service &service : std::as_const(m_services)) {
        Row row;
        row.key = service.key();
        row.service = service;
        row.name = service.unit.chopped(8);
        const ProcessSample *process = first.value(row.key);
        row.pid = process ? process->pid : 0;
        if (matches(row.name) || matches(service.description) || (row.pid > 0 && QString::number(row.pid) == filter())) {
            rows.append(row);
        }
    }
    std::ranges::sort(rows, std::bind_front(&ServicesModel::isLess, this));
    show(m_rows, rows);
}

bool ServicesModel::isLess(const Row &a, const Row &b) const
{
    int order = 0;
    switch (sortColumn()) {
    case Pid:
        order = compare(a.pid, b.pid);
        break;
    case Description:
        order = compareNames(a.service.description, b.service.description);
        break;
    case Status:
        order = compareNames(status(a.service.state), status(b.service.state));
        break;
    case Group:
        order = compareNames(group(a.service), group(b.service));
        break;
    }
    if (order != 0) {
        return sortDescending() ? order > 0 : order < 0;
    }
    const int names = compareNames(a.name, b.name);
    if (names != 0) {
        return sortColumn() == Name && sortDescending() ? names > 0 : names < 0;
    }
    return a.key < b.key;
}

QString ServicesModel::status(Service::State state)
{
    switch (state) {
    case Service::Running:
        return i18nc("@item state of a service", "Running");
    case Service::Finished:
        return i18nc("@item state of a service that did its work and ended", "Completed");
    case Service::Starting:
        return i18nc("@item state of a service", "Starting");
    case Service::Stopping:
        return i18nc("@item state of a service", "Stopping");
    case Service::Failed:
        return i18nc("@item state of a service", "Failed");
    case Service::Stopped:
        break;
    }
    return i18nc("@item state of a service", "Stopped");
}

QString ServicesModel::group(const Service &service)
{
    const QString slice = service.slice.section(u'.', 0, 0);
    return service.ofUser ? i18nc("@item group of services, of those that belong to the user", "%1 (user)", slice) : slice;
}

bool ServicesModel::isCritical(const Service &service)
{
    if (service.ofUser) {
        return service.slice == "session.slice"_L1 || service.unit.startsWith("dbus"_L1);
    }
    static const QStringList
        names{u"dbus"_s, u"systemd-logind"_s, u"user@"_s, u"session-"_s, u"display-manager"_s, u"plasmalogin"_s, u"sddm"_s, u"gdm"_s, u"lightdm"_s};
    return std::ranges::any_of(names, [&service](const QString &name) {
        return service.unit.startsWith(name);
    });
}

int ServicesModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QString ServicesModel::keyAt(int row) const
{
    return m_rows[row].key;
}

QVariant ServicesModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Row &row = m_rows[index.row()];
    switch (role) {
    case KeyRole:
        return row.key;
    case ServiceRole:
        return true;
    case Qt::DisplayRole:
    case NameRole:
        return row.name;
    case PidRole:
        return row.pid > 0 ? QString::number(row.pid) : QString();
    case DescriptionRole:
        return row.service.description;
    case StatusRole:
        return status(row.service.state);
    case GroupRole:
        return group(row.service);
    }
    return {};
}

QHash<int, QByteArray> ServicesModel::roleNames() const
{
    return {
        {KeyRole, "key"},
        {ServiceRole, "service"},
        {NameRole, "name"},
        {PidRole, "pid"},
        {DescriptionRole, "description"},
        {StatusRole, "status"},
        {GroupRole, "group"},
    };
}

QVariantMap ServicesModel::selection() const
{
    const int index = selectedRow();
    if (index < 0) {
        return {};
    }
    const Row &row = m_rows[index];
    const Service::State state = row.service.state;
    const bool stopped = state == Service::Stopped || state == Service::Failed;
    return {
        {u"key"_s, row.key},
        {u"name"_s, row.name},
        {u"description"_s, row.service.description},
        {u"pid"_s, row.pid},
        {u"file"_s, row.service.file},
        {u"canStart"_s, stopped && !row.service.masked},
        {u"canStop"_s, !stopped && state != Service::Stopping},
        {u"critical"_s, isCritical(row.service)},
    };
}
