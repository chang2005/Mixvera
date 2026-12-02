#include "mixvera/ui/multicorder_dialog.hpp"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace mixvera::ui {

MultiCorderDialog::MultiCorderDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("MultiCorder"));
    resize(560, 480);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);

    auto* hint = new QLabel(tr("Record several inputs at once. Every checked input writes its "
                               "own H.264 file at the project resolution."),
        this);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    inputs_ = new QListWidget(this);
    inputs_->setObjectName("multiCorderInputs");
    layout->addWidget(inputs_, 1);

    auto* selectRow = new QHBoxLayout;
    auto* all = new QPushButton(tr("Select All"), this);
    auto* none = new QPushButton(tr("Select None"), this);
    selectRow->addWidget(all);
    selectRow->addWidget(none);
    selectRow->addStretch();
    layout->addLayout(selectRow);

    auto* folderRow = new QHBoxLayout;
    folder_ = new QLineEdit(this);
    folder_->setPlaceholderText(tr("Output folder"));
    auto* browse = new QPushButton(tr("Browse…"), this);
    folderRow->addWidget(folder_, 1);
    folderRow->addWidget(browse);
    layout->addWidget(new QLabel(tr("Folder"), this));
    layout->addLayout(folderRow);

    status_ = new QLabel(this);
    status_->setWordWrap(true);
    layout->addWidget(status_);

    auto* buttons = new QHBoxLayout;
    start_ = new QPushButton(tr("Start Recording"), this);
    start_->setObjectName("primaryButton");
    stop_ = new QPushButton(tr("Stop"), this);
    stop_->setEnabled(false);
    auto* close = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->addWidget(start_);
    buttons->addWidget(stop_);
    buttons->addStretch();
    buttons->addWidget(close);
    layout->addLayout(buttons);

    connect(all, &QPushButton::clicked, this, [this] {
        for (int row = 0; row < inputs_->count(); ++row) {
            inputs_->item(row)->setCheckState(Qt::Checked);
        }
    });
    connect(none, &QPushButton::clicked, this, [this] {
        for (int row = 0; row < inputs_->count(); ++row) {
            inputs_->item(row)->setCheckState(Qt::Unchecked);
        }
    });
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getExistingDirectory(this, tr("MultiCorder Folder"),
            folder_->text());
        if (!path.isEmpty()) {
            folder_->setText(path);
        }
    });
    connect(close, &QDialogButtonBox::rejected, this, &QDialog::close);
    connect(start_, &QPushButton::clicked, this, [this] {
        if (selectedIds().isEmpty()) {
            status_->setText(tr("Select at least one input."));
            return;
        }
        if (folder_->text().trimmed().isEmpty()) {
            status_->setText(tr("Choose an output folder."));
            return;
        }
        emit startRequested(selectedIds(), folder_->text().trimmed());
    });
    connect(stop_, &QPushButton::clicked, this, [this] { emit stopRequested(); });
}

void MultiCorderDialog::setInputs(const std::vector<core::InputDescriptor>& inputs)
{
    const QStringList checked = selectedIds();
    inputs_->clear();
    for (const auto& input : inputs) {
        if (input.isScene()) {
            continue;
        }
        auto* item = new QListWidgetItem(QString::fromStdString(input.name), inputs_);
        item->setData(Qt::UserRole, QString::fromStdString(input.id));
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(checked.isEmpty() || checked.contains(QString::fromStdString(input.id))
                ? Qt::Checked
                : Qt::Unchecked);
    }
}

void MultiCorderDialog::setFolder(const QString& folder)
{
    if (folder_->text().isEmpty()) {
        folder_->setText(folder);
    }
}

void MultiCorderDialog::setRunning(bool running, const QString& status)
{
    running_ = running;
    start_->setEnabled(!running);
    stop_->setEnabled(running);
    inputs_->setEnabled(!running);
    if (!status.isEmpty()) {
        status_->setText(status);
    }
}

QStringList MultiCorderDialog::selectedIds() const
{
    QStringList ids;
    for (int row = 0; row < inputs_->count(); ++row) {
        const auto* item = inputs_->item(row);
        if (item->checkState() == Qt::Checked) {
            ids.append(item->data(Qt::UserRole).toString());
        }
    }
    return ids;
}

} // namespace mixvera::ui
