#include "nvidia.h"

#include "files.h"

#include <vector>

using namespace Qt::StringLiterals;

namespace
{
// The part of nvml.h that is used here. NVIDIA keeps these functions and structures as they are:
// when something changes, they add another one with a version in its name.
using Result = int;
using Handle = void *;
constexpr Result s_success = 0;
constexpr Result s_insufficientSize = 7;
constexpr unsigned long long s_notAvailable = ~0ULL;

struct Utilization {
    unsigned int gpu;
    unsigned int memory;
};
/** What each part of the card does, in one go. The first ones are 3D, its memory and video, in either direction. */
struct States {
    unsigned int flags;
    struct {
        unsigned int present;
        unsigned int percentage;
        unsigned int increaseThreshold;
        unsigned int decreaseThreshold;
    } parts[8];
};
struct Memory {
    unsigned long long total;
    unsigned long long free;
    unsigned long long used;
};
struct PciInfo {
    char busIdLegacy[16];
    unsigned int domain;
    unsigned int bus;
    unsigned int device;
    unsigned int pciDeviceId;
    unsigned int pciSubSystemId;
    char busId[32];
};
/** The second version does not take for used what the driver keeps for itself. */
struct Memory2 {
    unsigned int version = sizeof(Memory2) | 2 << 24;
    unsigned long long total = 0;
    unsigned long long reserved = 0;
    unsigned long long free = 0;
    unsigned long long used = 0;
};
struct ProcessMemory {
    unsigned int pid;
    unsigned long long used;
    unsigned int gpuInstance;
    unsigned int computeInstance;
};
struct ProcessUtilization {
    unsigned int pid;
    unsigned long long time;
    unsigned int graphics;
    unsigned int memory;
    unsigned int encoder;
    unsigned int decoder;
};

using Init = Result (*)();
using Shutdown = Result (*)();
using DriverVersion = Result (*)(char *, unsigned int);
using Count = Result (*)(unsigned int *);
using HandleByIndex = Result (*)(unsigned int, Handle *);
using Name = Result (*)(Handle, char *, unsigned int);
using Pci = Result (*)(Handle, PciInfo *);
using GetUtilization = Result (*)(Handle, Utilization *);
using GetStates = Result (*)(Handle, States *);
using GetCodec = Result (*)(Handle, unsigned int *, unsigned int *);
using GetMemory = Result (*)(Handle, Memory *);
using GetMemory2 = Result (*)(Handle, Memory2 *);
using GetTemperature = Result (*)(Handle, int, unsigned int *);
using GetPower = Result (*)(Handle, unsigned int *);
using GetProcesses = Result (*)(Handle, unsigned int *, ProcessMemory *);
using GetProcessUtilization = Result (*)(Handle, ProcessUtilization *, unsigned int *, unsigned long long);

struct Api {
    Init init;
    Shutdown shutdown;
    DriverVersion driverVersion;
    Count count;
    HandleByIndex handle;
    Name name;
    Pci pci;
    GetUtilization utilization;
    GetStates states;
    GetCodec encoder;
    GetCodec decoder;
    GetMemory memory;
    GetMemory2 memory2;
    GetTemperature temperature;
    GetPower power;
    GetProcesses graphicsProcesses;
    GetProcesses computeProcesses;
    GetProcessUtilization processUtilization;
} nvml;

double codec(GetCodec function, Handle device)
{
    unsigned int percentage = 0;
    unsigned int period = 0;
    return function && function(device, &percentage, &period) == s_success ? percentage / 100.0 : 0;
}

/** Calls again with more room if there were more entries than expected. */
template<typename Entry, typename Function>
std::vector<Entry> list(Function function)
{
    std::vector<Entry> entries(128);
    for (int attempt = 0; attempt < 3; ++attempt) {
        unsigned int count = entries.size();
        const Result result = function(entries.data(), &count);
        if (result == s_insufficientSize && count > entries.size()) {
            entries.resize(count + 32);
            continue;
        }
        entries.resize(result == s_success ? std::min<size_t>(count, entries.size()) : 0);
        return entries;
    }
    return {};
}
}

