#pragma once

#include "snapshot.h"

/** What udev and NetworkManager know about the hardware and /sys does not say. */
namespace HardwareNames
{
void describeMemory(MemorySample &memory);
void describeNetwork(NetworkSample &network);
/** The kernel cuts the name of the SATA ones short. */
void describeDisk(DiskSample &disk);
}
