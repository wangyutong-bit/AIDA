#include "window.h"

#include "language.h"

#include "ui.h"

Folder::State Window::visionState() const
{
    return folder_.active() ? folder_.current().state : singleState_;
}

bool Window::waiting() const
{
    return visionState() == Folder::State::Idle || visionState() == Folder::State::Running;
}

bool Window::canAdvance() const
{
    return folder_.index() + 1 < folder_.count()
        && (!frameError_.isEmpty() || (doc().isSaved() && !waiting()));
}

bool Window::canSave() const
{
    return output_.active() && !image_.isNull() && !waiting() && doc().reviewed();
}

bool Window::writeCurrent()
{
    if (!canSave() || doc().isSaved())
        return false;

    QString error;
    if (!output_.save(imagePath_, image_, doc().boxes(), &error)) {
        Ui::notify(this, QMessageBox::Warning, L::tr("Save Failed"), error);
        return false;
    }
    doc().saved();
    return true;
}

void Window::saveCurrent()
{
    if (!canSave() || (!doc().isSaved() && !writeCurrent()))
        return;
    if (canAdvance())
        stepImage(1);
    else
        refresh();
}

void Window::saveEdit()
{
    if (folder_.active() && doc().wasSaved())
        writeCurrent();
    refresh();
}
