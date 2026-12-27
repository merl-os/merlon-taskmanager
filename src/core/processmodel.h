#pragma once

#include "appcatalog.h"
#include "controlgroup.h"
#include "detailsmodel.h"
#include "tablemodel.h"
#include "windowlist.h"

#include <QSet>

/**
 * The table of the "Processes" page: applications, background processes and those of the
 * system, each with its processes or windows inside. And that of "Users", where the same
 * applications are inside whoever opened them. It is a flat list with the rows that can be seen,
 * so that a ListView can show it.
 */
class ProcessModel : public TableModel
{
    Q_OBJECT
    Q_PROPERTY(bool groupedByType READ isGroupedByType WRITE setGroupedByType NOTIFY groupedByTypeChanged)
    Q_PROPERTY(bool memoryAsPercent MEMBER m_memoryAsPercent WRITE setMemoryAsPercent NOTIFY unitsChanged)
    Q_PROPERTY(bool diskAsPercent MEMBER m_diskAsPercent WRITE setDiskAsPercent NOTIFY unitsChanged)
    Q_PROPERTY(bool networkAsPercent MEMBER m_networkAsPercent WRITE setNetworkAsPercent NOTIFY unitsChanged)
public:
    enum Arrangement {
        ByApplication,
        ByUser,
    };
    enum Kind {
        SectionRow,
        UserRow,
        GroupRow,
        ProcessRow,
        WindowRow,
    };
    Q_ENUM(Kind)
    enum Section {
        Apps,
        Background,
        System,
    };
    Q_ENUM(Section)
    enum Column {
        Name,
        Status,
        Pid,
        Command,
        Cpu,
        Memory,
        Disk,
        Network,
        Gpu,
        GpuEngine,
        GpuMemory,
    };
    Q_ENUM(Column)
    enum State {
        Running,
        Suspended,
    };
    Q_ENUM(State)
    enum Role {
        KeyRole = Qt::UserRole + 1,
        KindRole,
        NameRole,
        CountRole, ///< processes in a group, or groups in a section; 0 when it says nothing
        IconRole, ///< empty if it has none
        ServiceRole,
        ExpandableRole,
        ExpandedRole,
        InsideRole, ///< it belongs to a row above
        StateRole,
        StatusRole,
        PidRole,
        CommandRole,
        CpuRole,
        CpuHeatRole,
        MemoryRole,
        MemoryHeatRole,
        DiskRole,
        DiskHeatRole,
        NetworkRole,
        NetworkHeatRole,
        GpuRole,
        GpuHeatRole,
        GpuEngineRole,
        GpuMemoryRole,
        GpuMemoryHeatRole,
    };

    explicit ProcessModel(const AppCatalog *catalog, Arrangement arrangement = ByApplication, QObject *parent = nullptr);

    /** @param known false if there is no way to tell: then applications are told by their .desktop file */
    void setWindows(const WindowsByProcess &windows, bool known);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool isGroupedByType() const;
    void setGroupedByType(bool grouped);
    void setMemoryAsPercent(bool percent);
    void setDiskAsPercent(bool percent);
    void setNetworkAsPercent(bool percent);
    QVariantMap totals() const override;
    /** key, name, kind, pids, executable, priority, canEnd, canPrioritize, critical… */
    QVariantMap selection() const override;

    Q_INVOKABLE void toggle(const QString &key);
    Q_INVOKABLE void setExpanded(const QString &key, bool expanded);
    Q_INVOKABLE void expandAll();
    Q_INVOKABLE void collapseAll();

    static QString engineName(int gpu, int engine);

Q_SIGNALS:
    void groupedByTypeChanged();
    void unitsChanged();

protected:
    void rebuild() override;
    QString keyAt(int row) const override;
    bool canSelect(int row) const override;
    bool startsWithLargest(int column) const override;

private:
    struct Usage {
        double cpu = 0;
        qint64 memory = 0;
        std::optional<double> disk;
        double network = 0;
        double gpu = 0;
        qint64 gpuMemory = 0;
        int gpuIndex = -1;
        int gpuEngine = -1;
        void add(const ProcessSample &process);
        void add(const Usage &other);
    };
    struct Row {
        QString key;
        Kind kind = GroupRow;
        QString name;
        QString icon;
        bool service = false; ///< something that systemd keeps running, and not a program that was opened
        int count = 0;
        bool expandable = false;
        bool expanded = false;
        bool inside = false;
        State state = Running;
        int priority = DetailsModel::Normal; ///< a DetailsModel::Priority, or -1 if its units do not agree
        bool disconnected = false; ///< only of users
        qint64 pid = 0;
        QString command;
        Usage usage;
    };
    struct Group {
        Row row;
        Section section = Background;
        QList<const ProcessSample *> processes;
        QList<WindowInfo> windows;
        QSet<QString> units;
        QStringList userUnits; ///< names of those that the user's systemd manages
        const ProcessSample *leader = nullptr; ///< the one that started the others
    };

    QHash<QString, Group> group() const;
    QList<Row> applications() const;
    QList<Row> users() const;
    void describe(Group &group, const ControlGroup &control) const;
    void finish(Group &group) const;
    QString processName(const ProcessSample &process) const;
    bool isLess(const Row &a, const Row &b) const;
    bool matches(const Group &group) const;
    void appendGroup(QList<Row> &rows, const Group &group) const;
    double heat(const Row &row, Column column) const;
    QString text(const Usage &usage, Column column) const;
    double diskCapacity() const;
    double networkCapacity() const;

    const AppCatalog *m_catalog;
    const Arrangement m_arrangement;
    WindowsByProcess m_windows;
    bool m_windowsKnown = false;
    QList<Row> m_rows;
    QHash<QString, Group> m_groups;
    QSet<QString> m_expanded;
    bool m_groupedByType = true;
    bool m_memoryAsPercent = false;
    bool m_diskAsPercent = false;
    bool m_networkAsPercent = false;
};
