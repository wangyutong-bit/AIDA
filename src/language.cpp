#include "language.h"

QString Language::name(const QString &code)
{
    return code == QStringLiteral("zh_CN") ? QStringLiteral("简体中文") : QStringLiteral("English");
}

bool Language::set(const QString &code)
{
    if (code_ == code)
        return true;
    if (code == QStringLiteral("zh_CN")) {
        if (app_.isEmpty() && !app_.load(QStringLiteral(":/i18n/aida_zh_CN.qm")))
            return false;
        if (qt_.isEmpty() && !qt_.load(QStringLiteral(":/i18n/qtbase_zh_CN.qm")))
            return false;
        code_ = code;
        QCoreApplication::installTranslator(&qt_);
        QCoreApplication::installTranslator(&app_);
    } else {
        code_ = QStringLiteral("en");
        QCoreApplication::removeTranslator(&app_);
        QCoreApplication::removeTranslator(&qt_);
    }
    return true;
}

QString Notice::text() const
{
    auto message = source ? L::tr(source) : QString{};
    switch (args.size()) {
    case 1: return message.arg(args[0]);
    case 2: return message.arg(args[0], args[1]);
    default: return message;
    }
}
