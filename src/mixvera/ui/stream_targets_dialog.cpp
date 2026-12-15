#include "mixvera/ui/stream_targets_dialog.hpp"

#include "mixvera/ui/media/encoder_probe.hpp"
#include "mixvera/ui/media/stream_output.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QPalette>
#include <QStandardItemModel>
#include <QVBoxLayout>

#include <algorithm>
#include <initializer_list>
#include <iterator>

namespace mixvera::ui {

namespace {

/// The four bitrate steps the UI offers. "Custom" keeps the spin box value.
struct BitratePreset {
    const char* key;
    int kbps;
};

constexpr BitratePreset kBitratePresets[] = {
    {"low", 2500},
    {"medium", 4500},
    {"high", 8000},
    {"custom", 0},
};

/// What the list shows next to a target's name.
QString describeProtocol(const QString& url)
{
    if (url.trimmed().isEmpty()) {
        return StreamTargetsDialog::tr("No URL");
    }
    return streamProtocolName(streamProtocol(url));
}

} // namespace

StreamTargetsDialog::StreamTargetsDialog(
    const std::vector<core::ProjectStreamTarget>& targets, int projectFps, QWidget* parent)
    : QDialog(parent)
    , targets_(targets)
    , projectFps_(std::max(1, projectFps))
{
    setWindowTitle(tr("Stream Targets"));
    setModal(true);
    resize(960, 620);
    if (targets_.empty()) {
        core::ProjectStreamTarget target;
        target.name = tr("Stream %1").arg(1).toStdString();
        targets_.push_back(target);
    }
    buildUi();
    refreshList();
    list_->setCurrentRow(0);
}

void StreamTargetsDialog::buildUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    auto* header = new QLabel(tr("Every enabled target pushes the programme mix on its own "
                                 "ffmpeg process, resolution and bitrate."),
        this);
    header->setObjectName("settingsPageHint");
    header->setWordWrap(true);
    root->addWidget(header);

    auto* body = new QHBoxLayout;
    body->setSpacing(12);

    auto* left = new QVBoxLayout;
    left->setSpacing(6);
    list_ = new QListWidget(this);
    list_->setObjectName("streamTargetList");
    list_->setMinimumWidth(220);
    list_->setMaximumWidth(300);
    left->addWidget(list_, 1);
    auto* listButtons = new QHBoxLayout;
    listButtons->setSpacing(6);
    addButton_ = new QPushButton(tr("Add"), this);
    addButton_->setObjectName("ghostButton");
    removeButton_ = new QPushButton(tr("Remove"), this);
    removeButton_->setObjectName("ghostButton");
    listButtons->addWidget(addButton_);
    listButtons->addWidget(removeButton_);
    left->addLayout(listButtons);
    body->addLayout(left);

    auto* form = new QFormLayout;
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(8);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    enabled_ = new QCheckBox(tr("Push this target when streaming starts"), this);
    form->addRow(QString(), enabled_);

    name_ = new QLineEdit(this);
    name_->setPlaceholderText(tr("Shown in the status bar"));
    form->addRow(tr("Name"), name_);

    url_ = new QLineEdit(this);
    url_->setObjectName("streamTargetUrl");
    url_->setPlaceholderText(QStringLiteral("rtmp://live.example.com/app"));
    form->addRow(tr("URL"), url_);

    key_ = new QLineEdit(this);
    key_->setObjectName("streamTargetKey");
    key_->setEchoMode(QLineEdit::Password);
    key_->setPlaceholderText(tr("Merged into the URL when set"));
    form->addRow(tr("Stream key"), key_);

    protocolLabel_ = new QLabel(this);
    protocolLabel_->setObjectName("aboutValue");
    form->addRow(tr("Protocol"), protocolLabel_);

    scale_ = new QComboBox(this);
    scale_->addItem(tr("Canvas size"), 0);
    scale_->addItem(QStringLiteral("2160p"), 2160);
    scale_->addItem(QStringLiteral("1080p"), 1080);
    scale_->addItem(QStringLiteral("720p"), 720);
    scale_->addItem(QStringLiteral("480p"), 480);
    form->addRow(tr("Resolution"), scale_);

