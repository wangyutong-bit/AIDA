#include "api_dialog.h"

#include "language.h"

#include "api_editor.h"
#include "combo.h"
#include "ui.h"

#include <QFrame>
#include <QLabel>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

ApiDialog::ApiDialog(VisionClient &vision, QWidget *parent)
    : QDialog(parent), vision_(vision)
{
    setObjectName(QStringLiteral("aiConfigList"));
    setMinimumWidth(480);
    resize(560, 180);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 16, 18, 16);
    layout->setSpacing(10);
    auto *top = new QHBoxLayout;
    auto *title = Ui::text({}, "section");
    top->addWidget(title);
    top->addStretch();
    auto *add = Ui::button({}, top, "aiProfileNew");
    add->setFixedHeight(34);
    layout->addLayout(top);
    connect(add, &QPushButton::clicked, this, [this] { edit(); });

    scroll_ = new QScrollArea(this);
    scroll_->setObjectName(QStringLiteral("aiConfigScroll"));
    scroll_->viewport()->setObjectName(QStringLiteral("aiConfigViewport"));
    scroll_->viewport()->setAutoFillBackground(false);
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setWidgetResizable(true);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(scroll_, 1);
    error_ = Ui::text(vision_.configError(), "aiConfigError");
    error_->setWordWrap(true);
    error_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(error_);
    error_->setVisible(!error_->text().isEmpty());
    Ui::onLanguage(this, [this, title, add] {
        setWindowTitle(L::tr("AI Settings"));
        title->setText(L::tr("Profiles"));
        add->setText(L::tr("New Profile"));
        rebuild();
    });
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
    const auto provider = profile.config.provider == VisionProvider::Compatible
        ? apiName(profile.config.api()) : providerName(profile.config.provider);
    const auto subtitle = profile.config.model.isEmpty()
        ? provider : QStringLiteral("%1  ·  %2").arg(provider, profile.config.model);
    auto *model = Ui::text(subtitle, "aiProfileModel");
    for (auto *label : {name, model}) {
        label->setToolTip(label->text());
        label->setWordWrap(true);
        labels->addWidget(label);
    }
    layout->addLayout(labels, 1);
    if (profile.config.model.isEmpty() && profile.id != vision_.activeProfileId()) {
        auto *setModel = Ui::button(L::tr("Set Model"), layout, "aiProfileSetModel");
        connect(setModel, &QPushButton::clicked, this, [this, profile] { edit(profile); });
    } else if (profile.id == vision_.activeProfileId()) {
        layout->addWidget(Ui::text(L::tr("In Use"), "aiProfileActive"));
    } else {
        auto *enable = Ui::button(L::tr("Enable"), layout, "aiProfileEnable");
        connect(enable, &QPushButton::clicked, this, [this, id = profile.id] {
            finish(vision_.activateProfile(id));
        });
    }
    auto *more = Ui::button(QStringLiteral("…"), layout, "aiProfileMore");
    more->setFixedSize(34, 34);
    more->setAccessibleName(L::tr("Manage %1").arg(profile.name));
    auto *menu = new DropMenu(more);
    menu->addAction(L::tr("Edit"), this, [this, profile] { edit(profile); });
    menu->addAction(L::tr("Delete"), this, [this, profile] { remove(profile); });
    connect(more, &QPushButton::clicked, menu, [more, menu] {
        menu->popup(more->mapToGlobal(QPoint(0, more->height() + 4)));
    });
    return frame;
}

void ApiDialog::rebuild()
{
    const int scroll = scroll_->verticalScrollBar()->value();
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
    if (profiles.isEmpty())
        layout->addWidget(Ui::text(L::tr("No AI profiles yet."), "aiProfileEmpty"));
    scroll_->setWidget(content);
    const int listWidth = width() - this->layout()->contentsMargins().left()
        - this->layout()->contentsMargins().right();
    const int wrappedHeight = layout->heightForWidth(listWidth);
    const int listHeight = wrappedHeight >= 0 ? wrappedHeight : layout->sizeHint().height();
    scroll_->setFixedHeight(qMin(300, listHeight));
    this->layout()->activate();
    resize(width(), sizeHint().height());
    scroll_->verticalScrollBar()->setValue(scroll);
}

void ApiDialog::edit(const VisionProfile &profile)
{
    ApiEditor editor(vision_, profile, this);
    if (editor.exec() == QDialog::Accepted)
        finish({});
}

void ApiDialog::remove(const VisionProfile &profile)
{
    const auto answer = QMessageBox::question(this, L::tr("Delete Profile"),
        L::tr("Delete “%1”?").arg(profile.name), QMessageBox::Yes | QMessageBox::Cancel,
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
