#pragma once

#include "snapshot.h"

#include <QObject>

#include <memory>

class QMenu;
class QSystemTrayIcon;

/** The icon beside the clock: a meter of the processor, which opens the window. */
class Tray : public QObject
{
    Q_OBJECT
    /** Without it, a window that hides could not be found again. */
    Q_PROPERTY(bool available READ isAvailable NOTIFY availableChanged)
public:
    explicit Tray(QObject *parent = nullptr);
    ~Tray() override;

    bool isAvailable() const;
    void setSnapshot(const SnapshotPtr &snapshot);

    /** @param load from 0 to 1 */
    static QImage picture(double load, int size);

Q_SIGNALS:
    void availableChanged();
    void openRequested();
    void quitRequested();

private:
    std::unique_ptr<QMenu> m_menu;
    std::unique_ptr<QSystemTrayIcon> m_icon;
    int m_level = -1;
};
