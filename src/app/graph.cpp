#include "graph.h"

#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>

namespace
{
/** From here up, the grid has all of its lines. */
constexpr QSizeF s_full(360, 110);
}

Graph::Graph(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
}

History *Graph::history() const
{
    return m_history;
}

void Graph::setHistory(History *history)
{
    if (history == m_history) {
        return;
    }
    if (m_history) {
        m_history->disconnect(this);
    }
    m_history = history;
    if (history) {
        connect(history, &History::changed, this, [this] {
            update();
        });
    }
    update();
    Q_EMIT historyChanged();
}

void Graph::restyle()
{
    update();
    Q_EMIT styleChanged();
}

void Graph::setLine(const QColor &color)
{
    m_line = color;
    restyle();
}

void Graph::setGrid(const QColor &color)
{
    m_grid = color;
    restyle();
}

void Graph::setFrame(const QColor &color)
{
    m_frame = color;
    restyle();
}

void Graph::setDetailed(bool detailed)
{
    m_detailed = detailed;
    restyle();
}

void Graph::setSecondVisible(bool visible)
{
    m_secondVisible = visible;
    restyle();
}

void Graph::paint(QPainter *painter)
{
    // Lines exactly one pixel wide, also with a fractional scale.
    const qreal scale = window() ? window()->effectiveDevicePixelRatio() : 1;
    const qreal pixel = std::max(1.0, std::round(scale)) / scale;
    const QRectF area = QRectF(0, 0, width(), height()).adjusted(pixel / 2, pixel / 2, -pixel / 2, -pixel / 2);
    const qreal step = area.width() / (History::Length - 1);

    if (m_detailed) {
        const int rows = area.height() < s_full.height() ? 5 : 10;
        const int every = area.width() < s_full.width() ? 8 : 4; // values between two vertical lines
        painter->setRenderHint(QPainter::Antialiasing, false);
        painter->setPen(QPen(m_grid, pixel));
        for (int row = 1; row < rows; ++row) {
            const qreal y = area.top() + area.height() * row / rows;
            painter->drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
        }
        const int shift = m_history ? m_history->added % every : 0;
        for (qreal x = area.right() - shift * step; x > area.left(); x -= every * step) {
            painter->drawLine(QPointF(x, area.top()), QPointF(x, area.bottom()));
        }
    }

    painter->setRenderHint(QPainter::Antialiasing);
    painter->setClipRect(area);
    const auto trace = [&](const QList<double> &values) {
        QPolygonF points;
        for (qsizetype i = 0; i < values.size(); ++i) {
            const double fraction = m_history->maximum > 0 ? std::clamp(values[i] / m_history->maximum, 0.0, 1.0) : 0;
            points << QPointF(area.right() - (values.size() - 1 - i) * step, area.bottom() - fraction * area.height());
        }
        return points;
    };
    const auto draw = [&](const QPolygonF &points, qreal opacity, Qt::PenStyle style, bool filled) {
        if (points.size() < 2) {
            return;
        }
        if (filled) {
            QPolygonF shape = points;
            shape << QPointF(points.last().x(), area.bottom()) << QPointF(points.first().x(), area.bottom());
            QColor color = m_line;
            color.setAlphaF(opacity);
            painter->setPen(Qt::NoPen);
            painter->setBrush(color);
            painter->drawPolygon(shape);
        }
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(m_line, pixel, style, Qt::FlatCap, Qt::RoundJoin));
        painter->drawPolyline(points);
    };
    if (m_history) {
        draw(trace(m_history->values), 0.24, Qt::SolidLine, true);
        if (m_history->hasSecond && m_secondVisible) {
            draw(trace(m_history->second), 0.30, m_history->secondDashed ? Qt::DashLine : Qt::SolidLine, !m_history->secondDashed);
        }
    }
    painter->setClipping(false);

    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setPen(QPen(m_frame, pixel));
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(area);
}
