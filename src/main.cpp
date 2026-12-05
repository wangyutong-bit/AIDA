#include "window.h"

#include <QApplication>
#include <QFont>
#include <QIcon>
#include <QStyleHints>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("AIDA"));
    app.setApplicationName(QStringLiteral("AIDA"));
    app.setWindowIcon(QIcon(QStringLiteral(":/aida/aida-caption.png")));
    app.setStyle(QStringLiteral("Fusion"));
    app.setEffectEnabled(Qt::UI_AnimateMenu, false);
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    app.styleHints()->setColorScheme(Qt::ColorScheme::Light);
#endif
    QFont font;
    font.setFamilies({QStringLiteral("Microsoft YaHei UI"), QStringLiteral("Noto Sans CJK SC"),
                      QStringLiteral("Sans Serif")});
    font.setPointSize(10);
    app.setFont(font);
    Window window;
    window.show();
#ifdef Q_OS_WIN
    // Keep the caption transparent and use the executable's rounded tile for the large icon.
    if (const HICON icon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1))) {
        SendMessageW(reinterpret_cast<HWND>(window.winId()), WM_SETICON, ICON_BIG,
                     reinterpret_cast<LPARAM>(icon));
    }
#endif
    return app.exec();
}
