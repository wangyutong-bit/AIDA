#pragma once

#include <QCoreApplication>
#include <QStringList>
#include <QTranslator>

class L {
    Q_DECLARE_TR_FUNCTIONS(L)
};

class Language {
public:
    static QString name(const QString &code);
    bool set(const QString &code);
    const QString &code() const { return code_; }

private:
    QString code_ = QStringLiteral("en");
    QTranslator app_;
    QTranslator qt_;
};

struct Notice {
    const char *source = nullptr;
    QStringList args;

    bool isEmpty() const { return !source; }
    QString text() const;
};