Nvidia::Nvidia()
    : m_library(u"nvidia-ml"_s, 1)
{
    // A card that is asleep must stay so, and starting the library may wake it up. In that case
    // it is started later, in read().
}

Nvidia::~Nvidia()
{
    if (m_ready) {
        nvml.shutdown();
    }
}

bool Nvidia::load()
{
    static const bool present = !Files::read(u"/proc/driver/nvidia/version"_s).isEmpty();
    if (m_ready || !present || (!m_library.isLoaded() && !m_library.load())) {
        return m_ready;
    }
    const auto find = [this](auto &function, const char *name) {
        function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(m_library.resolve(name));
        return function != nullptr;
    };
    const bool complete = find(nvml.init, "nvmlInit_v2") && find(nvml.shutdown, "nvmlShutdown") && find(nvml.count, "nvmlDeviceGetCount_v2")
        && find(nvml.handle, "nvmlDeviceGetHandleByIndex_v2") && find(nvml.name, "nvmlDeviceGetName") && find(nvml.pci, "nvmlDeviceGetPciInfo_v3")
        && find(nvml.utilization, "nvmlDeviceGetUtilizationRates") && find(nvml.memory, "nvmlDeviceGetMemoryInfo");
    find(nvml.states, "nvmlDeviceGetDynamicPstatesInfo");
    find(nvml.memory2, "nvmlDeviceGetMemoryInfo_v2");
    find(nvml.driverVersion, "nvmlSystemGetDriverVersion");
    find(nvml.encoder, "nvmlDeviceGetEncoderUtilization");
    find(nvml.decoder, "nvmlDeviceGetDecoderUtilization");
    find(nvml.temperature, "nvmlDeviceGetTemperature");
    find(nvml.power, "nvmlDeviceGetPowerUsage");
    find(nvml.graphicsProcesses, "nvmlDeviceGetGraphicsRunningProcesses_v3");
    find(nvml.computeProcesses, "nvmlDeviceGetComputeRunningProcesses_v3");
    find(nvml.processUtilization, "nvmlDeviceGetProcessUtilization");
    if (!complete || nvml.init() != s_success) {
        return false;
    }
    m_ready = true;

    char text[96] = {};
    const QString driver = nvml.driverVersion && nvml.driverVersion(text, sizeof text) == s_success ? QString::fromUtf8(text) : QString();
    unsigned int count = 0;
    nvml.count(&count);
    for (unsigned int i = 0; i < count; ++i) {
        Card card;
        if (nvml.handle(i, &card.device) != s_success) {
            continue;
        }
        card.sample.driver = driver;
        if (nvml.name(card.device, text, sizeof text) == s_success) {
            card.sample.name = QString::fromUtf8(text);
        }
        PciInfo pci = {};
        if (nvml.pci(card.device, &pci) == s_success) {
            card.sample.location = u"%1:%2.0"_s.arg(pci.bus, 2, 16, QChar(u'0')).arg(pci.device, 2, 16, QChar(u'0'));
            card.power = u"/sys/bus/pci/devices/%1:%2/power/runtime_status"_s.arg(pci.domain, 4, 16, QChar(u'0')).arg(card.sample.location);
        }
        m_cards.append(card);
    }
    return true;
}

