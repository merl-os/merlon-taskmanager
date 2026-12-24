#pragma once

#include "snapshot.h"

/** Who has a session open, from logind. */
namespace Sessions
{
QList<UserSample> read();
/** The name of anybody, also of those that only exist for a service. The number, if it has none. */
QString userName(uint uid);
/** With the computer, as the network knows them: "ada@laptop". */
QString accountName(const QString &user);
}
