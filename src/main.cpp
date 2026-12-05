#include "window.h"

#include <QApplication>
#include <QFont>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("AIDA"));
    app.setApplicationName(QStringLiteral("AIDA"));
    app.setStyle(QStringLiteral("Fusion"));
    QFont font;
    font.setFamilies({QStringLiteral("Microsoft YaHei UI"), QStringLiteral("Noto Sans CJK SC"),
                      QStringLiteral("Sans Serif")});
    font.setPointSize(10);
    app.setFont(font);
    Window window;
    window.show();
    return app.exec();
}
