#include "app/Application.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Stasis"));
    QApplication::setOrganizationName(QStringLiteral("Stasis"));
    QApplication::setQuitOnLastWindowClosed(false);

    stasis::Application stasis;
    return app.exec();
}
