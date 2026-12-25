#include "tablemodel.h"

#include <QCollator>

#include <utility>

int TableModel::compareNames(const QString &a, const QString &b)
{
    static const QCollator collator = [] {
        QCollator result;
        result.setCaseSensitivity(Qt::CaseInsensitive);
        result.setNumericMode(true);
        return result;
    }();
    return collator.compare(a, b);
}

void TableModel::setSnapshot(const SnapshotPtr &snapshot)
{
    if (snapshot->brief) {
        return; // nobody sees the table, and there is nothing to put in it
    }
    if (m_frozen) {
        m_pending = snapshot;
        return;
    }
    m_snapshot = snapshot;
    refresh();
}

void TableModel::refresh()
{
    m_stale = !m_active;
    if (!m_active) {
        return;
    }
    rebuild();
    Q_EMIT updated();
    if (!m_selected.isEmpty()) {
        // It may have ended, or be hidden.
        if (selectedRow() < 0) {
            m_selected.clear();
        }
        Q_EMIT selectionChanged();
    }
}

int TableModel::sortColumn() const
{
    return m_sortColumn;
}

bool TableModel::sortDescending() const
{
    return m_sortDescending;
}

void TableModel::sortBy(int column)
{
    setSort(column, column == m_sortColumn ? !m_sortDescending : startsWithLargest(column));
}

void TableModel::setSort(int column, bool descending)
{
    if (column == m_sortColumn && descending == m_sortDescending) {
        return;
    }
    m_sortColumn = column;
    m_sortDescending = descending;
    refresh();
    Q_EMIT sortChanged();
}

QString TableModel::filter() const
{
    return m_filter;
}

void TableModel::setFilter(const QString &filter)
{
    const QString text = filter.trimmed();
    if (text != m_filter) {
        m_filter = text;
        refresh();
        Q_EMIT filterChanged();
    }
}

bool TableModel::matches(const QString &text) const
{
    return m_filter.isEmpty() || text.contains(m_filter, Qt::CaseInsensitive);
}

bool TableModel::isActive() const
{
    return m_active;
}

void TableModel::setActive(bool active)
{
    if (active == m_active) {
        return;
    }
    m_active = active;
    Q_EMIT activeChanged();
    if (m_active && m_stale) {
        refresh();
    }
}

bool TableModel::isFrozen() const
{
    return m_frozen;
}

void TableModel::setFrozen(bool frozen)
{
    if (frozen == m_frozen) {
        return;
    }
    m_frozen = frozen;
    Q_EMIT frozenChanged();
    if (!frozen && m_pending) {
        setSnapshot(std::exchange(m_pending, nullptr));
    }
}

bool TableModel::showsAccountNames() const
{
    return m_accountNames;
}

void TableModel::setAccountNames(bool shown)
{
    if (shown != m_accountNames) {
        m_accountNames = shown;
        refresh();
        Q_EMIT accountNamesChanged();
    }
}

QVariantMap TableModel::totals() const
{
    return {};
}

bool TableModel::canSelect(int) const
{
    return true;
}

bool TableModel::startsWithLargest(int) const
{
    return false;
}

QString TableModel::selectedKey() const
{
    return m_selected;
}

int TableModel::selectedRow() const
{
    for (int row = 0; row < rowCount() && !m_selected.isEmpty(); ++row) {
        if (keyAt(row) == m_selected) {
            return row;
        }
    }
    return -1;
}

void TableModel::select(const QString &key)
{
    if (key != m_selected) {
        m_selected = key;
        Q_EMIT selectionChanged();
    }
}

void TableModel::selectNext(int step)
{
    int row = selectedRow();
    if (row < 0) {
        row = step > 0 ? -1 : rowCount();
    }
    for (row += step; row >= 0 && row < rowCount(); row += step) {
        if (canSelect(row)) {
            select(keyAt(row));
            return;
        }
    }
}
