#include "welcome.h"

#include "combo.h"
#include "language.h"
#include "ui.h"

#include <QFontDatabase>
#include <QGraphicsOpacityEffect>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPropertyAnimation>
#include <QSequentialAnimationGroup>
#include <QVBoxLayout>

Welcome::Welcome(QAction *openImage, QAction *openFolder, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("welcome"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(21);
    layout->addStretch(4);

    auto *title = new QWidget(this);
    auto *line = new QHBoxLayout(title);
    line->setContentsMargins(0, 0, 0, 0);
    auto font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    font.setPointSize(48);
    font.setWeight(QFont::Normal);
    auto *hello = Ui::text(QStringLiteral("hello"), "welcomeTitle");
    hello->setFont(font);
    hello->setAccessibleName(QStringLiteral("hello AIDA"));
    line->setSpacing(QFontMetrics(font).horizontalAdvance(u' '));
    line->addWidget(hello, 0, Qt::AlignVCenter);
    auto *mark = Ui::wordmark(QSize(184, 49));
    mark->setObjectName(QStringLiteral("welcomeWordmark"));
    mark->setAccessibleName({});
    line->addWidget(mark, 0, Qt::AlignVCenter);
    layout->addWidget(title, 0, Qt::AlignHCenter);

    open_ = new MenuButton(QString{});
    open_->setObjectName(QStringLiteral("welcomeOpen"));
    open_->setFixedSize(132, 40);
    open_->sampleWelcomeBackdrop();
    open_->menu()->setObjectName(QStringLiteral("openMenu"));
    open_->menu()->setMinimumWidth(166);
    open_->menu()->addAction(openImage);
    open_->menu()->addAction(openFolder);
    layout->addWidget(open_, 0, Qt::AlignHCenter);
    layout->addStretch(6);
    Ui::onLanguage(this, [this] { open_->setText(L::tr("Open")); });

    hello_ = new QGraphicsOpacityEffect(hello);
    hello->setGraphicsEffect(hello_);
    wordmark_ = new QGraphicsOpacityEffect(mark);
    mark->setGraphicsEffect(wordmark_);
    motion_ = new QSequentialAnimationGroup(this);
    for (auto *effect : {hello_, wordmark_}) {
        auto *fade = new QPropertyAnimation(effect, "opacity");
        fade->setDuration(750);
        fade->setStartValue(0.0);
        fade->setEndValue(1.0);
        fade->setEasingCurve(QEasingCurve::OutCubic);
        motion_->addAnimation(fade);
    }
    finish();
}

bool Welcome::motionEnabled()
{
    return Glass::motionEnabled();
}

void Welcome::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    Glass::paintWelcomeBackdrop(painter, rect(), QRectF(open_->geometry()).center());
}

void Welcome::start(bool animate)
{
    if (!animate) {
        finish();
        return;
    }
    hello_->setOpacity(0);
    wordmark_->setOpacity(0);
    motion_->start();
}

void Welcome::finish()
{
    motion_->stop();
    hello_->setOpacity(1);
    wordmark_->setOpacity(1);
}
