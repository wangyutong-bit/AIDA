#include "api_editor.h"

#include "language.h"

#include "combo.h"
#include "ui.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSignalBlocker>

ApiEditor::ApiEditor(VisionClient &vision, const VisionProfile &profile, QWidget *parent)
    : QDialog(parent), vision_(vision), profile_(profile), storedKey_(vision.hasKey(profile.id))
{
    const bool isNew = profile.id.isEmpty();
    setObjectName(QStringLiteral("aiConfigEditor"));
    setMinimumWidth(500);
    auto *form = new QFormLayout(this);
    form->setContentsMargins(18, 16, 18, 16);
    form->setSpacing(10);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    name_ = new QLineEdit(profile.name, this);
    name_->setObjectName(QStringLiteral("visionProfileName"));
    name_->setMaxLength(80);
    form->addRow(L::tr("Profile Name"), name_);

    provider_ = new Combo(this);
    provider_->setObjectName(QStringLiteral("visionProvider"));
    for (const auto item : {VisionProvider::DashScope, VisionProvider::OpenAI, VisionProvider::Gemini,
                            VisionProvider::Anthropic, VisionProvider::OpenRouter, VisionProvider::SiliconFlow,
                            VisionProvider::Compatible})
        provider_->addItem(providerName(item), static_cast<int>(item));
    provider_->setCurrentIndex(provider_->findData(static_cast<int>(profile.config.provider)));
    form->addRow(L::tr("Provider"), provider_);

    const auto config = isNew ? providerDefaults(provider()) : profile.config;
    api_ = new Combo(this);
    api_->setObjectName(QStringLiteral("visionApi"));
    showApi(config.api());
    form->addRow(L::tr("API Format"), api_);

    url_ = new QLineEdit(config.address, this);
    url_->setObjectName(QStringLiteral("visionAddress"));
    form->addRow(L::tr("Endpoint URL"), url_);
    model_ = new QLineEdit(config.model, this);
    model_->setObjectName(QStringLiteral("visionModel"));
    form->addRow(L::tr("Model ID"), model_);
    form->setRowVisible(model_, !isNew || provider() == VisionProvider::Compatible);
    if (!isNew && config.model.isEmpty())
        model_->setFocus();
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
    form->addRow(actions);
    connect(actions, &QDialogButtonBox::accepted, this, &ApiEditor::save);
    connect(actions, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(provider_, &QComboBox::currentIndexChanged, this, [this, form, isNew] {
        const auto config = providerDefaults(provider());
        showApi(config.api());
        url_->setText(config.address);
        model_->setText(config.model);
        if (isNew) {
            form->setRowVisible(model_, provider() == VisionProvider::Compatible);
            form->activate();
            resize(width(), sizeHint().height());
        }
        key_->clear();
        showKeyHint();
    });
    connect(api_, &QComboBox::currentIndexChanged, this, [this] {
        key_->clear();
        showKeyHint();
    });
    connect(url_, &QLineEdit::textChanged, this, &ApiEditor::showKeyHint);
    Ui::onLanguage(this, [this, form, actions, isNew] {
        setWindowTitle(isNew ? L::tr("New Profile") : L::tr("Edit Profile"));
        static_cast<QLabel *>(form->labelForField(name_))->setText(L::tr("Profile Name"));
        static_cast<QLabel *>(form->labelForField(provider_))->setText(L::tr("Provider"));
        static_cast<QLabel *>(form->labelForField(api_))->setText(L::tr("API Format"));
        static_cast<QLabel *>(form->labelForField(url_))->setText(L::tr("Endpoint URL"));
        static_cast<QLabel *>(form->labelForField(model_))->setText(L::tr("Model ID"));
        provider_->setAccessibleName(L::tr("Provider"));
        api_->setAccessibleName(L::tr("API Format"));
        const QSignalBlocker blocked(provider_);
        for (int index = 0; index < provider_->count(); ++index)
            provider_->setItemText(index, providerName(static_cast<VisionProvider>(provider_->itemData(index).toInt())));
        actions->button(QDialogButtonBox::Save)->setText(L::tr("Save"));
        actions->button(QDialogButtonBox::Cancel)->setText(L::tr("Cancel"));
        showKeyHint();
    });
}

VisionProvider ApiEditor::provider() const
{
    return static_cast<VisionProvider>(provider_->currentData().toInt());
}

VisionApi ApiEditor::api() const
{
    return static_cast<VisionApi>(api_->currentData().toInt());
}

void ApiEditor::showApi(VisionApi selected)
{
    const QSignalBlocker blocker(api_);
    api_->clear();
    const bool custom = provider() == VisionProvider::Compatible;
    if (custom) {
        for (const auto format : {VisionApi::OpenAIChat, VisionApi::AnthropicMessages})
            api_->addItem(apiName(format), static_cast<int>(format));
    } else {
        api_->addItem(apiName(selected), static_cast<int>(selected));
    }
    api_->setCurrentIndex(api_->findData(static_cast<int>(selected)));
    api_->setEnabled(custom);
}

void ApiEditor::showKeyHint()
{
    const bool keep = storedKey_ && provider() == profile_.config.provider
        && url_->text().trimmed() == profile_.config.address && api() == profile_.config.api();
    key_->setPlaceholderText(keep ? L::tr("Leave blank to keep the current key") : QString{});
}

void ApiEditor::save()
{
    const auto error = vision_.saveProfile({profile_.id, name_->text(),
        {provider(), url_->text(), model_->text(), api()}}, key_->text());
    if (error.isEmpty()) {
        accept();
    } else {
        error_->setText(error);
        error_->show();
    }
}
