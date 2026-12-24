#pragma once

#include "diskhealth.h"
#include "snapshot.h"

#include <QObject>
#include <QVariantList>

/** The last minute of a figure, for a graph. The newest value is the last one. */
class History : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString label MEMBER label NOTIFY changed)
    /** What the top of the graph stands for, such as "100%" or "31.2 GB". */
    Q_PROPERTY(QString ceiling MEMBER ceiling NOTIFY changed)
    /** The current value, for those graphs that have it in their title. */
    Q_PROPERTY(QString current MEMBER current NOTIFY changed)
    Q_PROPERTY(bool hasSecond MEMBER hasSecond CONSTANT)
public:
    static constexpr int Length = 61; ///< sixty intervals

    using QObject::QObject;
    void add(double value, double other = 0);

    QList<double> values;
    /** A second line: what of the first one is the kernel's, or what is sent. */
    QList<double> second;
    double maximum = 1;
    int added = 0; ///< how many there have been, to move the grid along with them
    QString label;
    QString ceiling;
    QString current;
    bool hasSecond = false;
    bool secondDashed = false; ///< and without filling

Q_SIGNALS:
    void changed();
};

/** Something with a place in the list of the "Performance" page. */
class Resource : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString id READ id CONSTANT)
    Q_PROPERTY(Kind kind READ kind CONSTANT)
    Q_PROPERTY(QString title MEMBER title NOTIFY changed)
    /** The one or two lines under the title. */
    Q_PROPERTY(QStringList summary MEMBER summary NOTIFY changed)
    /** Which one it is, at the other end of the title. */
    Q_PROPERTY(QString model MEMBER model NOTIFY changed)
    /** The graph of the list. */
    Q_PROPERTY(History *thumbnail MEMBER thumbnail CONSTANT)
    /** Those of the page: the large one, and those under it. */
    Q_PROPERTY(QList<History *> graphs MEMBER graphs NOTIFY graphsChanged)
    /** Several small ones: processors, or parts of the graphics card. */
    Q_PROPERTY(QList<History *> cells MEMBER cells NOTIFY graphsChanged)
    /** In large type: maps with label, value and, those of a graph with two lines, line. */
    Q_PROPERTY(QVariantList figures MEMBER figures NOTIFY changed)
    /** In small type: maps with label and value. */
    Q_PROPERTY(QVariantList facts MEMBER facts NOTIFY changed)
    /** How memory is divided: maps with label, value and fraction. */
    Q_PROPERTY(QVariantList parts MEMBER parts NOTIFY changed)
public:
    enum Kind {
        Cpu,
        Memory,
        Disk,
        Network,
        Gpu,
    };
    Q_ENUM(Kind)

    Resource(Kind kind, const QString &id, QObject *parent);
    QString id() const;
    Kind kind() const;
    /** Everything on the page, to paste it somewhere. */
    Q_INVOKABLE QString toText() const;

    QString title;
    QStringList summary;
    QString model;
    History *thumbnail;
    QList<History *> graphs;
    QList<History *> cells;
    QVariantList figures;
    QVariantList facts;
    QVariantList parts;

Q_SIGNALS:
    void changed();
    void graphsChanged();

private:
    QString m_id;
    Kind m_kind;
};

/** What the "Performance" page shows, kept up to date with the snapshots. */
class Performance : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QList<Resource *> resources READ resources NOTIFY resourcesChanged)
public:
    using QObject::QObject;

    QList<Resource *> resources() const;
    void setSnapshot(const SnapshotPtr &snapshot);
    void setHealth(const QHash<QString, DiskHealth::State> &disks);

Q_SIGNALS:
    void resourcesChanged();

private:
    Resource *resource(Resource::Kind kind, const QString &id);
    void updateCpu(const CpuSample &cpu);
    void updateMemory(const MemorySample &memory);
    void updateDisk(const DiskSample &disk, int number);
    void updateNetwork(const NetworkSample &network);
    void updateGpu(const GpuSample &gpu, int number);

    QList<Resource *> m_resources;
    QList<Resource *> m_seen;
    QHash<QString, DiskHealth::State> m_health;
};
