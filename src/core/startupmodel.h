#pragma once

#include "appcatalog.h"
#include "startup.h"
#include "tablemodel.h"

#include <QTimer>

class KDirWatch;
class Packages;

/** The table of the "Startup apps" page. */
class StartupModel : public TableModel
{
    Q_OBJECT
    /** How long the computer took before starting to load Linux, in s. 0 if it is not known. */
    Q_PROPERTY(double biosTime MEMBER m_biosTime NOTIFY biosTimeChanged)
public:
    enum Column {
        Name,
        Publisher,
        Status,
        Impact,
        Type,
        Time,
        Cpu,
        Disk,
        Running,
        Command,
    };
    Q_ENUM(Column)
    enum Role {
        KeyRole = Qt::UserRole + 1,
        IconRole,
        NameRole,
        PublisherRole,
        StatusRole,
        ImpactRole,
        TypeRole,
        TimeRole,
        CpuRole,
        DiskRole,
        RunningRole,
        CommandRole,
    };

    /** @param packages to say who made each program; it can be null */
    StartupModel(const Startup &startup, const AppCatalog *catalog, Packages *packages, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    /** key, name, file, executable, enabled, removable */
    QVariantMap selection() const override;
    Q_INVOKABLE void setEnabled(const QString &key, bool enabled);
    /** It is selected, to be seen among the others. */
    void add(const Program &program);
    Q_INVOKABLE void remove(const QString &key);
    /** It is asked once: it does not change until the computer is started again. */
    void askBiosTime();

Q_SIGNALS:
    void biosTimeChanged();
    void failed(const QString &message);

protected:
    void rebuild() override;
    QString keyAt(int row) const override;
    bool startsWithLargest(int column) const override;

private:
    enum Level {
        NotMeasured,
        None,
        Low,
        Medium,
        High,
    };
    struct Row {
        QString key;
        StartupEntry entry;
        QString publisher;
        Level impact = NotMeasured;
        bool running = false;
    };
    static Level impact(const StartupEntry &entry);
    bool isLess(const Row &a, const Row &b) const;
    /** Shows how it was left, and what went wrong if it did. */
    void changed(const QString &failure);

    Startup m_startup;
    const AppCatalog *m_catalog;
    Packages *m_packages;
    KDirWatch *m_watch;
    QTimer m_delay;
    QList<StartupEntry> m_entries;
    QList<Row> m_rows;
    double m_biosTime = 0;
    bool m_read = false;
};
