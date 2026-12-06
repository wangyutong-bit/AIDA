#include "api_dialog.h"

#include "api_editor.h"
#include "combo.h"
#include "ui.h"

#include <QFrame>
#include <QLabel>
#include <QScrollArea>
#include <QVBoxLayout>

ApiDialog::ApiDialog(VisionClient &vision, QWidget *parent)
    : QDialog(parent), vision_(vision)
{
    setWindowTitle(QStringLiteral("AI 配置"));
    setObjectName(QStringLiteral("aiConfigList"));
    setMinimumSize(470, 300);
    resize(580, 360);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 16, 18, 16);
    auto *top = new QHBoxLayout;
    top->addStretch();
    auto *add = Ui::button(QStringLiteral("＋ 新建"), top, "aiProfileNew");
    layout->addLayout(top);
    connect(add, &QPushButton::clicked, this, [this] { edit(); });

    scroll_ = new QScrollArea(this);
    scroll_->setObjectName(QStringLiteral("aiConfigScroll"));
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setWidgetResizable(true);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(scroll_, 1);
    error_ = Ui::text(vision_.configError(), "aiConfigError");
    error_->setWordWrap(true);
    error_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(error_);
    error_->setVisible(!error_->text().isEmpty());
    rebuild();
}

QWidget *ApiDialog::row(const VisionProfile &profile)
{
    auto *frame = new QFrame;
    frame->setObjectName(QStringLiteral("aiProfileRow"));
    frame->setProperty("profileId", profile.id);
    auto *layout = new QHBoxLayout(frame);
    layout->setContentsMargins(12, 10, 10, 10);
    auto *labels = new QVBoxLayout;
    labels->setSpacing(3);
    auto *name = Ui::text(profile.name, "aiProfileName");
    auto *model = Ui::text(QStringLiteral("%1  ·  %2").arg(providerName(profile.config.provider),
                                                         profile.config.model), "aiProfileModel");
    for (auto *label : {name, model}) {
        label->setToolTip(label->text());
        label->setWordWrap(true);
        labels->addWidget(label);
    }
    layout->addLayout(labels, 1);
    if (profile.id == vision_.activeProfileId()) {
        layout->addWidget(Ui::text(QStringLiteral("使用中"), "aiProfileActive"));
    } else {
        auto *enable = Ui::button(QStringLiteral("启用"), layout, "aiProfileEnable");
        connect(enable, &QPushButton::clicked, this, [this, id = profile.id] {
            finish(vision_.activateProfile(id));
        });
    }
    auto *more = Ui::button(QStringLiteral("…"), layout, "aiProfileMore");
    more->setAccessibleName(QStringLiteral("管理 %1").arg(profile.name));
    auto *menu = new DropMenu(more);
    menu->addAction(QStringLiteral("编辑"), this, [this, profile] { edit(profile); });
    menu->addAction(QStringLiteral("删除"), this, [this, profile] { remove(profile); });
    connect(more, &QPushButton::clicked, menu, [more, menu] {
        menu->popup(more->mapToGlobal(QPoint(0, more->height() + 4)));
    });
    return frame;
}

void ApiDialog::rebuild()
{
    if (auto *old = scroll_->takeWidget()) {
        old->hide();
        old->deleteLater();
    }
    auto *content = new QWidget;
    content->setObjectName(QStringLiteral("aiConfigRows"));
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 2, 0);
    layout->setSpacing(8);
    const auto profiles = vision_.profiles();
    for (const auto &profile : profiles)
        layout->addWidget(row(profile));
    layout->addStretch();
    scroll_->setWidget(content);
}

void ApiDialog::edit(const VisionProfile &profile)
{
    ApiEditor editor(vision_, profile, this);
    if (editor.exec() == QDialog::Accepted)
        finish({});
}

void ApiDialog::remove(const VisionProfile &profile)
{
    const auto answer = QMessageBox::question(this, QStringLiteral("删除配置"),
        QStringLiteral("删除「%1」？").arg(profile.name), QMessageBox::Yes | QMessageBox::Cancel,
        QMessageBox::Cancel);
    if (answer == QMessageBox::Yes)
        finish(vision_.removeProfile(profile.id));
}

void ApiDialog::finish(const QString &error)
{
    error_->setText(error);
    error_->setVisible(!error.isEmpty());
    if (error.isEmpty())
        rebuild();
}
