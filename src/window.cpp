#include "window.h"

#include "canvas.h"
#include "combo.h"
#include "ui.h"

#include <QAction>
#include <QApplication>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QShortcut>
#include <QSplitter>
#include <QTimer>
#include <QVBoxLayout>

using Ui::button;
using Ui::notify;
using Ui::text;

Window::Window(const QString &configPath)
    : vision_(nullptr, configPath)
{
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
    toolbar->addWidget(Ui::wordmark());
    toolbar->addSpacing(13);
    auto *open = new MenuButton(QStringLiteral("打开"));
    open->setObjectName(QStringLiteral("openTask"));
    toolbar->addWidget(open);
    auto *openImage = open->menu()->addAction(QStringLiteral("打开图片"));
    auto *openFolder = open->menu()->addAction(QStringLiteral("打开文件夹"));
    openImage->setObjectName(QStringLiteral("openImage"));
    openFolder->setObjectName(QStringLiteral("openFolder"));
    auto *fit = button(QStringLiteral("适合窗口"), toolbar);
    draw_ = button(QStringLiteral("补画框"), toolbar, "drawBox");
    draw_->setCheckable(true);
    previous_ = button(QStringLiteral("上一张"), toolbar, "previousImage");
    next_ = button(QStringLiteral("下一张"), toolbar, "nextImage");
    progress_ = text({}, "imageProgress");
    toolbar->addWidget(progress_);
    savedProgress_ = text({}, "saveProgress");
    toolbar->addWidget(savedProgress_);
    toolbar->addSpacing(8);
    fileInfo_ = text({}, "filename");
    fileInfo_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    toolbar->addWidget(fileInfo_, 1);
    auto *settings = button(QStringLiteral("AI 配置"), toolbar, "visionSettings");
    layout->addWidget(header);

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
    prompt_->setAccessibleName(QStringLiteral("标注指令"));
    prompt_->setMaxLength(500);
    prompt_->setPlaceholderText(QStringLiteral("例如“框出所有车辆”"));
    instructionLabel_ = text(QStringLiteral("标注指令"), "section");
    instructionLabel_->setBuddy(prompt_);
    visionLayout->addWidget(instructionLabel_);
    visionLayout->addWidget(prompt_);
    auto *actions = new QHBoxLayout;
    scan_ = button(QStringLiteral("识别对象"), actions, "suggestObjects");
    generate_ = button(QStringLiteral("生成框"), actions, "primary");
    actions->setStretch(1, 1);
    visionLayout->addLayout(actions);
    visionStatus_ = text({}, "visionStatus");
    visionLayout->addWidget(visionStatus_);
    manual_ = button(QStringLiteral("转为手工审核"), visionLayout, "manualReview");
    visionErrorButton_ = button(QStringLiteral("查看识别错误"), visionLayout, "visionError");
    visionErrorButton_->hide();
    side->addWidget(visionPanel);
    side->addSpacing(5);
    auto *review = new QHBoxLayout;
    review->addWidget(text(QStringLiteral("标注"), "section"), 1);
    count_ = text({}, "annotationCount");
    review->addWidget(count_);
    auto *editMenu = new DropMenu(this);
    editMenu->setObjectName(QStringLiteral("boxMenu"));
    approve_ = editMenu->addAction(QStringLiteral("接受选中框"));
    rename_ = editMenu->addAction(QStringLiteral("修改类别"));
    remove_ = editMenu->addAction(QStringLiteral("删除框"));
    side->addLayout(review);
    suggestions_ = new Combo;
    suggestions_->setObjectName(QStringLiteral("suggestions"));
    suggestions_->setAccessibleName(QStringLiteral("类别筛选"));
    suggestions_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    suggestions_->setMinimumContentsLength(7);
    side->addWidget(suggestions_);
    list_ = new QListWidget;
    list_->setObjectName(QStringLiteral("annotations"));
    list_->setAccessibleName(QStringLiteral("标注列表"));
    list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    side->addWidget(list_, 1);
    list_->setContextMenuPolicy(Qt::CustomContextMenu);
    auto *finish = new QHBoxLayout;
    approveAll_ = button(QStringLiteral("确认全部"), finish, "approveAll");
    save_ = button(QStringLiteral("保存"), finish, "saveImage");
    save_->setShortcut(QKeySequence::Save);
    save_->setToolTip(QStringLiteral("保存当前图片的标注（Ctrl+S）"));
    side->addLayout(finish);
    splitter->addWidget(inspector);
    splitter->setStretchFactor(0, 1);
    splitter->setSizes({837, 320});
    layout->addWidget(splitter, 1);

    connect(openImage, &QAction::triggered, this, [this] { openTask(false); });
    connect(openFolder, &QAction::triggered, this, [this] { openTask(true); });
    connect(previous_, &QPushButton::clicked, this, [this] { stepImage(-1); });
    connect(next_, &QPushButton::clicked, this, [this] { stepImage(1); });
    connect(new QShortcut(QKeySequence::Open, this), &QShortcut::activated, openImage, &QAction::trigger);
    connect(fit, &QPushButton::clicked, canvas_, &Canvas::fit);
    connect(draw_, &QPushButton::toggled, canvas_, &Canvas::setDrawMode);
    connect(new QShortcut(QKeySequence(Qt::Key_B), canvas_, nullptr, nullptr, Qt::WidgetShortcut),
            &QShortcut::activated, draw_, &QPushButton::click);
    connect(settings, &QPushButton::clicked, this, &Window::editApi);
    connect(&vision_, &VisionClient::profileChanged, this, &Window::applyProfile);
    connect(scan_, &QPushButton::clicked, this, [this] { run(VisionAction::Categories); });
    connect(visionErrorButton_, &QPushButton::clicked, this, [this] {
        notify(this, QMessageBox::Warning, QStringLiteral("AI 识别"), visionError_, visionDetails_);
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
    connect(&vision_, &VisionClient::suggestionsReady, this, [this](const QStringList &labels) {
        if (!busy_ || folder_.active())
            return;
        busy_ = false;
        singleState_ = doc().boxes().isEmpty() ? Folder::State::Empty : Folder::State::Ready;
        doc().suggest(labels);
        refresh();
    });
    connect(&vision_, &VisionClient::boxesReady, this, [this](const QVector<Annotation> &predictions) {
        if (folder_.active()) {
            if (folder_.job() >= 0) {
                const bool current = folder_.job() == folder_.index();
                folder_.complete(predictions);
                folderDone(current);
            }
            return;
        }
        if (!busy_)
            return;
        const bool automatic = visionAction_ == VisionAction::AutomaticBoxes;
        busy_ = false;
        singleState_ = predictions.isEmpty() ? Folder::State::Empty : Folder::State::Ready;
        const int added = doc().merge(predictions, requestedCategory_, automatic);
        if (added && !automatic)
            draw_->setChecked(false);
        refresh();
    });
    connect(&vision_, &VisionClient::failed, this, [this](const QString &error, const QString &details) {
        if (folder_.active()) {
            if (folder_.job() >= 0) {
                const bool current = folder_.job() == folder_.index();
                folder_.fail(error, details);
                folderDone(current);
            }
            return;
        }
        if (!busy_)
            return;
        busy_ = false;
        singleState_ = Folder::State::Failed;
        visionError_ = error;
        visionDetails_ = details;
        refresh();
    });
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
        draw_->setChecked(false);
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
    qApp->installEventFilter(this);
    refresh();
    if (!vision_.configError().isEmpty()) {
        QTimer::singleShot(0, this, [this] {
            if (!vision_.configError().isEmpty())
                notify(this, QMessageBox::Warning, QStringLiteral("AI 配置"), vision_.configError());
        });
    }
}
