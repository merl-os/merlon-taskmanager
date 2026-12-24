#include "windowlist.h"

#include <QAbstractItemModel>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QUrl>

#include <chrono>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
int role(const QAbstractItemModel *model, const QByteArray &name)
{
    return model->roleNames().key(name, -1);
}
}

WindowList::WindowList(QQmlEngine *engine, QObject *parent)
    : QObject(parent)
{
    if (!QGuiApplication::platformName().startsWith("wayland"_L1) && QGuiApplication::platformName() != "xcb"_L1) {
        return;
    }
    // Through QML, so that it is not needed to build nor to start.
    QQmlComponent component(engine);
    component.setData(
        "import org.kde.taskmanager as Tasks\n"
        "Tasks.TasksModel { groupMode: Tasks.TasksModel.GroupDisabled }",
        QUrl(u"qrc:/windowlist.qml"_s));
    m_model = qobject_cast<QAbstractItemModel *>(component.create());
    if (!m_model) {
        qWarning().noquote() << "The list of windows is not available:" << component.errorString();
        return;
    }
    m_model->setParent(this);
    m_delay.setSingleShot(true);
    m_delay.setInterval(100ms);
    connect(&m_delay, &QTimer::timeout, this, &WindowList::read);
    const auto schedule = [this] {
        if (!m_delay.isActive()) {
            m_delay.start();
        }
    };
    connect(m_model, &QAbstractItemModel::rowsInserted, this, schedule);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, schedule);
    connect(m_model, &QAbstractItemModel::dataChanged, this, schedule);
    connect(m_model, &QAbstractItemModel::modelReset, this, schedule);
    read();
}

bool WindowList::isAvailable() const
{
    return m_available;
}

const WindowsByProcess &WindowList::windows() const
{
    return m_windows;
}

void WindowList::read()
{
    const int pid = role(m_model, "AppPid");
    const int application = role(m_model, "AppId");
    const int isWindow = role(m_model, "IsWindow");
    const int skip = role(m_model, "SkipTaskbar");
    WindowsByProcess windows;
    m_indexes.clear();
    for (int row = 0; row < m_model->rowCount(); ++row) {
        const QModelIndex index = m_model->index(row, 0);
        const qint64 owner = index.data(pid).toLongLong();
        if (!index.data(isWindow).toBool() || index.data(skip).toBool() || owner <= 0) {
            continue;
        }
        windows[owner].append({index.data(Qt::DisplayRole).toString(), index.data(application).toString()});
        m_indexes[owner].append(index);
    }
    lookAtOurs();
    // At least ours is always there once KWin has answered.
    const bool available = m_available || !windows.isEmpty();
    if (windows != m_windows || available != m_available) {
        m_available = available;
        m_windows = windows;
        Q_EMIT changed();
    }
}

void WindowList::lookAtOurs()
{
    const QPersistentModelIndex ours = m_indexes.value(QCoreApplication::applicationPid()).value(0);
    // It is a new one each time that it is shown again. After that, it is up to the user.
    if (ours != m_ours) {
        m_ours = ours;
        placeOurs();
    }
    const bool minimized = ours.isValid() && ours.data(role(m_model, "IsMinimized")).toBool();
    if (minimized != m_minimized) {
        m_minimized = minimized;
        if (minimized) {
            Q_EMIT this->minimized();
        }
    }
}

bool WindowList::isOursAbove() const
{
    return m_ours.isValid() && m_ours.data(role(m_model, "IsKeepAbove")).toBool();
}

void WindowList::placeOurs()
{
    if (m_ours.isValid() && isOursAbove() != m_keepAbove) {
        QMetaObject::invokeMethod(m_model, "requestToggleKeepAbove", Q_ARG(QModelIndex, QModelIndex(m_ours)));
    }
}

bool WindowList::keepsAbove() const
{
    return m_keepAbove;
}

void WindowList::setKeepAbove(bool above)
{
    if (above != m_keepAbove) {
        m_keepAbove = above;
        placeOurs();
        Q_EMIT keepAboveChanged();
    }
}

bool WindowList::activate(const QVariantList &pids)
{
    for (const QVariant &pid : pids) {
        for (const QPersistentModelIndex &index : m_indexes.value(pid.toLongLong())) {
            if (index.isValid()) {
                QMetaObject::invokeMethod(m_model, "requestActivate", Q_ARG(QModelIndex, QModelIndex(index)));
                Q_EMIT switched();
                return true;
            }
        }
    }
    return false;
}
