#pragma once

#include "appcatalog.h"
#include "tablemodel.h"
#include "usagejournal.h"

#include <QDate>

#include <functional>

/**
 * The table of the "App history" page: what each application has taken in the last days. The
 * processor time comes from systemd, that of what has ended and that of what is still open. The
 * network is counted here, so only while this program is open.
 */
class HistoryModel : public TableModel
{
    Q_OBJECT
    /** Also services, and programs that are not in the menu. */
    Q_PROPERTY(bool allProcesses READ showsAllProcesses WRITE setAllProcesses NOTIFY allProcessesChanged)
    /** The first day that is counted, as it is written here. */
    Q_PROPERTY(QString since READ sinceText NOTIFY sinceChanged)
public:
    enum Column {
        Name,
        CpuTime,
        Network,
    };
    Q_ENUM(Column)
    enum Role {
        KeyRole = Qt::UserRole + 1,
        IconRole,
        ServiceRole,
        NameRole,
        CpuTimeRole,
        CpuTimeHeatRole,
        NetworkRole,
        NetworkHeatRole,
    };
    /** Where things are; tests have their own. */
    struct Places {
        std::function<UsageJournal::Result(qint64)> journal = UsageJournal::read;
        QString file; ///< where what is counted here is kept
        QString sys = QStringLiteral("/sys");
    };

    HistoryModel(const Places &places, const AppCatalog *catalog, QObject *parent = nullptr);
    ~HistoryModel() override;
    static Places standard();

    void setSnapshot(const SnapshotPtr &snapshot) override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    /** key, name */
    QVariantMap selection() const override;

    bool showsAllProcesses() const;
    void setAllProcesses(bool all);
    QDate since() const;
    QString sinceText() const;
    /** Starts to count again. What systemd wrote stays in its place: it is just not counted. */
    Q_INVOKABLE void clear();
    /** Writes down what has been counted. */
    void save();

    /** The units of one program, which has a new one each time: "libpod" from "libpod-1a2b3c4d.scope". */
    static QString family(const QString &unit);

Q_SIGNALS:
    void allProcessesChanged();
    void sinceChanged();

protected:
    void rebuild() override;
    QString keyAt(int row) const override;
    bool startsWithLargest(int column) const override;

private:
    /** Whose it is. */
    struct Owner {
        QString key;
        QString application; ///< empty if it is not one
        QString unit;
        bool ofUser = false;
    };
    struct Row {
        QString key;
        QString name;
        QString icon;
        bool service = false;
        qint64 cpuTime = 0; ///< ms
        qint64 network = 0; ///< bytes
    };
    /** Something that is open, by its unit: "user:" or "system:" and its name. */
    struct Open {
        Owner owner;
        qint64 cpuTime = 0;
        int rounds = 0; ///< since it ended
    };
    static Owner ownerOf(const QString &unit, bool ofUser);
    QHash<QString, Open> readOpen() const;
    void rollNetwork();
    void lookAtOpen();
    void askJournal();
    void add(const UsageJournal::Result &result);
    qint64 withoutBaseline(const QString &unit, qint64 cpuTime) const;
    bool isLess(const Row &a, const Row &b) const;

    Places m_places;
    const AppCatalog *m_catalog;
    bool m_all = false;
    qint64 m_since = 0; ///< µs since 1970
    qint64 m_last = 0; ///< µs since 1970, of the newest one that has been read
    bool m_asking = false;
    bool m_asked = false;
    bool m_due = false;
    QHash<QString, Owner> m_owners;
    QHash<QString, qint64> m_ended; ///< by owner, ms
    QHash<QString, Open> m_open; ///< by unit
    QHash<QString, Open> m_leaving; ///< has ended, and the journal has not told it yet
    QHash<QString, qint64> m_baseline; ///< by unit, what it had already taken when the history was cleared
    QHash<QString, qint64> m_before; ///< by owner, bytes of the previous days
    QHash<QString, qint64> m_today;
    QDate m_day;
    qint64 m_saved = 0; ///< ms since 1970
    bool m_unsaved = false;
    bool m_fresh = false; ///< there is a snapshot that has not been looked at
    QList<Row> m_rows;
};
