#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QPersistentModelIndex>
#include <QTimer>

class QAbstractItemModel;
class QQmlEngine;

struct WindowInfo {
    QString title;
    QString application; ///< id of its .desktop file
    bool operator==(const WindowInfo &) const = default;
};
using WindowsByProcess = QHash<qint64, QList<WindowInfo>>;

/**
 * The windows that are open, from the model of Plasma's own taskbar. KWin only tells it to
 * programs whose .desktop file asks for it, so it may not be available().
 */
class WindowList : public QObject
{
    Q_OBJECT
    /** Our own one over all the others. It is done by KWin, as from the menu of the window. */
    Q_PROPERTY(bool keepAbove READ keepsAbove WRITE setKeepAbove NOTIFY keepAboveChanged)
public:
    explicit WindowList(QQmlEngine *engine, QObject *parent = nullptr);

    bool isAvailable() const;
    const WindowsByProcess &windows() const;
    /** Brings to the front the first window of any of these processes. */
    Q_INVOKABLE bool activate(const QVariantList &pids);
    bool keepsAbove() const;
    /** Whether it is already so. */
    bool isOursAbove() const;
    void setKeepAbove(bool above);

Q_SIGNALS:
    void changed();
    void keepAboveChanged();
    /** It has taken the user to another window. */
    void switched();
    /** Our own one, from wherever it is done. */
    void minimized();

private:
    void read();
    void lookAtOurs();
    void placeOurs();

    QAbstractItemModel *m_model = nullptr;
    QHash<qint64, QList<QPersistentModelIndex>> m_indexes;
    WindowsByProcess m_windows;
    QTimer m_delay;
    bool m_available = false;
    bool m_keepAbove = false;
    bool m_minimized = false;
    QPersistentModelIndex m_ours; ///< the one that has already been put in its place
};
