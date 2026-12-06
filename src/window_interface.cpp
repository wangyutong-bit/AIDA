#include "window.h"

#include "welcome.h"

#include <QLabel>
#include <QStackedWidget>

void Window::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    if (!firstShow_)
        return;
    firstShow_ = false;
    if (welcome_) {
        welcome_->start(Welcome::motionEnabled());
        saveInterface();
    }
}

void Window::dismissWelcome()
{
    if (!welcome_)
        return;
    welcome_->finish();
    work_->setCurrentIndex(0);
    work_->removeWidget(welcome_);
    welcome_->deleteLater();
    welcome_ = nullptr;
    tools_->show();
}

void Window::setLanguage(const QString &code)
{
    if (language_.set(code))
        saveInterface();
}

void Window::saveInterface()
{
    const auto error = vision_.saveUi(language_.code(), true);
    configAlert_->setText(error);
    configAlert_->setVisible(!error.isEmpty());
}
