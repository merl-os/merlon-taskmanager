#pragma once

#include <QObject>
#include <QPointer>
#include <QQuickWindow>

#include <memory>

class KWindowShadow;

/**
 * What a window without decoration has to do by itself: its shadow, the same as that of
 * PlasmaCenter's decoration, and stopping the table while Ctrl is held, as in Windows.
 */
class WindowFrame : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QQuickWindow *window READ window WRITE setWindow NOTIFY windowChanged)
    Q_PROPERTY(bool shadow READ hasShadow WRITE setShadow NOTIFY shadowChanged)
    Q_PROPERTY(bool controlHeld READ isControlHeld NOTIFY controlHeldChanged)
public:
    explicit WindowFrame(QObject *parent = nullptr);
    ~WindowFrame() override;

    QQuickWindow *window() const;
    void setWindow(QQuickWindow *window);
    bool hasShadow() const;
    void setShadow(bool shadow);
    bool isControlHeld() const;

    bool eventFilter(QObject *watched, QEvent *event) override;

Q_SIGNALS:
    void windowChanged();
    void shadowChanged();
    void controlHeldChanged();

private:
    void updateShadow();
    void setControlHeld(bool held);

    QPointer<QQuickWindow> m_window;
    std::unique_ptr<KWindowShadow> m_current;
    bool m_shadow = true;
    bool m_controlHeld = false;
};
