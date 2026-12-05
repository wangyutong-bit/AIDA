#include "api_dialog.h"

#include "combo.h"
#include "ui.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QSignalBlocker>

ApiDialog::ApiDialog(VisionClient &vision, QWidget *parent)
    : QDialog(parent), vision_(vision), profiles_(VisionClient::profiles())
{
    setWindowTitle(QStringLiteral("视觉 API"));
    setMinimumWidth(460);
    form_ = new QFormLayout(this);
    form_->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    saved_ = new Combo(this);
    saved_->setObjectName(QStringLiteral("visionProfile"));
    saved_->setAccessibleName(QStringLiteral("配置"));
    saved_->addItem(QStringLiteral("新建配置"), QString{});
    for (const auto &profile : profiles_)
        saved_->addItem(profile.name, profile.id);
    form_->addRow(QStringLiteral("配置"), saved_);

    name_ = new QLineEdit(this);
    name_->setObjectName(QStringLiteral("visionProfileName"));
    name_->setMaxLength(80);
    form_->addRow(QStringLiteral("配置名"), name_);

    provider_ = new Combo(this);
    provider_->setObjectName(QStringLiteral("visionProvider"));
    provider_->setAccessibleName(QStringLiteral("提供商"));
    for (const auto item : {VisionProvider::DashScope, VisionProvider::OpenAI,
                            VisionProvider::Gemini, VisionProvider::Compatible})
        provider_->addItem(providerName(item), static_cast<int>(item));
    form_->addRow(QStringLiteral("提供商"), provider_);

    address_ = new QLineEdit(this);
    address_->setObjectName(QStringLiteral("visionAddress"));
    form_->addRow(QStringLiteral("URL"), address_);
    model_ = new QLineEdit(this);
    model_->setObjectName(QStringLiteral("visionModel"));
    form_->addRow(QStringLiteral("模型 ID"), model_);
    key_ = new QLineEdit(this);
    key_->setObjectName(QStringLiteral("visionKey"));
    key_->setEchoMode(QLineEdit::Password);
    key_->setMaxLength(4096);
    form_->addRow(QStringLiteral("API Key"), key_);

    saved_->setCurrentIndex(qMax(0, saved_->findData(vision_.activeProfileId())));
    auto *actions = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    save_ = actions->button(QDialogButtonBox::Ok);
    save_->setText(QStringLiteral("保存并使用"));
    actions->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    form_->addRow(actions);
    connect(saved_, &QComboBox::currentIndexChanged, this, &ApiDialog::load);
    connect(provider_, &QComboBox::currentIndexChanged, this, &ApiDialog::clearApi);
    connect(address_, &QLineEdit::textChanged, this, &ApiDialog::check);
    connect(model_, &QLineEdit::textChanged, this, &ApiDialog::check);
    connect(actions, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(actions, &QDialogButtonBox::accepted, this, &ApiDialog::save);
    load();
}

VisionProvider ApiDialog::provider() const
{
    return static_cast<VisionProvider>(provider_->currentData().toInt());
}

void ApiDialog::load()
{
    const int index = saved_->currentIndex();
    const QSignalBlocker blocker(provider_);
    if (index > 0) {
        const auto &profile = profiles_.at(index - 1);
        provider_->setCurrentIndex(provider_->findData(static_cast<int>(profile.config.provider)));
        name_->setText(profile.name);
        address_->setText(profile.config.address);
        model_->setText(profile.config.model);
        key_->clear();
    } else {
        provider_->setCurrentIndex(-1);
        name_->clear();
        clearApi();
    }
    check();
    adjustSize();
}

void ApiDialog::clearApi()
{
    address_->clear();
    model_->clear();
    key_->clear();
    check();
    adjustSize();
}

void ApiDialog::check()
{
    const bool chosen = provider_->currentIndex() >= 0;
    for (auto *field : {name_, address_, model_, key_})
        form_->setRowVisible(field, chosen);
    save_->setEnabled(chosen && !address_->text().trimmed().isEmpty() && !model_->text().trimmed().isEmpty());
}

void ApiDialog::save()
{
    const auto error = vision_.saveProfile({saved_->currentData().toString(), name_->text(),
                                         {provider(), address_->text(), model_->text()}}, key_->text());
    if (error.isEmpty())
        accept();
    else
        Ui::notify(this, QMessageBox::Warning, QStringLiteral("视觉 API"), error);
}
