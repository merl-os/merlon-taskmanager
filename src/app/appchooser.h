#pragma once

#include "startup.h"

#include <QObject>

class QWindow;

/** The dialog of KDE to choose an application, which is also the one of its own "Autostart" page. */
class AppChooser : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    Q_INVOKABLE void open(QWindow *window);

Q_SIGNALS:
    void chosen(const Program &program);
};