void Nvidia::read(Snapshot &snapshot, bool power)
{
    if (!load()) {
        return;
    }
    QHash<qint64, ProcessSample *> processes;
    for (ProcessSample &process : snapshot.processes) {
        processes.insert(process.pid, &process);
    }
    for (Card &card : m_cards) {
        GpuSample gpu = card.sample;
        const int index = snapshot.gpus.size();
        gpu.asleep = Files::line(card.power) == "suspended"_L1;
        if (gpu.asleep) {
            snapshot.gpus.append(gpu);
            continue;
        }
        // It costs half of what asking for each thing does. Asking for those of video is only worth it if there is any.
        States states = {};
        Utilization utilization = {};
        bool video = true;
        if (nvml.states && nvml.states(card.device, &states) == s_success && states.parts[0].present && states.parts[2].present) {
            gpu.engines[GpuSample::Graphics] = states.parts[0].percentage / 100.0;
            gpu.engines[GpuSample::MemoryBus] = states.parts[1].percentage / 100.0;
            video = states.parts[2].percentage > 0;
        } else if (nvml.utilization(card.device, &utilization) == s_success) {
            gpu.engines[GpuSample::Graphics] = utilization.gpu / 100.0;
            gpu.engines[GpuSample::MemoryBus] = utilization.memory / 100.0;
        }
        if (video) {
            gpu.engines[GpuSample::Encoder] = codec(nvml.encoder, card.device);
            gpu.engines[GpuSample::Decoder] = codec(nvml.decoder, card.device);
        }
        Memory memory = {};
        Memory2 memory2;
        if (nvml.memory2 && nvml.memory2(card.device, &memory2) == s_success) {
            gpu.memory = memory2.total;
            gpu.usedMemory = memory2.used;
            card.sample.memory = memory2.total;
        } else if (nvml.memory(card.device, &memory) == s_success) {
            gpu.memory = memory.total;
            gpu.usedMemory = memory.used;
            card.sample.memory = memory.total;
        }
        if (snapshot.brief) {
            snapshot.gpus.append(gpu);
            continue;
        }
        unsigned int value = 0;
        gpu.temperature = nvml.temperature && nvml.temperature(card.device, 0, &value) == s_success ? value : 0;
        card.sample.temperature = gpu.temperature;
        if (power) {
            gpu.power = nvml.power && nvml.power(card.device, &value) == s_success ? value / 1000.0 : 0;
            card.sample.power = gpu.power;
        }

        // The lists of processes do not change much: one in each reading, but for the first ones.
        const GetProcesses lists[] = {nvml.graphicsProcesses, nvml.computeProcesses};
        for (int i = 0; i < 2; ++i) {
            if (lists[i] && (card.readings < 2 || card.readings % 2 == i)) {
                card.memory[i].clear();
                const auto entries = list<ProcessMemory>([&](ProcessMemory *data, unsigned int *count) {
                    return lists[i](card.device, count, data);
                });
                for (const ProcessMemory &entry : entries) {
                    if (entry.used != s_notAvailable) {
                        card.memory[i].insert(entry.pid, entry.used);
                    }
                }
            }
            for (const auto &[pid, used] : std::as_const(card.memory[i]).asKeyValueRange()) {
                if (ProcessSample *process = processes.value(pid)) {
                    // The same process may be in both lists, with the same figure.
                    process->gpuMemory = std::max(process->gpuMemory, used);
                    process->gpuIndex = index;
                }
            }
        }
        ++card.readings;
        const auto uses =
            !nvml.processUtilization ? std::vector<ProcessUtilization>() : list<ProcessUtilization>([&](ProcessUtilization *data, unsigned int *count) {
                return nvml.processUtilization(card.device, data, count, card.lastSeen);
            });
        for (const ProcessUtilization &use : uses) {
            card.lastSeen = std::max(card.lastSeen, use.time);
            ProcessSample *process = processes.value(use.pid);
            const std::pair<unsigned int, int> busiest =
                std::max({std::pair(use.graphics, int(GpuSample::Graphics)), {use.encoder, GpuSample::Encoder}, {use.decoder, GpuSample::Decoder}},
                         [](const auto &a, const auto &b) {
                             return a.first < b.first;
                         });
            // Some entries come with rubbish: over 100 %.
            if (process && busiest.first <= 100 && busiest.first / 100.0 >= process->gpu) {
                process->gpu = busiest.first / 100.0;
                process->gpuEngine = busiest.second;
                process->gpuIndex = index;
            }
        }
        snapshot.gpus.append(gpu);
    }
}
