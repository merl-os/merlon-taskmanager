#pragma once

#include <QString>

/**
 * What the path of a control group says about its processes. systemd gives each service and
 * each application its own, so it is a better guide than who started whom.
 */
struct ControlGroup {
    enum Manager {
        None, ///< the kernel's own threads
        System,
        User,
    };
    Manager manager = None;
    uint uid = 0; ///< of the user, if it is theirs
    QString slice; ///< the innermost one, such as app.slice
    QString unit; ///< such as NetworkManager.service
    QString path; ///< of the unit, without the groups that it makes inside
    QString application; ///< id of its .desktop file; empty if it is not an application
    bool autostarted = false;

    static ControlGroup parse(const QString &path);
};
