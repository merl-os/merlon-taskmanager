#include "pace.h"

#include "performance.h"

#include <KLocalizedString>

#include <cmath>

int Pace::interval() const
{
    return m_interval;
}

void Pace::setInterval(int milliseconds)
{
    if (milliseconds == m_interval) {
        return;
    }
    m_interval = milliseconds;
    Q_EMIT intervalChanged(milliseconds);
    if (milliseconds > 0 && milliseconds != m_moving) {
        m_moving = milliseconds;
        Q_EMIT spanChanged();
    }
}

QString Pace::span() const
{
    const int seconds = int(std::lround((History::Length - 1) * m_moving / 1000.0));
    return seconds < 120 ? i18nc("@label time that there is in a graph", "%1 seconds", seconds)
                         : i18nc("@label time that there is in a graph", "%1 minutes", seconds / 60);
}
