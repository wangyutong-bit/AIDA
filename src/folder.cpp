#include "folder.h"

#include <QCollator>
#include <QDir>
#include <QImageReader>
#include <QLocale>

#include <algorithm>

QStringList Folder::images(const QString &directory)
{
    const auto formats = QImageReader::supportedImageFormats();
    const QDir dir(directory);
    auto files = dir.entryInfoList(QDir::Files | QDir::Readable, QDir::NoSort);
    files.erase(std::remove_if(files.begin(), files.end(), [&formats](const QFileInfo &file) {
        return !formats.contains(file.suffix().toLower().toLatin1());
    }), files.end());

    QCollator collator{QLocale(QLocale::English)};
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(files.begin(), files.end(), [&collator](const QFileInfo &a, const QFileInfo &b) {
        const auto left = a.fileName();
        const auto right = b.fileName();
        const int order = collator.compare(left, right);
        return order == 0 ? left < right : order < 0;
    });

    QStringList paths;
    for (const auto &file : files)
        paths.append(file.absoluteFilePath());
    return paths;
}

QStringList Folder::parseClasses(const QString &text)
{
    static const QRegularExpression name(QStringLiteral("^(?=.*[A-Za-z])[A-Za-z0-9 _-]+$"));
    QStringList labels;
    for (const auto &line : text.split(u'\n')) {
        const auto label = line.trimmed();
        if (label.isEmpty())
            continue;
        if (!name.match(label).hasMatch())
            return {};
        const auto clean = label.simplified();
        if (!labels.contains(clean, Qt::CaseInsensitive))
            labels.append(clean);
    }
    return labels;
}
