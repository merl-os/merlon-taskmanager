#pragma once

#include "snapshot.h"

#include <QAbstractListModel>
#include <QSet>
#include <QVariantMap>

/**
 * What the tables of every page have in common: the order, the search, which row is chosen, and
 * telling the view what changes row by row, so that it keeps its place and its delegates.
 *
 * Those that cannot be seen do nothing: they catch up when they are shown.
 */
class TableModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int sortColumn READ sortColumn NOTIFY sortChanged)
    Q_PROPERTY(bool sortDescending READ sortDescending NOTIFY sortChanged)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(bool active READ isActive WRITE setActive NOTIFY activeChanged)
    /** Nothing that comes from outside changes the table meanwhile. */
    Q_PROPERTY(bool frozen READ isFrozen WRITE setFrozen NOTIFY frozenChanged)
    Q_PROPERTY(QString selectedKey READ selectedKey WRITE select NOTIFY selectionChanged)
    Q_PROPERTY(int selectedRow READ selectedRow NOTIFY selectionChanged)
    /** The users by the name of their account: "ada@laptop" and not "Ada Lovelace". */
    Q_PROPERTY(bool accountNames READ showsAccountNames WRITE setAccountNames NOTIFY accountNamesChanged)
    /** What is chosen and what can be done with it. Empty without anything. */
    Q_PROPERTY(QVariantMap selection READ selection NOTIFY selectionChanged)
    /** Of the whole computer, by the name of the column, already written: "12%". */
    Q_PROPERTY(QVariantMap totals READ totals NOTIFY updated)
public:
    using QAbstractListModel::QAbstractListModel;

    virtual void setSnapshot(const SnapshotPtr &snapshot);

    int sortColumn() const;
    bool sortDescending() const;
    QString filter() const;
    void setFilter(const QString &filter);
    bool isActive() const;
    void setActive(bool active);
    bool isFrozen() const;
    void setFrozen(bool frozen);
    bool showsAccountNames() const;
    void setAccountNames(bool shown);
    QString selectedKey() const;
    int selectedRow() const;
    virtual QVariantMap selection() const = 0;
    virtual QVariantMap totals() const;

    /** Like clicking on the header: again on the same column, the other way round. */
    Q_INVOKABLE void sortBy(int column);
    Q_INVOKABLE void setSort(int column, bool descending);
    Q_INVOKABLE void select(const QString &key);
    /** Moves the selection, skipping the headers. */
    Q_INVOKABLE void selectNext(int step);

Q_SIGNALS:
    void sortChanged();
    void filterChanged();
    void activeChanged();
    void frozenChanged();
    void selectionChanged();
    void accountNamesChanged();
    /** The rows have just been made again. */
    void updated();

protected:
    /** Something is different: makes the rows again, now or when they are going to be seen. */
    void refresh();
    virtual void rebuild() = 0;
    virtual QString keyAt(int row) const = 0;
    /** The headers are not. */
    virtual bool canSelect(int row) const;
    /** What is looked for in a column of figures is the largest one. */
    virtual bool startsWithLargest(int column) const;

    bool matches(const QString &text) const;
    static int compareNames(const QString &a, const QString &b);
    template<typename T>
    static int compare(const T &a, const T &b)
    {
        return a < b ? -1 : b < a ? 1 : 0;
    }
    /** Turns the rows that there are into those that there have to be, which have a key. */
    template<typename Row>
    void show(QList<Row> &rows, const QList<Row> &wanted);

    SnapshotPtr m_snapshot;

private:
    SnapshotPtr m_pending; ///< what arrived while frozen
    QString m_selected;
    QString m_filter;
    int m_sortColumn = 0;
    bool m_sortDescending = false;
    bool m_active = true;
    bool m_frozen = false;
    bool m_stale = false;
    bool m_accountNames = false;
};

template<typename Row>
void TableModel::show(QList<Row> &rows, const QList<Row> &wanted)
{
    if (rows.isEmpty() && !wanted.isEmpty()) {
        beginInsertRows({}, 0, wanted.size() - 1);
        rows = wanted;
        endInsertRows();
        return;
    }
    QSet<QString> keys;
    for (const Row &row : wanted) {
        keys.insert(row.key);
    }
    for (int i = rows.size() - 1; i >= 0; --i) {
        if (keys.contains(rows[i].key)) {
            continue;
        }
        int first = i;
        while (first > 0 && !keys.contains(rows[first - 1].key)) {
            --first;
        }
        beginRemoveRows({}, first, i);
        rows.remove(first, i - first + 1);
        endRemoveRows();
        i = first;
    }
    for (int i = 0; i < wanted.size(); ++i) {
        if (i < rows.size() && rows[i].key == wanted[i].key) {
            rows[i] = wanted[i];
            continue;
        }
        int from = i + 1;
        while (from < rows.size() && rows[from].key != wanted[i].key) {
            ++from;
        }
        if (from < rows.size()) {
            beginMoveRows({}, from, from, {}, i);
            rows.move(from, i);
            rows[i] = wanted[i];
            endMoveRows();
        } else {
            beginInsertRows({}, i, i);
            rows.insert(i, wanted[i]);
            endInsertRows();
        }
    }
    if (!rows.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(rows.size() - 1));
    }
}
