#pragma once

#include "snapshot.h"

#include <QLibrary>

/**
 * NVIDIA cards, through the library that comes with their driver. It is loaded at run time, so
 * nothing is needed where there is none.
 */
class Nvidia
{
public:
    Nvidia();
    ~Nvidia();
    Q_DISABLE_COPY_MOVE(Nvidia)

    /**
     * Adds the cards to the snapshot, and what each process does with them.
     * @param power also how much they consume, which takes longer than all the rest together.
     * Otherwise it is what they did the last time.
     */
    void read(Snapshot &snapshot, bool power);

private:
    struct Card {
        void *device = nullptr;
        GpuSample sample;
        QString power; ///< file that says whether it is asleep
        unsigned long long lastSeen = 0;
        QHash<qint64, qint64> memory[2]; ///< of each process, for 3D and for calculations
        int readings = 0;
    };
    bool load();

    QLibrary m_library;
    bool m_ready = false;
    QList<Card> m_cards;
};