    fps_ = new QComboBox(this);
    fps_->addItem(tr("Follow project (%1 fps)").arg(projectFps_), 0);
    for (const int value : {60, 50, 30, 25, 24}) {
        fps_->addItem(QStringLiteral("%1 fps").arg(value), value);
    }
    form->addRow(tr("Frame rate"), fps_);

    preset_ = new QComboBox(this);
    preset_->addItem(tr("Low (2500 kbps)"), kBitratePresets[0].kbps);
    preset_->addItem(tr("Medium (4500 kbps)"), kBitratePresets[1].kbps);
    preset_->addItem(tr("High (8000 kbps)"), kBitratePresets[2].kbps);
    preset_->addItem(tr("Custom"), kBitratePresets[3].kbps);
    preset_->setCurrentIndex(1);
    form->addRow(tr("Bitrate"), preset_);

    bitrate_ = new QSpinBox(this);
    bitrate_->setRange(200, 100000);
    bitrate_->setSingleStep(250);
    bitrate_->setSuffix(QStringLiteral(" kbps"));
    bitrate_->setValue(4500);
    form->addRow(QString(), bitrate_);

    codec_ = new QComboBox(this);
    codec_->addItem(tr("H.264"), QStringLiteral("h264"));
    codec_->addItem(tr("HEVC / H.265"), QStringLiteral("hevc"));
    form->addRow(tr("Codec"), codec_);

    encoder_ = new QComboBox(this);
    encoder_->setObjectName("streamTargetEncoder");
    form->addRow(tr("Encoder"), encoder_);

    enhancedRtmp_ = new QCheckBox(tr("Offer HEVC over RTMP (enhanced RTMP, best effort)"), this);
    form->addRow(QString(), enhancedRtmp_);

    audioBus_ = new QComboBox(this);
    for (int index = 0; index < core::kAudioBusCount; ++index) {
        audioBus_->addItem(QString::fromLatin1(core::audioBusName(
                               static_cast<core::AudioBus>(index))),
            index);
    }
    audioBus_->setToolTip(tr("Which bus feeds this destination."));
    form->addRow(tr("Audio bus"), audioBus_);

    matrixNote_ = new QLabel(this);
    matrixNote_->setObjectName("settingsPageHint");
    matrixNote_->setWordWrap(true);
    form->addRow(QString(), matrixNote_);

    body->addLayout(form, 1);
    root->addLayout(body, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setObjectName("primaryButton");
    buttons->button(QDialogButtonBox::Cancel)->setObjectName("ghostButton");
    root->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(addButton_, &QPushButton::clicked, this, &StreamTargetsDialog::addTarget);
    connect(removeButton_, &QPushButton::clicked, this, &StreamTargetsDialog::removeTarget);
    connect(list_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (loading_) {
            return;
        }
        storeSelection();
        current_ = row;
        loadSelection();
    });

    const auto edited = [this] {
        if (loading_ || current_ < 0) {
            return;
        }
        storeSelection();
        updateMatrix();
        auto* item = list_->item(current_);
        if (item) {
            item->setText(QString("%1  ·  %2")
                              .arg(QString::fromStdString(targets_[current_].name),
                                  describeProtocol(
                                      QString::fromStdString(targets_[current_].url))));
        }
    };
    connect(name_, &QLineEdit::textChanged, this, edited);
    connect(url_, &QLineEdit::textChanged, this, edited);
    connect(key_, &QLineEdit::textChanged, this, edited);
    connect(scale_, &QComboBox::currentIndexChanged, this, edited);
    connect(fps_, &QComboBox::currentIndexChanged, this, edited);
    connect(preset_, &QComboBox::currentIndexChanged, this, edited);
    connect(bitrate_, &QSpinBox::valueChanged, this, edited);
    connect(codec_, &QComboBox::currentIndexChanged, this, edited);
    connect(encoder_, &QComboBox::currentIndexChanged, this, edited);
    connect(enhancedRtmp_, &QCheckBox::toggled, this, edited);
    connect(audioBus_, &QComboBox::currentIndexChanged, this, edited);
    connect(enabled_, &QCheckBox::toggled, this, edited);
}

