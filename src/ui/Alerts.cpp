#include "ui/Alerts.h"

#include <QCoreApplication>
#include <QMessageBox>

namespace stasis::ui {

void showWarning(const QString &title, const QString &detail)
{
    QMessageBox box(QMessageBox::Warning, title, title);
    box.setInformativeText(detail);
    box.addButton(QCoreApplication::translate("stasis::ui", "好"), QMessageBox::AcceptRole);
    box.exec();
}

} // namespace stasis::ui
