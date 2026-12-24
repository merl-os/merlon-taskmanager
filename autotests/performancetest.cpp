#include "performance.h"

#include <QLocale>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class PerformanceTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QLocale::setDefault(QLocale::c());
    }

    void history()
    {
        History history;
        history.hasSecond = true;
        for (int i = 0; i < 100; ++i) {
            history.add(i, i * 2);
        }
        QCOMPARE(history.values.size(), History::Length);
        QCOMPARE(history.values.last(), 99);
        QCOMPARE(history.values.first(), 99 - History::Length + 1);
        QCOMPARE(history.second.last(), 198);
        QCOMPARE(history.added, 100);
    }

    void resources()
    {
        Performance performance;
        QSignalSpy changed(&performance, &Performance::resourcesChanged);
        performance.setSnapshot(typical());
        QCOMPARE(titles(performance), QStringList({u"CPU"_s, u"Memory"_s, u"Disk 0 (/)"_s, u"Disk 1"_s, u"Ethernet"_s, u"GPU 0"_s}));
        QCOMPARE(changed.size(), 1);
        QSignalSpy redrawn(performance.resources()[0]->graphs[0], &History::changed);
        performance.setSnapshot(typical());
        QCOMPARE(changed.size(), 1);
        QCOMPARE(redrawn.size(), 1);

        const Resource *cpu = performance.resources()[0];
        QCOMPARE(cpu->summary, QStringList{u"25%  3.70 GHz"_s});
        QCOMPARE(cpu->cells.size(), 2);
        QCOMPARE(cpu->cells[1]->values.last(), 0.5);
        QCOMPARE(cpu->graphs[0]->values.size(), 2);
        QCOMPARE(cpu->graphs[0]->second.last(), 0.1);
        QCOMPARE(figure(cpu, u"Threads"_s), u"20"_s);

        const Resource *memory = performance.resources()[1];
        QCOMPARE(memory->summary, QStringList{u"12.0/16.0 GB (75%)"_s});
        double whole = 0;
        for (const QVariant &part : memory->parts) {
            whole += part.toMap()[u"fraction"_s].toDouble();
        }
        QCOMPARE(whole, 1);

        QCOMPARE(performance.resources()[4]->summary, QStringList({u"lan0"_s, u"S: 0.8 R: 8.0 Mbps"_s}));
        QCOMPARE(performance.resources()[5]->cells.size(), int(GpuSample::EngineCount));
    }

    void health()
    {
        Performance performance;
        auto snapshot = std::make_shared<Snapshot>();
        snapshot->interval = 1;
        DiskSample disk;
        disk.device = u"sda"_s;
        snapshot->disks = {disk};
        const auto fact = [&performance]() -> QString {
            for (const QVariant &fact : performance.resources().last()->facts) {
                if (fact.toMap()[u"label"_s] == u"Health:"_s) {
                    return fact.toMap()[u"value"_s].toString();
                }
            }
            return {};
        };
        // Those that say nothing about themselves are not said to be well.
        performance.setHealth({{u"sdb"_s, DiskHealth::Failing}});
        performance.setSnapshot(snapshot);
        QCOMPARE(fact(), QString());
        performance.setHealth({{u"sda"_s, DiskHealth::Good}});
        performance.setSnapshot(snapshot);
        QCOMPARE(fact(), u"Good"_s);
    }

    /** What is unplugged goes away, and what comes back starts again. */
    void unplugged()
    {
        Performance performance;
        performance.setSnapshot(typical());
        const QPointer<Resource> first = performance.resources()[2];
        const QPointer<Resource> second = performance.resources()[3];
        auto later = typical();
        later->disks.removeLast();
        QSignalSpy changed(&performance, &Performance::resourcesChanged);
        performance.setSnapshot(later);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(performance.resources().size(), 5);
        QCOMPARE(performance.resources()[2], first.data());
        QTRY_VERIFY(!second); // not at once: the page may still be showing it
        performance.setSnapshot(typical());
        QCOMPARE(titles(performance)[3], u"Disk 1"_s);
        QCOMPARE(performance.resources()[3]->thumbnail->values.size(), 1);
    }

    void copying()
    {
        Performance performance;
        performance.setSnapshot(typical());
        const QString text = performance.resources()[2]->toText();
        QVERIFY(text.startsWith("Disk 0 (/)\n"_L1));
        QVERIFY(text.contains("Some disk"_L1));
        QVERIFY(text.contains("Capacity:\t"_L1));
    }

private:
    static std::shared_ptr<Snapshot> typical()
    {
        auto snapshot = std::make_shared<Snapshot>();
        snapshot->interval = 1;
        snapshot->cpu.model = u"Some CPU"_s;
        snapshot->cpu.load = {0.25, 0.1};
        snapshot->cpu.cores = {{0, 0}, {0.5, 0.2}};
        snapshot->cpu.frequency = 3.7e9;
        snapshot->cpu.threads = 20;
        snapshot->memory.total = 16LL << 30;
        snapshot->memory.available = 4LL << 30;
        snapshot->memory.free = 1LL << 30;
        DiskSample disk;
        disk.device = u"nvme0n1"_s;
        disk.model = u"Some disk"_s;
        disk.places = QStringList{u"/"_s};
        disk.capacity = 1LL << 40;
        snapshot->disks << disk;
        disk.device = u"sda"_s;
        disk.places.clear();
        snapshot->disks << disk;
        NetworkSample network;
        network.device = u"lan0"_s;
        network.received = 1e6;
        network.sent = 1e5;
        snapshot->networks << network;
        GpuSample gpu;
        gpu.name = u"Some GPU"_s;
        gpu.memory = 8LL << 30;
        snapshot->gpus << gpu;
        return snapshot;
    }
    static QStringList titles(const Performance &performance)
    {
        QStringList result;
        for (const Resource *resource : performance.resources()) {
            result << resource->title;
        }
        return result;
    }
    static QString figure(const Resource *resource, const QString &label)
    {
        for (const QVariant &figure : resource->figures) {
            if (figure.toMap()[u"label"_s] == label) {
                return figure.toMap()[u"value"_s].toString();
            }
        }
        return {};
    }
};

QTEST_GUILESS_MAIN(PerformanceTest)
#include "performancetest.moc"
