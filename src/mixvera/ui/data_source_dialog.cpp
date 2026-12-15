#include "mixvera/ui/data_source_dialog.hpp"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QVBoxLayout>

#include <algorithm>

namespace mixvera::ui {

namespace {

QString describe(const core::DataSource& source)
{
    switch (source.kind) {
    case core::DataSourceKind::File:
        return DataSourceDialog::tr("file");
    case core::DataSourceKind::Http:
        return DataSourceDialog::tr("HTTP");
    case core::DataSourceKind::Literal:
        break;
    }
    return DataSourceDialog::tr("literal");
}

} // namespace

DataSourceDialog::DataSourceDialog(const std::vector<core::DataSource>& sources,
    services::DataSourceService* live, QWidget* parent)
    : QDialog(parent)
    , sources_(sources)
    , service_(live)
{
    setWindowTitle(tr("Data Sources"));
    setMinimumSize(720, 460);
    buildUi();
    refreshList();
    if (!sources_.empty()) {
        list_->setCurrentRow(0);
    }
}

void DataSourceDialog::buildUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(10);

    auto* hint = new QLabel(tr("A title binds a value by writing {{name}} in its text. "
                               "Values refresh on their own interval; a failed fetch keeps "
                               "the last good value and marks it stale."),
        this);
    hint->setObjectName("settingsPageHint");
    hint->setWordWrap(true);
    root->addWidget(hint);

    auto* splitter = new QSplitter(Qt::Horizontal, this);

    auto* left = new QWidget(splitter);
    auto* leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(6);
    list_ = new QListWidget(left);
    list_->setObjectName("dataSourceList");
    leftLayout->addWidget(list_, 1);
    auto* listButtons = new QHBoxLayout;
    listButtons->setSpacing(6);
    add_ = new QPushButton(tr("Add"), left);
    add_->setObjectName("dataSourceAdd");
    remove_ = new QPushButton(tr("Remove"), left);
    remove_->setObjectName("dataSourceRemove");
    listButtons->addWidget(add_);
    listButtons->addWidget(remove_);
    listButtons->addStretch(1);
    leftLayout->addLayout(listButtons);
    splitter->addWidget(left);

    auto* right = new QWidget(splitter);
    auto* form = new QFormLayout(right);
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(9);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    name_ = new QLineEdit(right);
    name_->setObjectName("dataSourceName");
    name_->setToolTip(tr("The name used between braces in a title, for example {{score}}"));
    form->addRow(tr("Name"), name_);
    kind_ = new QComboBox(right);
    kind_->setObjectName("dataSourceKind");
    kind_->addItem(tr("Literal"), QStringLiteral("literal"));
    kind_->addItem(tr("File"), QStringLiteral("file"));
    kind_->addItem(tr("HTTP GET"), QStringLiteral("http"));
    form->addRow(tr("Kind"), kind_);

    auto* sourceRow = new QWidget(right);
    auto* sourceLayout = new QHBoxLayout(sourceRow);
    sourceLayout->setContentsMargins(0, 0, 0, 0);
    sourceLayout->setSpacing(6);
    source_ = new QLineEdit(sourceRow);
    source_->setObjectName("dataSourceValue");
    sourceLayout->addWidget(source_, 1);
    browse_ = new QPushButton(tr("Browse…"), sourceRow);
    browse_->setObjectName("dataSourceBrowse");
    sourceLayout->addWidget(browse_);
    form->addRow(tr("Value"), sourceRow);

    interval_ = new QSpinBox(right);
    interval_->setObjectName("dataSourceInterval");
    interval_->setRange(services::DataSourceService::kMinimumIntervalMs, 3600000);
    interval_->setSingleStep(250);
    interval_->setSuffix(" ms");
    interval_->setToolTip(tr("How often to fetch. The shortest interval is 250 ms."));
    form->addRow(tr("Refresh every"), interval_);

    liveState_ = new QLabel(right);
    liveState_->setObjectName("dataSourceLive");
    liveState_->setWordWrap(true);
    liveState_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    form->addRow(tr("Now"), liveState_);
    splitter->addWidget(right);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 2);
    root->addWidget(splitter, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("OK"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancel"));
    root->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    connect(list_, &QListWidget::currentRowChanged, this, [this](int row) {
        storeSelection();
        current_ = row;
        loadSelection();
    });
    connect(kind_, &QComboBox::currentIndexChanged, this, [this](int) {
        // A file source gets a browse button; an HTTP or literal value does not.
        browse_->setVisible(kind_->currentData().toString() == QLatin1String("file"));
        storeSelection();
    });
    connect(browse_, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Choose Value File"),
            QString(), tr("Text files (*.txt);;All files (*)"));
        if (!path.isEmpty()) {
            source_->setText(path);
            storeSelection();
        }
    });
    connect(add_, &QPushButton::clicked, this, &DataSourceDialog::addSource);
    connect(remove_, &QPushButton::clicked, this, &DataSourceDialog::removeSource);
    connect(name_, &QLineEdit::editingFinished, this, [this] {
        storeSelection();
        refreshList();
    });
    connect(source_, &QLineEdit::editingFinished, this, &DataSourceDialog::storeSelection);
    connect(interval_, &QSpinBox::valueChanged, this, [this](int) { storeSelection(); });

    if (service_) {
        connect(service_, &services::DataSourceService::valuesChanged, this,
            &DataSourceDialog::updateLive);
    }
}

