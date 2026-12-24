#pragma once

#include <QColor>
#include <QObject>

/** Light, dark or like the rest of the desktop. */
class Appearance : public QObject
{
    Q_OBJECT
    /** "light", "dark", or anything else to follow the desktop. */
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY themeChanged)
    /**
     * The one that was chosen for the desktop, while the colours are not those of the desktop:
     * they would bring their own. Otherwise it is not valid, because there is nothing to correct.
     */
    Q_PROPERTY(QColor accent READ accent NOTIFY accentChanged)
public:
    explicit Appearance(QObject *parent = nullptr);

    QString theme() const;
    void setTheme(const QString &theme);
    QColor accent() const;

Q_SIGNALS:
    void themeChanged();
    void accentChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void apply();
    QString m_theme;
    QString m_scheme; ///< the one that has been put, empty for that of the desktop
    QColor m_accent;
};
