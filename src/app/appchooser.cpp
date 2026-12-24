#include "appchooser.h"

#include <KOpenWithDialog>
#include <QWindow>

void AppChooser::open(QWindow *window)
{
    auto dialog = new KOpenWithDialog;
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    // Nobody would open one for it when the session starts.
    dialog->hideRunInTerminal();
    connect(dialog, &QDialog::accepted, this, [this, dialog] {
        if (const KService::Ptr service = dialog->service()) {
            Q_EMIT chosen({service->entryPath(), service->name(), service->exec(), service->icon()});
        }
    });
    dialog->winId(); // so that there is a window
    dialog->windowHandle()->setTransientParent(window);
    dialog->setModal(true);
    dialog->show();
}
