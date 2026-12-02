#include "mixvera/ui/playlist_dialog.hpp"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>

namespace mixvera::ui {

namespace {

QString durationLabel(int milliseconds)
{
    const double seconds = milliseconds / 1000.0;
    return QString::number(seconds, 'g', 3);
}

} // namespace

PlaylistDialog::PlaylistDialog(const std::vector<core::InputDescriptor>& inputs,
    const core::Playlist& playlist, QWidget* parent)
    : QDialog(parent)
    , inputs_(inputs)
    , playlist_(playlist)
{
    setWindowTitle(tr("PlayList"));
    setMinimumSize(720, 520);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    auto* hint = new QLabel(tr("Play inputs in order. Each item has its own duration and "
                               "transition; Manual mode waits for Next."),
        this);
    hint->setWordWrap(true);
    root->addWidget(hint);

    auto* lists = new QHBoxLayout;
    lists->setSpacing(10);

    auto* availableBox = new QGroupBox(tr("Available Inputs"), this);
    auto* availableLayout = new QVBoxLayout(availableBox);
    available_ = new QListWidget(availableBox);
    available_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    availableLayout->addWidget(available_);
    lists->addWidget(availableBox, 1);

    auto* middle = new QVBoxLayout;
    middle->addStretch();
    add_ = new QPushButton(tr("Add →"), this);
    middle->addWidget(add_);
    remove_ = new QPushButton(tr("← Remove"), this);
    middle->addWidget(remove_);
    up_ = new QPushButton(tr("Move Up"), this);
    middle->addWidget(up_);
    down_ = new QPushButton(tr("Move Down"), this);
    middle->addWidget(down_);
    clear_ = new QPushButton(tr("Clear"), this);
    middle->addWidget(clear_);
    middle->addStretch();
    lists->addLayout(middle);

    auto* playlistBox = new QGroupBox(tr("PlayList"), this);
    auto* playlistLayout = new QVBoxLayout(playlistBox);
    items_ = new QListWidget(playlistBox);
    playlistLayout->addWidget(items_);
    lists->addWidget(playlistBox, 1);

    root->addLayout(lists, 1);

    auto* itemBox = new QGroupBox(tr("Selected Item"), this);
    auto* itemForm = new QFormLayout(itemBox);
    duration_ = new QSpinBox(itemBox);
    duration_->setRange(1, 3600);
    duration_->setValue(5);
    duration_->setSuffix(" s");
    itemForm->addRow(tr("Duration"), duration_);
    transition_ = new QComboBox(itemBox);
    transition_->addItem(tr("Cut"), static_cast<int>(core::TransitionKind::Cut));
    transition_->addItem(tr("Fade"), static_cast<int>(core::TransitionKind::Fade));
    transition_->addItem(tr("Wipe"), static_cast<int>(core::TransitionKind::Wipe));
    transition_->addItem(tr("Slide"), static_cast<int>(core::TransitionKind::Slide));
    transition_->addItem(tr("Zoom"), static_cast<int>(core::TransitionKind::Zoom));
    transition_->addItem(tr("Fly"), static_cast<int>(core::TransitionKind::Fly));
    transition_->addItem(tr("Cube"), static_cast<int>(core::TransitionKind::Cube));
    itemForm->addRow(tr("Transition"), transition_);
    transitionDuration_ = new QSpinBox(itemBox);
    transitionDuration_->setRange(0, 10000);
    transitionDuration_->setSingleStep(100);
    transitionDuration_->setValue(500);
    transitionDuration_->setSuffix(" ms");
    itemForm->addRow(tr("Transition Length"), transitionDuration_);
    itemHint_ = new QLabel(tr("Select a playlist item to edit it."), itemBox);
    itemHint_->setWordWrap(true);
    itemForm->addRow(QString(), itemHint_);
    root->addWidget(itemBox);

    auto* options = new QHBoxLayout;
    loop_ = new QCheckBox(tr("Loop"), this);
    manual_ = new QCheckBox(tr("Manual mode (Next / Previous only)"), this);
    clearOverlays_ = new QCheckBox(tr("Clear overlays on each item"), this);
    options->addWidget(loop_);
    options->addWidget(manual_);
    options->addWidget(clearOverlays_);
    options->addStretch();
    root->addLayout(options);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("OK"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancel"));
    start_ = buttons->addButton(tr("Start Playlist"), QDialogButtonBox::ActionRole);
    start_->setObjectName("playlistStartButton");
    root->addWidget(buttons);

    loop_->setChecked(playlist_.loop);
    manual_->setChecked(playlist_.manual);
    clearOverlays_->setChecked(playlist_.clearOverlays);

    refreshAvailable();
    refreshItems();

    connect(add_, &QPushButton::clicked, this, &PlaylistDialog::addSelected);
    connect(remove_, &QPushButton::clicked, this, &PlaylistDialog::removeSelected);
    connect(up_, &QPushButton::clicked, this, [this] { moveSelected(-1); });
    connect(down_, &QPushButton::clicked, this, [this] { moveSelected(1); });
    connect(clear_, &QPushButton::clicked, this, &PlaylistDialog::clearItems);
    connect(available_, &QListWidget::itemDoubleClicked, this,
        [this](QListWidgetItem*) { addSelected(); });
    connect(items_, &QListWidget::currentRowChanged, this,
        [this](int row) { loadItem(row); });
    connect(duration_, &QSpinBox::valueChanged, this,
        [this](int) { applyItemSettings(); });
    connect(transition_, &QComboBox::currentIndexChanged, this,
        [this](int) { applyItemSettings(); });
    connect(transitionDuration_, &QSpinBox::valueChanged, this,
        [this](int) { applyItemSettings(); });
    connect(loop_, &QCheckBox::toggled, this,
        [this](bool checked) { playlist_.loop = checked; });
    connect(manual_, &QCheckBox::toggled, this,
        [this](bool checked) { playlist_.manual = checked; });
    connect(clearOverlays_, &QCheckBox::toggled, this,
        [this](bool checked) { playlist_.clearOverlays = checked; });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(start_, &QPushButton::clicked, this, [this] {
        startRequested_ = true;
        accept();
    });

    updateButtons();
}

QString PlaylistDialog::inputName(const std::string& id) const
{
    const auto it = std::find_if(inputs_.begin(), inputs_.end(),
        [&](const core::InputDescriptor& input) { return input.id == id; });
    return it == inputs_.end() ? QString::fromStdString(id)
                               : QString::fromStdString(it->name);
}

void PlaylistDialog::refreshAvailable()
{
    available_->clear();
    for (const auto& input : inputs_) {
        auto* item = new QListWidgetItem(QString::fromStdString(input.name), available_);
        item->setData(Qt::UserRole, QString::fromStdString(input.id));
    }
}

void PlaylistDialog::refreshItems(int selectRow)
{
    updating_ = true;
    items_->clear();
    for (const auto& item : playlist_.items) {
        auto* row = new QListWidgetItem(QStringLiteral("%1  ·  %2 s  ·  %3")
                                            .arg(inputName(item.inputId),
                                                durationLabel(item.durationMs),
                                                transition_->itemText(transition_->findData(
                                                    static_cast<int>(item.transition)))),
            items_);
        row->setData(Qt::UserRole, QString::fromStdString(item.inputId));
    }
    updating_ = false;

    if (playlist_.items.empty()) {
        currentRow_ = -1;
        items_->setCurrentRow(-1);
        duration_->setEnabled(false);
        transition_->setEnabled(false);
        transitionDuration_->setEnabled(false);
        itemHint_->setText(tr("Add inputs to build the playlist."));
    } else {
        const int row = std::clamp(selectRow < 0 ? currentRow_ : selectRow, 0,
            static_cast<int>(playlist_.items.size()) - 1);
        items_->setCurrentRow(row);
        loadItem(row);
    }
    updateButtons();
}

void PlaylistDialog::addSelected()
{
    const auto selected = available_->selectedItems();
    if (selected.isEmpty()) {
        return;
    }
    int last = -1;
    for (QListWidgetItem* row : selected) {
        core::PlaylistItem item;
        item.inputId = row->data(Qt::UserRole).toString().toStdString();
        item.durationMs = duration_->value() * 1000;
        item.transition = static_cast<core::TransitionKind>(
            transition_->currentData().toInt());
        item.transitionDurationMs = transitionDuration_->value();
        playlist_.items.push_back(item);
        last = static_cast<int>(playlist_.items.size()) - 1;
    }
    refreshItems(last);
}

void PlaylistDialog::removeSelected()
{
    const int row = items_->currentRow();
    if (row < 0 || row >= static_cast<int>(playlist_.items.size())) {
        return;
    }
    playlist_.items.erase(playlist_.items.begin() + row);
    refreshItems(std::min(row, static_cast<int>(playlist_.items.size()) - 1));
}

void PlaylistDialog::moveSelected(int delta)
{
    const int row = items_->currentRow();
    const int target = row + delta;
    if (row < 0 || target < 0 || target >= static_cast<int>(playlist_.items.size())) {
        return;
    }
    std::swap(playlist_.items[row], playlist_.items[target]);
    refreshItems(target);
}

void PlaylistDialog::clearItems()
{
    playlist_.items.clear();
    refreshItems();
}

void PlaylistDialog::loadItem(int row)
{
    if (updating_) {
        return;
    }
    currentRow_ = row;
    const bool valid = row >= 0 && row < static_cast<int>(playlist_.items.size());
    duration_->setEnabled(valid);
    transition_->setEnabled(valid);
    transitionDuration_->setEnabled(valid);
    if (!valid) {
        updateButtons();
        return;
    }
    updating_ = true;
    const auto& item = playlist_.items[row];
    duration_->setValue(std::max(1, item.durationMs / 1000));
    const int transitionIndex = transition_->findData(static_cast<int>(item.transition));
    transition_->setCurrentIndex(transitionIndex < 0 ? 1 : transitionIndex);
    transitionDuration_->setValue(item.transitionDurationMs);
    updating_ = false;
    itemHint_->setText(tr("%1 — item %2 of %3")
            .arg(inputName(item.inputId))
            .arg(row + 1)
            .arg(playlist_.items.size()));
    updateButtons();
}

void PlaylistDialog::applyItemSettings()
{
    if (updating_ || currentRow_ < 0
        || currentRow_ >= static_cast<int>(playlist_.items.size())) {
        return;
    }
    auto& item = playlist_.items[currentRow_];
    item.durationMs = duration_->value() * 1000;
    item.transition = static_cast<core::TransitionKind>(
        transition_->currentData().toInt());
    item.transitionDurationMs = transitionDuration_->value();
    refreshItems(currentRow_);
}

void PlaylistDialog::updateButtons()
{
    const int row = items_->currentRow();
    const bool hasRow = row >= 0 && row < static_cast<int>(playlist_.items.size());
    remove_->setEnabled(hasRow);
    up_->setEnabled(hasRow && row > 0);
    down_->setEnabled(hasRow && row + 1 < static_cast<int>(playlist_.items.size()));
    clear_->setEnabled(!playlist_.items.empty());
    start_->setEnabled(!playlist_.items.empty());
}

} // namespace mixvera::ui
