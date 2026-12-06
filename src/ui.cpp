#include "ui.h"

#include <QBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>

QString Ui::style()
{
    return QString::fromLatin1(R"(
        QWidget { background: #ffffff; color: #202133; }
        QWidget#header { border-bottom: 1px solid #dce0e9; }
        QWidget#inspector { background: #fafbfe; }
        QWidget#visionPanel { background: #ffffff; border: 1px solid #dce0e9; border-radius: 10px; }
        QLabel { background: transparent; }
        QLabel#section { font-weight: 700; }
        QLabel#filename, QLabel#annotationCount { color: #595e72; }
        QFrame#aiProfileRow { background: #ffffff; border: 1px solid #dce0e9; border-radius: 9px; }
        QLabel#aiProfileName { font-weight: 700; }
        QLabel#aiProfileModel { color: #595e72; }
        QLabel#aiProfileActive {
            background: #f2ecfc; color: #4b3086; border-radius: 7px; padding: 5px 8px; font-weight: 600;
        }
        QLabel#aiConfigError { color: #a22843; }
        QScrollArea#aiConfigScroll QScrollBar:vertical { width: 9px; background: #f0f1f5; border: none; }
        QScrollArea#aiConfigScroll QScrollBar::handle:vertical { background: #8a88a1; border-radius: 4px; }
        QScrollArea#aiConfigScroll QScrollBar::add-line:vertical,
        QScrollArea#aiConfigScroll QScrollBar::sub-line:vertical { height: 0; }
        QScrollArea#aiConfigScroll QScrollBar::add-page:vertical,
        QScrollArea#aiConfigScroll QScrollBar::sub-page:vertical { background: none; }
        QPushButton, QLineEdit, QComboBox {
            min-height: 18px; border: 1px solid #dce0e9; border-radius: 7px;
            background: #ffffff; padding: 7px 10px;
        }
        QPushButton#openImage { background: #f2ecfc; color: #4b3086; font-weight: 600; }
        QPushButton:hover, QComboBox:hover,
        QPushButton#openImage:hover { border-color: #a68bcf; background: #f7f3fe; }
        QPushButton:pressed, QPushButton#openImage:pressed { background: #ebe2fa; }
        QPushButton:checked { border-color: #6542b4; background: #f2ecfc; color: #4b3086; }
        QPushButton:focus, QPushButton#openImage:focus,
        QLineEdit:focus, QComboBox:focus, QComboBox:on { border-color: #6542b4; }
        QLineEdit { placeholder-text-color: #595e72; }
        QPushButton#primary { background: #6542b4; border-color: #6542b4; color: #ffffff; font-weight: 700; }
        QPushButton#primary:hover { background: #56359e; }
        QPushButton#primary:pressed { background: #482982; }
        QPushButton#primary:focus { border-color: #251346; }
        QPushButton:disabled, QPushButton#primary:disabled {
            color: #707488; background: #f0f1f5; border-color: #e4e6ee;
        }
        QComboBox[aidaCombo="true"] { padding: 7px 30px 7px 10px; min-height: 18px; }
        QComboBox[aidaCombo="true"]::drop-down { width: 29px; border: none; }
        QComboBox[aidaCombo="true"]::down-arrow { image: none; }
        QAbstractItemView#choices, QAbstractItemView#choices QWidget {
            border: none; outline: 0; background: #ffffff;
        }
        QComboBox QAbstractItemView#choices::item {
            padding: 0 28px 0 8px; margin: 0 1px; border-radius: 5px; border: 1px solid transparent;
        }
        QComboBox QAbstractItemView#choices::item:hover { background: #f0f2f7; }
        QComboBox QAbstractItemView#choices::item:selected {
            background: #f1ebfa; color: #351b59;
        }
        QComboBox QAbstractItemView#choices::item:focus {
            border-color: #9679c6;
        }
        QAbstractItemView#choices QScrollBar:vertical { width: 8px; border: none; background: #ffffff; }
        QAbstractItemView#choices QScrollBar::handle:vertical { min-height: 22px; border-radius: 4px; background: #858a9e; }
        QAbstractItemView#choices QScrollBar::add-line:vertical, QAbstractItemView#choices QScrollBar::sub-line:vertical { height: 0; }
        QAbstractItemView#choices QScrollBar::add-page:vertical, QAbstractItemView#choices QScrollBar::sub-page:vertical { background: #ffffff; }
        QPushButton[menuButton="true"] { padding-left: 19px; padding-right: 19px; }
        QPushButton[menuButton="true"]::menu-indicator { image: none; width: 0; }
        QListWidget#annotations { padding: 0; outline: 0; background: transparent; border: none; }
        QListWidget#annotations::item { padding: 6px 8px; border: 1px solid transparent; border-radius: 6px; }
        QListWidget#annotations::item:hover { background: #eef0f7; }
        QListWidget#annotations::item:selected { background: #f2ecfc; color: #351b59; }
        QListWidget#annotations::item:focus { border-color: #6542b4; }
        QListWidget#annotations QScrollBar:vertical {
            width: 10px; margin: 2px 1px; border: none; border-radius: 4px; background: #eef0f6;
        }
        QListWidget#annotations QScrollBar::handle:vertical {
            min-height: 28px; border-radius: 4px; background: #8a88a1;
        }
        QListWidget#annotations QScrollBar::handle:vertical:hover { background: #76569f; }
        QListWidget#annotations QScrollBar::handle:vertical:pressed { background: #6542b4; }
        QListWidget#annotations QScrollBar::add-line:vertical,
        QListWidget#annotations QScrollBar::sub-line:vertical { height: 0; border: none; background: none; }
        QListWidget#annotations QScrollBar::add-page:vertical,
        QListWidget#annotations QScrollBar::sub-page:vertical { background: none; }
        QMenu { padding: 6px; border: 1px solid #cfd3df; border-radius: 9px; background: #ffffff; }
        QMenu::item { padding: 7px 14px; border-radius: 5px; }
        QMenu::item:selected { background: #f1ebfa; color: #351b59; }
        QMenu::item:disabled { color: #707488; }
        QSplitter::handle { background: #dce0e9; }
        QSplitter::handle:hover { background: #a68bcf; }
    )");
}

QWidget *Ui::wordmark()
{
    auto *logo = new QLabel;
    const QPixmap artwork(QStringLiteral(":/aida/aida-wordmark.png"));
    logo->setAccessibleName(QStringLiteral("AIDA"));
    logo->setObjectName(QStringLiteral("wordmark"));
    logo->setPixmap(artwork);
    logo->setScaledContents(true);
    logo->setFixedSize(artwork.size().scaled(76, 24, Qt::KeepAspectRatio));
    return logo;
}

QPushButton *Ui::button(const QString &title, QBoxLayout *layout, const char *name)
{
    auto *button = new QPushButton(title);
    if (name)
        button->setObjectName(QString::fromLatin1(name));
    layout->addWidget(button);
    return button;
}

QLabel *Ui::text(const QString &value, const char *name)
{
    auto *label = new QLabel(value);
    label->setObjectName(QString::fromLatin1(name));
    label->setTextFormat(Qt::PlainText);
    return label;
}

void Ui::notify(QWidget *parent, QMessageBox::Icon icon, const QString &title,
                const QString &detail, const QString &diagnostic)
{
    QMessageBox dialog(icon, title, {}, QMessageBox::Ok, parent);
    dialog.setTextFormat(Qt::PlainText);
    dialog.setText(detail.isEmpty() ? title : detail);
    if (!diagnostic.isEmpty())
        dialog.setDetailedText(diagnostic);
    dialog.button(QMessageBox::Ok)->setText(QStringLiteral("确定"));
    dialog.exec();
}
