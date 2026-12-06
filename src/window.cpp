#include "window.h"

#include "language.h"

#include "canvas.h"
#include "combo.h"
#include "ui.h"
#include "welcome.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QVBoxLayout>

using Ui::button;
using Ui::notify;
using Ui::text;

Window::Window(const QString &configPath)
    : vision_(nullptr, configPath)
{
    language_.set(vision_.language());
    setWindowTitle(QStringLiteral("AIDA"));
    resize(1160, 760);
    setMinimumSize(900, 620);
    setStyleSheet(Ui::style());

    auto *root = new QWidget;
    auto *layout = new QVBoxLayout(root);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    setCentralWidget(root);

    auto *header = new QWidget;
    header->setObjectName(QStringLiteral("header"));
    auto *toolbar = new QHBoxLayout(header);
    toolbar->setContentsMargins(12, 9, 16, 9);
    toolbar->setSpacing(7);
    tools_ = new QWidget(header);
    auto *tools = new QHBoxLayout(tools_);
    tools->setContentsMargins(0, 0, 0, 0);
    tools->setSpacing(7);
    toolbar->addWidget(tools_);
    tools->addWidget(Ui::wordmark());
    tools->addSpacing(13);
    auto *open = new MenuButton(QString{});
    open->setObjectName(QStringLiteral("openTask"));
    open->menu()->setObjectName(QStringLiteral("openMenu"));
    tools->addWidget(open);
    auto *openImage = open->menu()->addAction(QString{});
    auto *openFolder = open->menu()->addAction(QString{});
    openImage->setObjectName(QStringLiteral("openImage"));
    openFolder->setObjectName(QStringLiteral("openFolder"));
    openImage->setIcon(Ui::openIcon(false));
    openFolder->setIcon(Ui::openIcon(true));
    auto *fit = button({}, tools);
    previous_ = button({}, toolbar, "previousImage");
    next_ = button({}, toolbar, "nextImage");
    progress_ = text({}, "imageProgress");
    toolbar->addWidget(progress_);
    savedProgress_ = text({}, "saveProgress");
    toolbar->addWidget(savedProgress_);
    toolbar->addSpacing(8);
    fileInfo_ = text({}, "filename");
    fileInfo_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    toolbar->addWidget(fileInfo_, 1);
    auto *settings = button({}, toolbar, "visionSettings");
    auto *language = new MenuButton(QString{});
    language->setObjectName(QStringLiteral("languageMenu"));
    toolbar->addWidget(language);
    auto *languages = new QActionGroup(language);
    languages->setExclusive(false);
    for (const auto &code : {QStringLiteral("en"), QStringLiteral("zh_CN")}) {
        auto *action = language->menu()->addAction(Language::name(code));
        action->setObjectName(QStringLiteral("language_") + code);
        action->setData(code);
        action->setCheckable(true);
        languages->addAction(action);
    }
    connect(languages, &QActionGroup::triggered, this, [this, languages](QAction *action) {
        setLanguage(action->data().toString());
        for (auto *item : languages->actions())
            item->setChecked(item->data().toString() == language_.code());
    });
    layout->addWidget(header);
    configAlert_ = text(vision_.configError(), "interfaceError");
    configAlert_->setWordWrap(true);
    configAlert_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    configAlert_->setVisible(!configAlert_->text().isEmpty());
    layout->addWidget(configAlert_);

    work_ = new QStackedWidget(root);
    auto *splitter = new QSplitter;
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(3);
    canvas_ = new Canvas;
    splitter->addWidget(canvas_);
    auto *inspector = new QWidget;
    inspector->setObjectName(QStringLiteral("inspector"));
    inspector->setMinimumWidth(282);
    auto *side = new QVBoxLayout(inspector);
    side->setContentsMargins(14, 14, 14, 14);
    side->setSpacing(9);
    auto *visionPanel = new QWidget;
    visionPanel->setObjectName(QStringLiteral("visionPanel"));
    visionPanel->setAttribute(Qt::WA_StyledBackground);
    auto *visionLayout = new QVBoxLayout(visionPanel);
    visionLayout->setContentsMargins(11, 10, 11, 11);
    visionLayout->setSpacing(8);
    prompt_ = new QLineEdit;
    prompt_->setObjectName(QStringLiteral("instruction"));
    prompt_->setMaxLength(500);
    instructionLabel_ = text({}, "section");
    instructionLabel_->setBuddy(prompt_);
    visionLayout->addWidget(instructionLabel_);
    visionLayout->addWidget(prompt_);
    auto *actions = new QHBoxLayout;
    scan_ = button({}, actions, "suggestObjects");
    generate_ = button({}, actions, "primary");
    actions->setStretch(1, 1);
    visionLayout->addLayout(actions);
    visionStatus_ = text({}, "visionStatus");
    visionLayout->addWidget(visionStatus_);
    manual_ = button({}, visionLayout, "manualReview");
    visionErrorButton_ = button({}, visionLayout, "visionError");
    visionErrorButton_->hide();
    side->addWidget(visionPanel);
    side->addSpacing(5);
    auto *review = new QHBoxLayout;
    auto *reviewTitle = text({}, "section");
    review->addWidget(reviewTitle, 1);
    count_ = text({}, "annotationCount");
    review->addWidget(count_);
    auto *editMenu = new DropMenu(this);
    editMenu->setObjectName(QStringLiteral("boxMenu"));
    approve_ = editMenu->addAction(QString{});
    move_ = editMenu->addAction(QString{});
    rename_ = editMenu->addAction(QString{});
    remove_ = editMenu->addAction(QString{});
    side->addLayout(review);
    suggestions_ = new Combo;
    suggestions_->setObjectName(QStringLiteral("suggestions"));
    suggestions_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    suggestions_->setMinimumContentsLength(7);
    side->addWidget(suggestions_);
    list_ = new QListWidget;
    list_->setObjectName(QStringLiteral("annotations"));
    list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    side->addWidget(list_, 1);
    list_->setContextMenuPolicy(Qt::CustomContextMenu);
    auto *finish = new QHBoxLayout;
    approveAll_ = button({}, finish, "approveAll");
    save_ = button({}, finish, "saveImage");
    side->addLayout(finish);
    splitter->addWidget(inspector);
    splitter->setStretchFactor(0, 1);
    splitter->setSizes({837, 320});
    work_->addWidget(splitter);
    if (!vision_.welcomeShown()) {
        welcome_ = new Welcome(openImage, openFolder, work_);
        work_->setCurrentIndex(work_->addWidget(welcome_));
        tools_->hide();
    }
    layout->addWidget(work_, 1);

    connect(openImage, &QAction::triggered, this, [this] { openTask(false); });
    connect(openFolder, &QAction::triggered, this, [this] { openTask(true); });
    connect(previous_, &QPushButton::clicked, this, [this] { stepImage(-1); });
    connect(next_, &QPushButton::clicked, this, [this] { stepImage(1); });
    connect(new QShortcut(QKeySequence::Open, this), &QShortcut::activated, openImage, &QAction::trigger);
    connect(fit, &QPushButton::clicked, canvas_, &Canvas::fit);
    connect(settings, &QPushButton::clicked, this, &Window::editApi);
    connect(&vision_, &VisionClient::profileChanged, this, &Window::applyProfile);
    connect(scan_, &QPushButton::clicked, this, [this] { run(VisionAction::Categories); });
    connect(visionErrorButton_, &QPushButton::clicked, this, [this] {
        notify(this, QMessageBox::Warning, L::tr("AI Detection"), visionError_.text(), visionDetails_);
    });
    connect(generate_, &QPushButton::clicked, this, [this] {
        if (folder_.active()) {
            retryImage();
        } else if (singleState_ == Folder::State::Failed) {
            run(visionAction_);
        } else {
            run(VisionAction::TargetBoxes);
        }
    });
    connect(manual_, &QPushButton::clicked, this, &Window::manual);
    connect(prompt_, &QLineEdit::returnPressed, this, [this] {
        if (!busy_ && generate_->isEnabled())
            run(VisionAction::TargetBoxes);
    });
    connect(prompt_, &QLineEdit::textChanged, this, &Window::syncRun);
    connect(suggestions_, &QComboBox::currentIndexChanged, this, [this] {
        doc().filter(suggestions_->currentData().toString());
        refresh();
    });
    connectVision();
    connect(canvas_, &Canvas::selected, this, &Window::select);
    connect(canvas_, &Canvas::boxDrawn, this, &Window::addBox);
    connect(canvas_, &Canvas::boxMoved, this, [this](int index, const QRectF &bounds) {
        if (folder_.active() && doc().visible(index)) {
            folder_.protect(doc().boxes()[index].bounds);
            folder_.protect(bounds);
        }
        doc().move(index, bounds);
        refresh();
    });
    connect(list_, &QListWidget::currentRowChanged, this, &Window::select);
    const auto openEdit = [this, editMenu](int index, const QPoint &globalPos) {
        if (!doc().visible(index))
            return;
        canvas_->cancelGesture();
        select(index);
        editMenu->popup(globalPos);
    };
    connect(canvas_, &Canvas::editRequested, this, openEdit);
    connect(list_, &QListWidget::customContextMenuRequested, this, [this, openEdit](const QPoint &pos) {
        const auto index = list_->indexAt(pos);
        if (index.isValid())
            openEdit(index.row(), list_->viewport()->mapToGlobal(pos));
    });
    connect(list_, &QListWidget::itemDoubleClicked, this, [this] { editLabel(); });
    connect(move_, &QAction::triggered, canvas_, &Canvas::moveSelected);
    connect(rename_, &QAction::triggered, this, &Window::editLabel);
    connect(remove_, &QAction::triggered, this, [this] {
        if (folder_.active() && doc().selected() >= 0)
            folder_.protect(doc().boxes()[doc().selected()].bounds);
        doc().remove();
        saveEdit();
    });
    connect(new QShortcut(QKeySequence::Delete, canvas_, nullptr, nullptr, Qt::WidgetShortcut),
            &QShortcut::activated, remove_, &QAction::trigger);
    list_->addAction(remove_);
    remove_->setShortcut(QKeySequence::Delete);
    remove_->setShortcutContext(Qt::WidgetShortcut);
    connect(approve_, &QAction::triggered, this, [this] {
        doc().approve();
        refresh();
    });
    connect(approveAll_, &QPushButton::clicked, this, [this] {
        const bool empty = doc().boxes().isEmpty();
        if (empty && waiting())
            return;
        doc().approveVisible();
        if (empty)
            saveEdit();
        else
            refresh();
    });
    connect(save_, &QPushButton::clicked, this, &Window::saveCurrent);
    connect(new QShortcut(QKeySequence::Save, this), &QShortcut::activated, save_, &QPushButton::click);
    qApp->installEventFilter(this);
    Ui::onLanguage(this, [=] {
        open->setText(L::tr("Open"));
        openImage->setText(L::tr("Open Image…"));
        openFolder->setText(L::tr("Open Folder…"));
        fit->setText(L::tr("Fit to Window"));
        previous_->setText(L::tr("Previous"));
        next_->setText(L::tr("Next"));
        settings->setText(L::tr("AI Settings"));
        language->setText(Language::name(language_.code()));
        language->setAccessibleName(L::tr("Language") + QStringLiteral(" · ") + language->text());
        for (auto *action : languages->actions())
            action->setChecked(action->data().toString() == language_.code());
        instructionLabel_->setText(L::tr("Annotation Prompt"));
        prompt_->setAccessibleName(instructionLabel_->text());
        prompt_->setPlaceholderText(L::tr("For example, “Annotate all cars”"));
        scan_->setText(L::tr("Suggest Objects"));
        manual_->setText(L::tr("Switch to Manual Review"));
        visionErrorButton_->setText(L::tr("View Detection Error"));
        reviewTitle->setText(L::tr("Annotations"));
        approve_->setText(L::tr("Accept Box"));
        move_->setText(L::tr("Move Box"));
        rename_->setText(L::tr("Change Class"));
        remove_->setText(L::tr("Delete Box"));
        suggestions_->setAccessibleName(L::tr("Class Filter"));
        list_->setAccessibleName(L::tr("Annotation List"));
        save_->setText(L::tr("Save"));
        save_->setToolTip(L::tr("Save annotations for the current image (Ctrl+S)"));
        const int scroll = list_->verticalScrollBar()->value();
        refresh();
        list_->verticalScrollBar()->setValue(scroll);
    });
}
