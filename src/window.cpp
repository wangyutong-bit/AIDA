#include "window.h"

#include "canvas.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSplitter>
#include <QVBoxLayout>

#include <algorithm>

namespace {
const auto windowStyle = R"(
    QWidget { background: #202b2f; color: #e6eeed; }
    QWidget#header, QWidget#inspector { background: #202b2f; }
    QLabel { background: transparent; }
    QLabel#brand { color: #69dfc1; font-size: 23px; font-weight: 800; }
    QLabel#section { font-size: 15px; font-weight: 700; }
    QLabel#muted { color: #a9bdbb; }
    QLabel#status { background: #192326; color: #c5d5d2; padding: 7px 12px; }
    QPushButton, QLineEdit, QComboBox, QListWidget {
        border: 1px solid #425456; border-radius: 4px; background: #263438; padding: 6px 9px;
    }
    QPushButton:hover, QComboBox:hover { border-color: #73b1a7; background: #304244; }
    QPushButton:checked { border-color: #65d6b9; background: #28504b; }
    QPushButton#primary { background: #6cdbbf; border-color: #6cdbbf; color: #092c27; font-weight: 700; }
    QPushButton#primary:hover { background: #8de8cf; }
    QPushButton:disabled, QPushButton#primary:disabled { color: #829492; background: #242f33; border-color: #344245; }
    QLineEdit:focus, QListWidget:focus { border-color: #65d6b9; }
    QListWidget { padding: 3px; outline: 0; }
    QListWidget::item { padding: 6px; border-radius: 3px; }
    QListWidget::item:selected { background: #355853; color: #f1faf8; }
    QSplitter::handle { background: #344547; width: 2px; }
)";

QPushButton *button(const QString &title, QBoxLayout *layout, const char *name = nullptr)
{
    auto *result = new QPushButton(title);
    if (name)
        result->setObjectName(QString::fromLatin1(name));
    layout->addWidget(result);
    return result;
}

QLabel *text(const QString &value, const char *styleName)
{
    auto *label = new QLabel(value);
    label->setObjectName(QString::fromLatin1(styleName));
    label->setTextFormat(Qt::PlainText);
    return label;
}

double overlap(const QRectF &a, const QRectF &b)
{
    const auto intersection = a.intersected(b);
    const double shared = intersection.width() * intersection.height();
    return shared / (a.width() * a.height() + b.width() * b.height() - shared);
}
}

Window::Window()
{
    setWindowTitle(QStringLiteral("AIDA · 图像标注"));
    resize(1160, 760);
    setMinimumSize(900, 620);
    setStyleSheet(QString::fromLatin1(windowStyle));

    auto *root = new QWidget;
    auto *layout = new QVBoxLayout(root);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    setCentralWidget(root);

    auto *header = new QWidget;
    header->setObjectName(QStringLiteral("header"));
    auto *toolbar = new QHBoxLayout(header);
    toolbar->setContentsMargins(16, 10, 16, 10);
    toolbar->addWidget(text(QStringLiteral("AIDA"), "brand"));
    toolbar->addSpacing(12);
    auto *open = button(QStringLiteral("打开图片"), toolbar, "openImage");
    auto *fit = button(QStringLiteral("适合窗口"), toolbar);
    draw_ = button(QStringLiteral("补画框  B"), toolbar, "drawBox");
    draw_->setCheckable(true);
    toolbar->addSpacing(8);
    fileInfo_ = text(QStringLiteral("暂无图片"), "muted");
    toolbar->addWidget(fileInfo_, 1);
    auto *settings = button(QStringLiteral("视觉 API 设置"), toolbar, "visionSettings");
    layout->addWidget(header);

    auto *splitter = new QSplitter;
    splitter->setChildrenCollapsible(false);
    canvas_ = new Canvas;
    splitter->addWidget(canvas_);
    auto *inspector = new QWidget;
    inspector->setObjectName(QStringLiteral("inspector"));
    inspector->setMinimumWidth(335);
    auto *side = new QVBoxLayout(inspector);
    side->setContentsMargins(18, 17, 18, 15);
    side->setSpacing(9);
    side->addWidget(text(QStringLiteral("视觉标注"), "section"));
    modelInfo_ = text({}, "muted");
    side->addWidget(modelInfo_);
    auto *discover = new QHBoxLayout;
    scan_ = button(QStringLiteral("识别图中对象"), discover, "suggestObjects");
    suggestions_ = new QComboBox;
    suggestions_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    suggestions_->setMinimumContentsLength(7);
    suggestions_->addItem(QStringLiteral("对象建议"));
    discover->addWidget(suggestions_, 1);
    side->addLayout(discover);
    prompt_ = new QLineEdit;
    prompt_->setObjectName(QStringLiteral("instruction"));
    prompt_->setAccessibleName(QStringLiteral("标注指令"));
    prompt_->setMaxLength(500);
    prompt_->setPlaceholderText(QStringLiteral("输入指令，例如：框出图中所有人"));
    side->addWidget(prompt_);
    auto *run = new QHBoxLayout;
    generate_ = button(QStringLiteral("生成候选框"), run, "primary");
    cancel_ = button(QStringLiteral("取消请求"), run);
    side->addLayout(run);
    side->addSpacing(9);
    auto *review = new QHBoxLayout;
    review->addWidget(text(QStringLiteral("审核标注"), "section"), 1);
    count_ = text({}, "muted");
    review->addWidget(count_);
    side->addLayout(review);
    list_ = new QListWidget;
    list_->setObjectName(QStringLiteral("annotations"));
    list_->setAccessibleName(QStringLiteral("标注列表"));
    side->addWidget(list_, 1);
    auto *selection = new QHBoxLayout;
    approve_ = button(QStringLiteral("接受选中"), selection, "approve");
    rename_ = button(QStringLiteral("改类别"), selection);
    remove_ = button(QStringLiteral("删除"), selection);
    side->addLayout(selection);
    approveAll_ = button(QStringLiteral("确认全部标注"), side, "approveAll");
    side->addSpacing(6);
    auto *exportRow = new QHBoxLayout;
    yolo_ = button(QStringLiteral("导出 YOLO"), exportRow, "exportYolo");
    coco_ = button(QStringLiteral("导出 COCO"), exportRow, "exportCoco");
    side->addLayout(exportRow);
    splitter->addWidget(inspector);
    splitter->setStretchFactor(0, 1);
    splitter->setSizes({800, 355});
    layout->addWidget(splitter, 1);
    status_ = text({}, "status");
    status_->setWordWrap(true);
    layout->addWidget(status_);

    connect(open, &QPushButton::clicked, this, &Window::openImage);
    connect(new QShortcut(QKeySequence::Open, this), &QShortcut::activated, this, &Window::openImage);
    connect(fit, &QPushButton::clicked, canvas_, &Canvas::fit);
    connect(draw_, &QPushButton::toggled, canvas_, &Canvas::setDrawMode);
    connect(new QShortcut(QKeySequence(Qt::Key_B), canvas_, nullptr, nullptr, Qt::WidgetShortcut),
            &QShortcut::activated, draw_, &QPushButton::click);
    connect(settings, &QPushButton::clicked, this, &Window::configureVision);
    connect(scan_, &QPushButton::clicked, this, [this] { requestVision(true); });
    connect(generate_, &QPushButton::clicked, this, [this] { requestVision(false); });
    connect(prompt_, &QLineEdit::returnPressed, generate_, &QPushButton::click);
    connect(prompt_, &QLineEdit::textChanged, this, [this] {
        generate_->setEnabled(!image_.isNull() && !busy_ && !prompt_->text().trimmed().isEmpty());
    });
    connect(suggestions_, &QComboBox::textActivated, this, [this](const QString &label) {
        if (suggestions_->currentIndex() > 0) {
            prompt_->setText(QStringLiteral("标注出图中所有%1").arg(label));
            prompt_->setFocus();
        }
    });
    connect(cancel_, &QPushButton::clicked, this, [this] {
        vision_.cancel();
        busy_ = false;
        refresh();
        message(QStringLiteral("已停止等待视觉 API 响应。"));
    });
    connect(&vision_, &VisionClient::suggestionsReady, this, [this](const QStringList &labels) {
        busy_ = false;
        suggestions_->clear();
        suggestions_->addItem(QStringLiteral("对象建议"));
        suggestions_->addItems(labels);
        refresh();
        message(labels.isEmpty() ? QStringLiteral("模型没有给出类别建议。你仍可以输入标注指令。")
                                 : QStringLiteral("选择一个建议类别，或直接输入中英文指令。"));
    });
    connect(&vision_, &VisionClient::boxesReady, this, [this](const QVector<Annotation> &predictions) {
        busy_ = false;
        int added = 0;
        for (const Annotation &box : predictions) {
            const bool duplicate = std::any_of(boxes_.cbegin(), boxes_.cend(), [&box](const Annotation &saved) {
                return saved.label.compare(box.label, Qt::CaseInsensitive) == 0
                    && overlap(saved.bounds, box.bounds) >= 0.9;
            });
            if (!duplicate) {
                boxes_.append(box);
                ++added;
            }
        }
        if (added) {
            emptyConfirmed_ = false;
            dirty_ = true;
            selected_ = int(boxes_.size()) - added;
            draw_->setChecked(false);
        }
        refresh();
        if (predictions.isEmpty())
            message(QStringLiteral("模型返回 0 个候选框。请补画漏检目标，或人工确认图中无目标。"));
        else
            message(QStringLiteral("模型返回 %1 个框，新增 %2 个。请人工审核。").arg(predictions.size()).arg(added));
    });
    connect(&vision_, &VisionClient::failed, this, [this](const QString &error) {
        busy_ = false;
        refresh();
        message(error);
    });
    connect(canvas_, &Canvas::selected, this, &Window::select);
    connect(canvas_, &Canvas::boxDrawn, this, &Window::addBox);
    connect(canvas_, &Canvas::boxMoved, this, [this](int index, const QRectF &bounds) {
        if (index >= 0 && index < boxes_.size()) {
            boxes_[index].bounds = bounds;
            dirty_ = true;
            refresh();
        }
    });
    connect(list_, &QListWidget::currentRowChanged, this, &Window::select);
    connect(rename_, &QPushButton::clicked, this, &Window::editLabel);
    connect(remove_, &QPushButton::clicked, this, [this] {
        if (selected_ < 0)
            return;
        boxes_.removeAt(selected_);
        selected_ = qMin(selected_, int(boxes_.size()) - 1);
        dirty_ = true;
        refresh();
    });
    connect(new QShortcut(QKeySequence::Delete, canvas_, nullptr, nullptr, Qt::WidgetShortcut),
            &QShortcut::activated, remove_, &QPushButton::click);
    connect(approve_, &QPushButton::clicked, this, [this] {
        boxes_[selected_].approved = true;
        dirty_ = true;
        refresh();
    });
    connect(approveAll_, &QPushButton::clicked, this, [this] {
        if (boxes_.isEmpty())
            emptyConfirmed_ = true;
        for (Annotation &box : boxes_)
            box.approved = true;
        dirty_ = true;
        refresh();
        message(QStringLiteral("审核已确认，可以导出。"));
    });
    connect(yolo_, &QPushButton::clicked, this, [this] { exportTo(DatasetFormat::Yolo); });
    connect(coco_, &QPushButton::clicked, this, [this] { exportTo(DatasetFormat::Coco); });
    refresh();
    message(QStringLiteral("滚轮缩放 · 中键拖动画布 · 拖动选中框角点调整大小"));
}

bool Window::discardChanges()
{
    return !dirty_ || QMessageBox::question(this, QStringLiteral("未导出的标注"),
        QStringLiteral("当前修改尚未导出。放弃这些修改？"), QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Cancel) == QMessageBox::Discard;
}

void Window::closeEvent(QCloseEvent *event)
{
    if (!discardChanges())
        event->ignore();
}

void Window::openImage()
{
    const QString filename = QFileDialog::getOpenFileName(this, QStringLiteral("打开图片"),
        imagePath_.isEmpty() ? QString{} : QFileInfo(imagePath_).absolutePath(),
        QStringLiteral("图片 (*.png *.jpg *.jpeg *.bmp *.webp);;所有文件 (*)"));
    if (filename.isEmpty())
        return;
    QImageReader reader(filename);
    reader.setAutoTransform(true);
    const QImage decoded = reader.read();
    if (decoded.isNull()) {
        message(QStringLiteral("无法打开图片。%1").arg(reader.errorString()));
        return;
    }
    if (!discardChanges())
        return;
    vision_.cancel();
    busy_ = false;
    imagePath_ = filename;
    image_ = decoded;
    dirty_ = false;
    emptyConfirmed_ = false;
    boxes_.clear();
    selected_ = -1;
    suggestions_->clear();
    suggestions_->addItem(QStringLiteral("对象建议"));
    draw_->setChecked(false);
    canvas_->setImage(image_);
    fileInfo_->setText(QStringLiteral("%1  ·  %2 × %3")
        .arg(QFileInfo(filename).fileName()).arg(image_.width()).arg(image_.height()));
    fileInfo_->setToolTip(filename);
    fileInfo_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    refresh();
    prompt_->setFocus();
    message(QStringLiteral("可直接输入指令，也可以先识别图中对象。调用视觉 API 时会发送当前图片。"));
}

void Window::configureVision()
{
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("阿里云百炼视觉 API"));
    auto *form = new QFormLayout(&dialog);
    auto *notice = text(QStringLiteral("北京地域 · Qwen3-VL-Plus\n点击视觉识别时会向百炼发送当前图片。密钥仅在本次运行中使用。"), "muted");
    notice->setWordWrap(true);
    form->addRow(notice);
    auto *workspace = new QLineEdit(vision_.workspace(), &dialog);
    workspace->setPlaceholderText(QStringLiteral("llm-…"));
    form->addRow(QStringLiteral("业务空间 ID"), workspace);
    auto *key = new QLineEdit(&dialog);
    key->setEchoMode(QLineEdit::Password);
    key->setMaxLength(512);
    form->addRow(QStringLiteral("API Key"), key);
    auto *error = text({}, "muted");
    form->addRow(error);
    auto *actions = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(actions);
    connect(actions, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(actions, &QDialogButtonBox::accepted, &dialog, [&] {
        if (vision_.configure(workspace->text(), key->text()))
            dialog.accept();
        else
            error->setText(QStringLiteral("请检查业务空间 ID 和 API Key。"));
    });
    if (dialog.exec() == QDialog::Accepted) {
        refresh();
        message(QStringLiteral("配置已保存到本次会话。可以调用视觉 API。"));
    }
}

void Window::requestVision(bool suggestions)
{
    if (busy_ || image_.isNull())
        return;
    if (!vision_.configured())
        configureVision();
    if (!vision_.configured())
        return;
    busy_ = true;
    refresh();
    message(suggestions ? QStringLiteral("正在识别图中对象…") : QStringLiteral("正在根据指令定位目标…"));
    if (suggestions)
        vision_.suggest(image_);
    else
        vision_.detect(image_, prompt_->text().trimmed());
}

void Window::select(int index)
{
    selected_ = index;
    refresh();
}

void Window::refresh()
{
    const QSignalBlocker blocker(list_);
    list_->clear();
    int pending = 0;
    for (int i = 0; i < boxes_.size(); ++i) {
        const auto &box = boxes_[i];
        auto *item = new QListWidgetItem(QStringLiteral("%1  %2  ·  %3").arg(i + 1).arg(
            box.label, box.approved ? QStringLiteral("已确认") : QStringLiteral("待审核")), list_);
        item->setForeground(QColor(box.approved ? "#87dcc3" : "#ffd477"));
        if (!box.approved)
            ++pending;
    }
    list_->setCurrentRow(selected_);
    canvas_->setBoxes(boxes_, selected_);
    count_->setText(QStringLiteral("%1 个框 / %2 待审核").arg(boxes_.size()).arg(pending));
    modelInfo_->setText(vision_.configured() ? QStringLiteral("百炼 · Qwen3-VL-Plus")
                                             : QStringLiteral("百炼 · 尚未配置 API"));
    const bool loaded = !image_.isNull();
    draw_->setEnabled(loaded);
    scan_->setEnabled(loaded && !busy_);
    suggestions_->setEnabled(suggestions_->count() > 1);
    generate_->setEnabled(loaded && !busy_ && !prompt_->text().trimmed().isEmpty());
    cancel_->setEnabled(busy_);
    const bool selected = selected_ >= 0;
    rename_->setEnabled(selected);
    remove_->setEnabled(selected);
    approve_->setEnabled(selected && !boxes_.at(selected_).approved);
    approveAll_->setText(boxes_.isEmpty() ? QStringLiteral("确认图中无目标") : QStringLiteral("确认全部标注"));
    approveAll_->setEnabled(loaded && (pending > 0 || (boxes_.isEmpty() && !emptyConfirmed_)));
    const bool reviewed = loaded && !busy_ && (emptyConfirmed_ || (!boxes_.isEmpty() && pending == 0));
    yolo_->setEnabled(reviewed);
    coco_->setEnabled(reviewed);
}

void Window::message(const QString &value) { status_->setText(value); }

void Window::editLabel()
{
    bool accepted = false;
    const auto label = QInputDialog::getText(this, QStringLiteral("修改类别"), QStringLiteral("类别名称"),
        QLineEdit::Normal, boxes_[selected_].label, &accepted).simplified();
    if (accepted && !label.isEmpty()) {
        boxes_[selected_].label = label;
        dirty_ = true;
        refresh();
    }
}

void Window::addBox(const QRectF &bounds)
{
    bool accepted = false;
    const QString initial = selected_ < 0 ? QString{} : boxes_[selected_].label;
    const auto label = QInputDialog::getText(this, QStringLiteral("添加标注"), QStringLiteral("类别名称"),
        QLineEdit::Normal, initial, &accepted).simplified();
    if (!accepted || label.isEmpty())
        return;
    boxes_.append({bounds, label, true});
    selected_ = int(boxes_.size()) - 1;
    emptyConfirmed_ = false;
    dirty_ = true;
    refresh();
}

void Window::exportTo(DatasetFormat format)
{
    const bool yolo = format == DatasetFormat::Yolo;
    const QString parent = QFileDialog::getExistingDirectory(this, QStringLiteral("选择导出位置"),
                                                           QFileInfo(imagePath_).absolutePath());
    if (parent.isEmpty())
        return;
    const QDir output(parent);
    const QString name = QFileInfo(imagePath_).completeBaseName();
    const QString base = name + (yolo ? QStringLiteral("-yolo") : QStringLiteral("-coco"));
    QString path = output.filePath(base);
    for (int suffix = 2; QFileInfo::exists(path); ++suffix)
        path = output.filePath(QStringLiteral("%1-%2").arg(base).arg(suffix));

    QSettings settings;
    auto classes = settings.value(QStringLiteral("dataset/classes")).toStringList();
    auto annotations = boxes_;
    for (Annotation &box : annotations) {
        const int existing = classes.indexOf(QRegularExpression(
            QStringLiteral("^%1$").arg(QRegularExpression::escape(box.label)),
            QRegularExpression::CaseInsensitiveOption));
        if (existing >= 0)
            box.label = classes.at(existing);
        else
            classes.append(box.label);
    }
    QString error;
    if (exportDataset(path, name, image_, annotations, classes, format, &error)) {
        settings.setValue(QStringLiteral("dataset/classes"), classes);
        dirty_ = false;
        message(QStringLiteral("已导出到 %1").arg(QDir::toNativeSeparators(path)));
    } else {
        message(error);
    }
}