void DataSourceDialog::refreshList()
{
    const int keep = list_->currentRow();
    list_->blockSignals(true);
    list_->clear();
    for (const auto& source : sources_) {
        const QString label = QStringLiteral("{{%1}}  ·  %2")
                                  .arg(QString::fromStdString(source.name), describe(source));
        auto* item = new QListWidgetItem(label, list_);
        if (!source.enabled) {
            item->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
        }
    }
    list_->blockSignals(false);
    if (keep >= 0 && keep < list_->count()) {
        list_->setCurrentRow(keep);
    }
    const bool hasSelection = list_->currentRow() >= 0;
    remove_->setEnabled(hasSelection);
    name_->setEnabled(hasSelection);
    kind_->setEnabled(hasSelection);
    source_->setEnabled(hasSelection);
    interval_->setEnabled(hasSelection);
    updateLive();
}

void DataSourceDialog::loadSelection()
{
    const bool valid = current_ >= 0 && current_ < static_cast<int>(sources_.size());
    if (!valid) {
        name_->clear();
        source_->clear();
        liveState_->clear();
        return;
    }
    const core::DataSource& source = sources_[static_cast<std::size_t>(current_)];
    name_->setText(QString::fromStdString(source.name));
    kind_->setCurrentIndex(
        std::max(0, kind_->findData(QString::fromLatin1(core::dataSourceKindKey(source.kind)))));
    source_->setText(QString::fromStdString(source.source));
    interval_->setValue(std::max(source.intervalMs, services::DataSourceService::kMinimumIntervalMs));
    browse_->setVisible(kind_->currentData().toString() == QLatin1String("file"));
    updateLive();
}

void DataSourceDialog::storeSelection()
{
    if (current_ < 0 || current_ >= static_cast<int>(sources_.size())) {
        return;
    }
    core::DataSource& source = sources_[static_cast<std::size_t>(current_)];
    const QString name = name_->text().trimmed();
    if (!name.isEmpty()) {
        source.name = name.toStdString();
    }
    source.kind = core::dataSourceKindFromKey(kind_->currentData().toString().toStdString());
    source.source = source_->text().trimmed().toStdString();
    source.intervalMs = std::max(interval_->value(), services::DataSourceService::kMinimumIntervalMs);
}

void DataSourceDialog::updateLive()
{
    if (!liveState_) {
        return;
    }
    if (!service_ || current_ < 0 || current_ >= static_cast<int>(sources_.size())) {
        liveState_->setText(tr("No live value yet."));
        return;
    }
    const QString name = QString::fromStdString(sources_[static_cast<std::size_t>(current_)].name);
    const QHash<QString, QString> values = service_->values();
    const QString error = service_->errorFor(name);
    if (service_->staleNames().contains(name)) {
        liveState_->setText(tr("Stale — showing the last good value “%1” (%2)")
                .arg(values.value(name), error));
    } else if (!error.isEmpty()) {
        liveState_->setText(error);
    } else if (values.contains(name)) {
        liveState_->setText(values.value(name));
    } else {
        liveState_->setText(tr("No live value yet."));
    }
}

void DataSourceDialog::addSource()
{
    core::DataSource source;
    source.name = "value";
    // Keep names unique so a title never binds to the wrong source.
    int suffix = 2;
    const auto taken = [this](const std::string& name) {
        return std::any_of(sources_.begin(), sources_.end(),
            [&](const core::DataSource& entry) { return entry.name == name; });
    };
    while (taken(source.name)) {
        source.name = "value" + std::to_string(suffix++);
    }
    source.kind = core::DataSourceKind::Literal;
    source.intervalMs = 1000;
    sources_.push_back(source);
    refreshList();
    list_->setCurrentRow(static_cast<int>(sources_.size()) - 1);
}

void DataSourceDialog::removeSource()
{
    if (current_ < 0 || current_ >= static_cast<int>(sources_.size())) {
        return;
    }
    sources_.erase(sources_.begin() + current_);
    current_ = -1;
    refreshList();
    if (!sources_.empty()) {
        list_->setCurrentRow(0);
    }
}

} // namespace mixvera::ui
