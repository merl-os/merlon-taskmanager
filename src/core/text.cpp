#include "text.h"

#include <KLocalizedString>
#include <QLocale>

#include <cmath>

using namespace Qt::StringLiterals;

namespace
{
constexpr double s_mega = 1024.0 * 1024;

QString number(double value, int decimals)
{
    return QLocale().toString(value, 'f', decimals);
}

/** One decimal, unless it would be zero. */
QString brief(double value)
{
    return value < 0.05 ? u"0"_s : number(value, 1);
}
}

QString Text::percent(double fraction, int decimals)
{
    const double value = fraction * 100;
    const bool zero = value < 0.5 * std::pow(10, -decimals);
    return i18nc("@item percentage", "%1%", zero ? u"0"_s : number(value, decimals));
}

QString Text::shortPercent(double fraction)
{
    return u"%1"_s.arg(std::lround(std::min(fraction, 1.0) * 100), 2, 10, u'0');
}

QString Text::kilobytes(qint64 bytes)
{
    return i18nc("@item kilobytes, in a list of processes", "%1 K", count(bytes / 1024));
}

QString Text::count(qint64 number)
{
    return QLocale().toString(number);
}

QString Text::clock(qint64 seconds)
{
    return u"%1:%2:%3"_s.arg(seconds / 3600).arg(seconds / 60 % 60, 2, 10, u'0').arg(seconds % 60, 2, 10, u'0');
}

QString Text::megabytes(qint64 bytes)
{
    return i18nc("@item megabytes", "%1 MB", brief(bytes / s_mega));
}

QString Text::diskRate(double bytes)
{
    return i18nc("@item megabytes per second", "%1 MB/s", brief(bytes / s_mega));
}

QString Text::networkRate(double bytes)
{
    return i18nc("@item megabits per second", "%1 Mbps", brief(bytes * 8 / 1e6));
}

QString Text::size(qint64 bytes, int decimals)
{
    if (bytes >= 1LL << 40) {
        return i18nc("@item terabytes", "%1 TB", number(double(bytes) / (1LL << 40), 1));
    }
    if (bytes >= 1LL << 30) {
        return i18nc("@item gigabytes", "%1 GB", number(double(bytes) / (1LL << 30), decimals));
    }
    if (bytes >= 1LL << 20) {
        return i18nc("@item megabytes", "%1 MB", number(bytes / s_mega, decimals));
    }
    return i18nc("@item kilobytes", "%1 KB", number(bytes / 1024.0, 0));
}

QString Text::rate(double bytes)
{
    if (bytes >= s_mega) {
        return i18nc("@item megabytes per second", "%1 MB/s", number(bytes / s_mega, 1));
    }
    const double kilo = bytes / 1024;
    return i18nc("@item kilobytes per second", "%1 KB/s", kilo < 0.05 ? u"0"_s : number(kilo, kilo < 10 ? 1 : 0));
}

QString Text::bitRate(double bytes)
{
    const double bits = bytes * 8;
    if (bits >= 1e9) {
        return i18nc("@item gigabits per second", "%1 Gbps", number(bits / 1e9, 1));
    }
    if (bits >= 1e6) {
        return i18nc("@item megabits per second", "%1 Mbps", number(bits / 1e6, 1));
    }
    const double kilo = bits / 1e3;
    return i18nc("@item kilobits per second", "%1 Kbps", kilo < 0.05 ? u"0"_s : number(kilo, kilo < 10 ? 1 : 0));
}

std::pair<QString, QString> Text::bitRates(double first, double second)
{
    const double most = std::max(first, second) * 8;
    if (most >= 1e9) {
        return {brief(first * 8 / 1e9), i18nc("@item gigabits per second", "%1 Gbps", brief(second * 8 / 1e9))};
    }
    if (most >= 1e6) {
        return {brief(first * 8 / 1e6), i18nc("@item megabits per second", "%1 Mbps", brief(second * 8 / 1e6))};
    }
    return {brief(first * 8 / 1e3), i18nc("@item kilobits per second", "%1 Kbps", brief(second * 8 / 1e3))};
}

QString Text::frequency(double hertz)
{
    return i18nc("@item gigahertz", "%1 GHz", number(hertz / 1e9, 2));
}

QString Text::uptime(qint64 seconds)
{
    const auto pad = [](qint64 value) {
        return u"%1"_s.arg(value, 2, 10, QChar(u'0'));
    };
    return QString::number(seconds / 86400) + u':' + pad(seconds / 3600 % 24) + u':' + pad(seconds / 60 % 60) + u':' + pad(seconds % 60);
}
