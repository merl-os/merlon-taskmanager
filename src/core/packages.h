#pragma once

#include <QHash>
#include <QObject>
#include <QStringList>

class QProcess;

/**
 * Who made a program and what it is, which in Windows is written in the program and here is known
 * by the package that installed it. Without rpm nothing is known of any.
 */
class Packages : public QObject
{
    Q_OBJECT
public:
    struct Package {
        QString vendor;
        QString summary;
    };
    explicit Packages(const QString &program = QStringLiteral("rpm"), QObject *parent = nullptr);
    ~Packages() override;

    /** What is not known yet is looked for, and then changed() is emitted. */
    Package of(const QString &file);

Q_SIGNALS:
    void changed();

private:
    void ask();
    void ask(const QStringList &files);

    QString m_program;
    QHash<QString, Package> m_known;
    QStringList m_wanted;
    QList<QStringList> m_batches;
    QProcess *m_process = nullptr;
};
