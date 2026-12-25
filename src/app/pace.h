#pragma once

#include <QObject>

/** How often everything is read. */
class Pace : public QObject
{
    Q_OBJECT
    /** ms; 0 while it is paused. */
    Q_PROPERTY(int interval READ interval WRITE setInterval NOTIFY intervalChanged)
    /** Whether what the graphics card consumes is on screen: finding it out takes long, so it is only done then. */
    Q_PROPERTY(bool powerShown MEMBER m_powerShown NOTIFY powerShownChanged)
    /** How much time there is in a graph, in words: "60 seconds". */
    Q_PROPERTY(QString span READ span NOTIFY spanChanged)
public:
    using QObject::QObject;

    int interval() const;
    void setInterval(int milliseconds);
    QString span() const;

Q_SIGNALS:
    void intervalChanged(int milliseconds);
    void spanChanged();
    void powerShownChanged(bool shown);
    /** Read it now. Emitted from QML too, when it is asked for with a key. */
    void refresh();

private:
    int m_interval = 1000;
    int m_moving = 1000; ///< the last one that was not a pause
    bool m_powerShown = true;
};
