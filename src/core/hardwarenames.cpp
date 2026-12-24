#include "hardwarenames.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDBusVariant>

#include <libudev.h>

using namespace Qt::StringLiterals;

namespace
{
struct Udev {
    udev *context = udev_new();
    ~Udev()
    {
        udev_unref(context);
    }
};

class Device
{
public:
    Device(const char *subsystem, const QByteArray &name)
        : m_device(udev_device_new_from_subsystem_sysname(m_udev.context, subsystem, name.constData()))
    {
    }
    ~Device()
    {
        udev_device_unref(m_device);
    }
    Q_DISABLE_COPY_MOVE(Device)

    QString value(const QByteArray &key) const
    {
        return m_device ? QString::fromUtf8(udev_device_get_property_value(m_device, key.constData())) : QString();
    }

private:
    Udev m_udev;
    udev_device *m_device;
};

constexpr auto s_networkManager = "org.freedesktop.NetworkManager"_L1;

QVariant property(const QString &path, const QString &interface, const QString &name)
{
    auto message = QDBusMessage::createMethodCall(s_networkManager, path, u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
    message << interface << name;
    const QDBusReply<QDBusVariant> reply = QDBusConnection::systemBus().call(message, QDBus::Block, 500);
    return reply.isValid() ? reply.value().variant() : QVariant();
}

void describeWifi(NetworkSample &network)
{
    auto message = QDBusMessage::createMethodCall(s_networkManager, u"/org/freedesktop/NetworkManager"_s, s_networkManager, u"GetDeviceByIpIface"_s);
    message << network.device;
    const QDBusReply<QDBusObjectPath> device = QDBusConnection::systemBus().call(message, QDBus::Block, 500);
    if (!device.isValid()) {
        return;
    }
    const QString wireless = u"org.freedesktop.NetworkManager.Device.Wireless"_s;
    const QString point = property(device.value().path(), wireless, u"ActiveAccessPoint"_s).value<QDBusObjectPath>().path();
    network.speed = property(device.value().path(), wireless, u"Bitrate"_s).toDouble() * 1000; // in kbit/s
    if (point.size() > 1) {
        const QString accessPoint = u"org.freedesktop.NetworkManager.AccessPoint"_s;
        network.ssid = QString::fromUtf8(property(point, accessPoint, u"Ssid"_s).toByteArray());
        network.signal = property(point, accessPoint, u"Strength"_s).toInt();
    }
}
}

void HardwareNames::describeMemory(MemorySample &memory)
{
    const Device firmware("dmi", "id");
    memory.banks = firmware.value("MEMORY_ARRAY_NUM_DEVICES").toInt();
    for (int i = 0; i < std::max(memory.banks, 1); ++i) {
        const QByteArray prefix = "MEMORY_DEVICE_" + QByteArray::number(i) + '_';
        const qint64 size = firmware.value(prefix + "SIZE").toLongLong();
        if (size == 0) {
            continue;
        }
        ++memory.usedBanks;
        memory.installed += size;
        memory.type = firmware.value(prefix + "TYPE");
        memory.formFactor = firmware.value(prefix + "FORM_FACTOR");
        const int speed = firmware.value(prefix + "CONFIGURED_SPEED_MTS").toInt();
        memory.speed = speed > 0 ? speed : firmware.value(prefix + "SPEED_MTS").toInt();
    }
}

void HardwareNames::describeNetwork(NetworkSample &network)
{
    const Device adapter("net", network.device.toUtf8());
    network.adapter = adapter.value("ID_MODEL_FROM_DATABASE");
    if (network.adapter.isEmpty()) {
        network.adapter = adapter.value("ID_MODEL").replace(u'_', u' ');
    }
    if (network.kind == NetworkSample::Wifi) {
        describeWifi(network);
    }
}

void HardwareNames::describeDisk(DiskSample &disk)
{
    const QString model = Device("block", disk.device.toUtf8()).value("ID_MODEL").replace(u'_', u' ').trimmed();
    if (model.size() > disk.model.size()) {
        disk.model = model;
    }
}
