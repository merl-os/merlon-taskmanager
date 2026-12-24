#include "tray.h"

#include "text.h"

#include <KLocalizedString>
#include <QMenu>
#include <QPainter>
#include <QSystemTrayIcon>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace
{
constexpr int s_steps = 10;
}

Tray::Tray(QObject *parent)
    : QObject(parent)
{
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        return;
    }
    m_menu = std::make_unique<QMenu>();
    connect(m_menu->addAction(i18nc("@action:inmenu the window, from the icon beside the clock", "Open")), &QAction::triggered, this, &Tray::openRequested);
    connect(m_menu->addAction(i18nc("@action:inmenu the program, from the icon beside the clock", "Close")), &QAction::triggered, this, &Tray::quitRequested);
    m_icon = std::make_unique<QSystemTrayIcon>();
    m_icon->setContextMenu(m_menu.get());
    connect(m_icon.get(), &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason != QSystemTrayIcon::Context) {
            Q_EMIT openRequested();
        }
    });
}

Tray::~Tray() = default;

bool Tray::isAvailable() const
{
    return m_icon != nullptr;
}

QImage Tray::picture(double load, int size)
{
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    const double unit = size / 16.0;
    const QRectF frame(4 * unit, 1 * unit, 8 * unit, 14 * unit);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0x1f, 0x2a, 0x33));
    painter.drawRoundedRect(frame, 1.5 * unit, 1.5 * unit);
    const QRectF inside = frame.adjusted(1.5 * unit, 1.5 * unit, -1.5 * unit, -1.5 * unit);
    QRectF bar = inside;
    bar.setTop(inside.bottom() - inside.height() * std::clamp(load, 0.0, 1.0));
    painter.setBrush(QColor(0x4c, 0xc2, 0xe8));
    painter.drawRect(bar);
    return image;
}

void Tray::setSnapshot(const SnapshotPtr &snapshot)
{
    if (!m_icon) {
        return;
    }
    // Each change is sent to the panel, so only those that can be seen.
    const int level = int(std::ceil(snapshot->cpu.load.total * s_steps));
    if (level != m_level) {
        m_level = level;
        QIcon icon;
        for (const int size : {16, 22, 32, 48}) {
            icon.addPixmap(QPixmap::fromImage(picture(double(level) / s_steps, size)));
        }
        m_icon->setIcon(icon);
        m_icon->show();
    }
    const double memory = snapshot->memory.total > 0 ? double(snapshot->memory.used()) / snapshot->memory.total : 0;
    const QString text =
        i18nc("@info:tooltip of the icon beside the clock", "CPU %1\nMemory %2", Text::percent(snapshot->cpu.load.total), Text::percent(memory));
    if (text != m_icon->toolTip()) {
        m_icon->setToolTip(text);
    }
}
