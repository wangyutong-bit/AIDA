#include "api_editor.h"

#include "combo.h"
#include "ui.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>

ApiEditor::ApiEditor(VisionClient &vision, const VisionProfile &profile, QWidget *parent)
    : QDialog(parent), vision_(vision), profile_(profile), storedKey_(vision.hasKey(profile.id))
{
    const bool isNew = profile.id.isEmpty();
    setWindowTitle(isNew ? QStringLiteral("新建配置") : QStringLiteral("编辑配置"));
    setObjectName(QStringLiteral("aiConfigEditor"));
    setMinimumWidth(500);
    auto *form = new QFormLayout(this);
    form->setContentsMargins(18, 16, 18, 16);
    form->setSpacing(10);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    name_ = new QLineEdit(profile.name, this);
    name_->setObjectName(QStringLiteral("visionProfileName"));
    name_->setMaxLength(80);
    form->addRow(QStringLiteral("配置名称"), name_);

    provider_ = new Combo(this);
    provider_->setObjectName(QStringLiteral("visionProvider"));
    provider_->setAccessibleName(QStringLiteral("提供商"));
    for (const auto item : {VisionProvider::DashScope, VisionProvider::OpenAI,
                            VisionProvider::Gemini, VisionProvider::Compatible})
        provider_->addItem(providerName(item), static_cast<int>(item));
    provider_->setCurrentIndex(provider_->findData(static_cast<int>(profile.config.provider)));
    form->addRow(QStringLiteral("提供商"), provider_);

    const auto config = isNew ? providerDefaults(provider()) : profile.config;
    url_ = new QLineEdit(config.address, this);
    url_->setObjectName(QStringLiteral("visionAddress"));
    form->addRow(QStringLiteral("接口 URL"), url_);
    model_ = new QLineEdit(config.model, this);
    model_->setObjectName(QStringLiteral("visionModel"));
    form->addRow(QStringLiteral("模型 ID"), model_);
    key_ = new QLineEdit(this);
    key_->setObjectName(QStringLiteral("visionKey"));
    key_->setEchoMode(QLineEdit::Password);
    key_->setMaxLength(4096);
    form->addRow(QStringLiteral("API Key"), key_);
    error_ = Ui::text({}, "aiConfigError");
    error_->setWordWrap(true);
    error_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    error_->hide();
    form->addRow(error_);

    auto *actions = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    actions->button(QDialogButtonBox::Save)->setText(QStringLiteral("保存"));
    actions->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    form->addRow(actions);
    connect(actions, &QDialogButtonBox::accepted, this, &ApiEditor::save);
    connect(actions, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(provider_, &QComboBox::currentIndexChanged, this, [this] {
        const auto config = providerDefaults(provider());
        url_->setText(config.address);
        model_->setText(config.model);
        key_->clear();
        showKeyHint();
    });
    connect(url_, &QLineEdit::textChanged, this, &ApiEditor::showKeyHint);
    showKeyHint();
}

VisionProvider ApiEditor::provider() const
{
    return static_cast<VisionProvider>(provider_->currentData().toInt());
}

void ApiEditor::showKeyHint()
{
    const bool keep = storedKey_ && provider() == profile_.config.provider
        && url_->text().trimmed() == profile_.config.address;
    key_->setPlaceholderText(keep ? QStringLiteral("留空沿用原密钥") : QString{});
}

void ApiEditor::save()
{
    const auto error = vision_.saveProfile({profile_.id, name_->text(),
        {provider(), url_->text(), model_->text()}}, key_->text());
    if (error.isEmpty()) {
        accept();
    } else {
        error_->setText(error);
        error_->show();
    }
}