void StreamTargetsDialog::refreshList()
{
    const bool previous = loading_;
    loading_ = true;
    const int keep = list_->currentRow();
    list_->clear();
    for (const auto& target : targets_) {
        auto* item = new QListWidgetItem(QString("%1  ·  %2")
                                             .arg(QString::fromStdString(target.name),
                                                 describeProtocol(QString::fromStdString(target.url))),
            list_);
        if (!target.enabled) {
            item->setForeground(palette().brush(QPalette::Disabled, QPalette::Text));
        }
    }
    loading_ = previous;
    if (keep >= 0 && keep < list_->count()) {
        list_->setCurrentRow(keep);
    }
}

void StreamTargetsDialog::loadSelection()
{
    if (current_ < 0 || current_ >= static_cast<int>(targets_.size())) {
        setEditorsEnabled(false);
        return;
    }
    setEditorsEnabled(true);
    loading_ = true;
    const auto& target = targets_[current_];
    enabled_->setChecked(target.enabled);
    name_->setText(QString::fromStdString(target.name));
    url_->setText(QString::fromStdString(target.url));
    key_->setText(QString::fromStdString(target.key));
    scale_->setCurrentIndex(std::max(0, scale_->findData(target.scaleHeight)));
    fps_->setCurrentIndex(std::max(0, fps_->findData(target.fps)));
    const int presetIndex = [&] {
        for (int i = 0; i < static_cast<int>(std::size(kBitratePresets)); ++i) {
            if (kBitratePresets[i].kbps == target.bitrateKbps) {
                return i;
            }
        }
        return static_cast<int>(std::size(kBitratePresets)) - 1;
    }();
    preset_->setCurrentIndex(presetIndex);
    bitrate_->setValue(target.bitrateKbps);
    codec_->setCurrentIndex(std::max(0, codec_->findData(QString::fromStdString(target.codec))));
    audioBus_->setCurrentIndex(static_cast<int>(target.audioBus));
    enhancedRtmp_->setChecked(target.enhancedRtmp);
    loading_ = false;
    updateMatrix();
}

void StreamTargetsDialog::storeSelection()
{
    if (current_ < 0 || current_ >= static_cast<int>(targets_.size())) {
        return;
    }
    auto& target = targets_[current_];
    target.enabled = enabled_->isChecked();
    target.name = name_->text().trimmed().toStdString();
    if (target.name.empty()) {
        target.name = tr("Stream %1").arg(current_ + 1).toStdString();
    }
    target.url = url_->text().trimmed().toStdString();
    target.key = key_->text().toStdString();
    target.scaleHeight = scale_->currentData().toInt();
    target.fps = fps_->currentData().toInt();
    const int presetKbps = preset_->currentData().toInt();
    target.bitrateKbps = presetKbps > 0 ? presetKbps : bitrate_->value();
    target.codec = codec_->currentData().toString().toStdString();
    const QString encoder = encoder_->currentData().toString();
    target.encoder = encoder.isEmpty() ? std::string("auto") : encoder.toStdString();
    target.enhancedRtmp = enhancedRtmp_->isChecked();
    target.audioBus = static_cast<core::AudioBus>(std::clamp(audioBus_->currentIndex(), 0, 5));
}

void StreamTargetsDialog::addTarget()
{
    storeSelection();
    core::ProjectStreamTarget target;
    target.name = tr("Stream %1").arg(targets_.size() + 1).toStdString();
    targets_.push_back(target);
    current_ = -1;
    refreshList();
    list_->setCurrentRow(static_cast<int>(targets_.size()) - 1);
}

