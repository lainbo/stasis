#include "ui/Alerts.h"

#include <QCoreApplication>
#include <QMessageBox>
#include <QPushButton>

namespace stasis::ui {

void showWarning(const QString &title, const QString &detail)
{
    QMessageBox box(QMessageBox::Warning, title, title);
    box.setInformativeText(detail);
    box.addButton(QCoreApplication::translate("stasis::ui", "好"), QMessageBox::AcceptRole);
    box.exec();
}

bool confirm(const QString &title, const QString &detail, const QString &action)
{
    QMessageBox box(QMessageBox::Information, title, title);
    box.setInformativeText(detail);
    QPushButton *actionButton = box.addButton(action, QMessageBox::AcceptRole);
    box.addButton(QCoreApplication::translate("stasis::ui", "取消"), QMessageBox::RejectRole);
    box.setDefaultButton(actionButton);
    box.exec();
    return box.clickedButton() == actionButton;
}

} // namespace stasis::ui
