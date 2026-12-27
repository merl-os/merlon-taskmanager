#pragma once

#include "appcatalog.h"
#include "controlgroup.h"
#include "tablemodel.h"

class Packages;

/** The table of the "Details" page: every process, one by one, with all that is known of it. */
class DetailsModel : public TableModel
{
    Q_OBJECT
public:
    /** Its names, starting with a small letter, are also those of the roles. */
    enum Column {
        Name,
        Pid,
        Status,
        User,
        Session,
        Cpu,
        CpuTime,
        WorkingSet,
        Memory,
        SharedMemory,
        CommitSize,
        PageFaults,
        NewPageFaults,
        BasePriority,
        Handles,
        Threads,
        Reads,
        Writes,
        ReadBytes,
        WrittenBytes,
        Path,
        Command,
        Architecture,
        Elevated,
        Gpu,
        GpuEngine,
        GpuMemory,
        Description,
    };
    Q_ENUM(Column)
    /** As in Windows. In Linux they are values of niceness, from 20 to -20. */
    enum Priority {
        Idle, ///< only of a whole application: it has what the others leave
        Low,
        BelowNormal,
        Normal,
        AboveNormal,
        High,
        RealTime,
    };
    Q_ENUM(Priority)
    enum Role {
        KeyRole = Qt::UserRole + 1,
        IconRole, ///< empty if it has none
        ServiceRole,
        ColumnRole, ///< the first one of those of the columns
    };

    /** @param packages to say what each program is; it can be null */
    DetailsModel(const AppCatalog *catalog, Packages *packages, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    /** key, name, processes, tree, pid, own, executable, priority, service… */
    QVariantMap selection() const override;
    Q_INVOKABLE void selectProcess(qint64 pid);

    Q_INVOKABLE static QString priorityName(int priority);
    static Priority priority(const ProcessSample &process);
    static int niceness(Priority priority);
    /** Of an application, against the others. The niceness only counts among the processes of the same one. */
    static Priority priorityOfWeight(int weight);
    static int weight(Priority priority);

protected:
    void rebuild() override;
    QString keyAt(int row) const override;
    bool startsWithLargest(int column) const override;

private:
    struct Row {
        QString key;
        ProcessSample process;
        QString user;
        QString description;
        QString icon;
        bool service = false;
        bool ours = false; ///< made up here: the kernel's threads together, and nobody at all
    };
    bool isLess(const Row &a, const Row &b) const;
    QString nameOf(uint uid) const;
    void describe(Row &row, const ProcessSample &leader, const ControlGroup &control) const;
    const ControlGroup &controlGroup(const QString &path) const;
    QString text(const Row &row, Column column) const;

    const AppCatalog *m_catalog;
    Packages *m_packages;
    QList<Row> m_rows;
    mutable QHash<QString, ControlGroup> m_controls;
};