void StreamTargetsDialog::removeTarget()
{
    if (current_ < 0 || current_ >= static_cast<int>(targets_.size())) {
        return;
    }
    const int removed = current_;
    targets_.erase(targets_.begin() + removed);
    current_ = -1;
    refreshList();
    if (!targets_.empty()) {
        list_->setCurrentRow(std::min(removed, static_cast<int>(targets_.size()) - 1));
    } else {
        setEditorsEnabled(false);
    }
}

void StreamTargetsDialog::updateMatrix()
{
    if (current_ < 0 || current_ >= static_cast<int>(targets_.size())) {
        return;
    }
    const bool previous = loading_;
    loading_ = true;
    const auto& target = targets_[current_];
    const QString url = QString::fromStdString(target.url);
    const StreamProtocol protocol = streamProtocol(url);
    const QString codec = QString::fromStdString(target.codec);

    protocolLabel_->setText(streamProtocolName(protocol));

    // HEVC is refused by plain RTMP and by RTSP; grey the entry out instead of
    // letting the operator pick a combination that cannot start.
    const bool hevcAllowed = streamSupportsCodec(protocol, QStringLiteral("hevc"),
        target.enhancedRtmp);
    if (auto* model = qobject_cast<QStandardItemModel*>(codec_->model())) {
        if (auto* item = model->item(1)) {
            item->setEnabled(hevcAllowed);
        }
    }
    if (!hevcAllowed && codec == QLatin1String("hevc")) {
        codec_->setCurrentIndex(0);
        targets_[current_].codec = "h264";
    }

    // Encoder list follows the codec family: NVENC H.264 and NVENC HEVC are
    // different encoders, so a stale selection must not survive the switch.
    const QString activeCodec = QString::fromStdString(targets_[current_].codec);
    const QStringList candidates = EncoderProbe::instance()->candidates(activeCodec);
    const QString keepEncoder = encoder_->currentData().toString();
    encoder_->clear();
    encoder_->addItem(tr("Automatic (hardware first)"), QString());
    for (const QString& name : candidates) {
        encoder_->addItem(QString("%1  (%2)").arg(encoderDisplayName(name), name), name);
    }
    const int index = keepEncoder.isEmpty() ? 0 : encoder_->findData(keepEncoder);
    encoder_->setCurrentIndex(index >= 0 ? index : 0);
    if (index < 0) {
        targets_[current_].encoder = "auto";
    }

    const int presetKbps = preset_->currentData().toInt();
    bitrate_->setEnabled(presetKbps <= 0);
    if (presetKbps > 0) {
        bitrate_->setValue(presetKbps);
    }

    QStringList notes;
    if (protocol == StreamProtocol::Other) {
        notes << tr("The URL scheme is not recognised. Use rtmp://, srt://, udp://, rtp:// "
                    "or rtsp://.");
    }
    if (activeCodec == QLatin1String("hevc") && protocol == StreamProtocol::Rtmp) {
        notes << tr("HEVC over RTMP needs enhanced RTMP and a platform that accepts it. "
                    "If the push fails, switch this target to H.264.");
    }
    if (protocol == StreamProtocol::Rtsp) {
        notes << tr("RTSP pushes are accepted for H.264 only.");
    }
    if (!target.enabled) {
        notes << tr("This target is disabled and will not push.");
    }
    matrixNote_->setText(notes.join(QLatin1Char('\n')));
    matrixNote_->setVisible(!notes.isEmpty());

    loading_ = previous;
}

void StreamTargetsDialog::setEditorsEnabled(bool enabled)
{
    for (QWidget* widget : std::initializer_list<QWidget*> {enabled_, name_, url_, key_, scale_,
             fps_, preset_, bitrate_, codec_, encoder_, enhancedRtmp_, audioBus_}) {
        widget->setEnabled(enabled);
    }
    removeButton_->setEnabled(enabled);
    if (!enabled) {
        protocolLabel_->clear();
        matrixNote_->clear();
    }
}

std::vector<core::ProjectStreamTarget> StreamTargetsDialog::targets() const
{
    return targets_;
}

} // namespace mixvera::ui
