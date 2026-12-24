#pragma once

#include "performance.h"

#include <QColor>
#include <QPointer>
#include <QQuickPaintedItem>

/** Draws a History like the graphs of Windows: a grid that moves along with the line. */
class Graph : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(History *history READ history WRITE setHistory NOTIFY historyChanged)
    Q_PROPERTY(QColor line MEMBER m_line WRITE setLine NOTIFY styleChanged)
    Q_PROPERTY(QColor grid MEMBER m_grid WRITE setGrid NOTIFY styleChanged)
    Q_PROPERTY(QColor frame MEMBER m_frame WRITE setFrame NOTIFY styleChanged)
    /** Whether it has a grid: the small ones do not. */
    Q_PROPERTY(bool detailed MEMBER m_detailed WRITE setDetailed NOTIFY styleChanged)
    /** Whether to draw the second line, if there is one. */
    Q_PROPERTY(bool secondVisible MEMBER m_secondVisible WRITE setSecondVisible NOTIFY styleChanged)
public:
    explicit Graph(QQuickItem *parent = nullptr);

    History *history() const;
    void setHistory(History *history);
    void setLine(const QColor &color);
    void setGrid(const QColor &color);
    void setFrame(const QColor &color);
    void setDetailed(bool detailed);
    void setSecondVisible(bool visible);

    void paint(QPainter *painter) override;

Q_SIGNALS:
    void historyChanged();
    void styleChanged();

private:
    void restyle();

    QPointer<History> m_history;
    QColor m_line;
    QColor m_grid;
    QColor m_frame;
    bool m_detailed = false;
    bool m_secondVisible = true;
};
