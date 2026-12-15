#include "mixvera/ui/title_element_dialog.hpp"

#include <QColorDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace mixvera::ui {

namespace {

QString elementTypeLabel(const QString& type)
{
    if (type == QLatin1String("text")) {
        return QCoreApplication::translate("TitleElementDialog", "Text");
    }
    if (type == QLatin1String("colour")) {
        return QCoreApplication::translate("TitleElementDialog", "Colour");
    }
    if (type == QLatin1String("image")) {
        return QCoreApplication::translate("TitleElementDialog", "Image");
    }
    if (type == QLatin1String("effects")) {
        return QCoreApplication::translate("TitleElementDialog", "Effects");
    }
    if (type == QLatin1String("ticker")) {
        return QCoreApplication::translate("TitleElementDialog", "Ticker");
    }
    if (type == QLatin1String("qr")) {
        return QCoreApplication::translate("TitleElementDialog", "QR Code");
    }
    return type;
}

} // namespace

TitleElementDialog::TitleElementDialog(const TitlePackage& package,
    const QHash<QString, QString>& textValues,
    const QHash<QString, QColor>& colourValues,
    const QHash<QString, QString>& imageValues, QSize canvas, QWidget* parent,
    const QHash<QString, QString>& effectValues)
    : QDialog(parent)
    , package_(package)
    , texts_(textValues)
    , colours_(colourValues)
    , images_(imageValues)
    , effects_(effectValues)
    , canvas_(canvas)
{
    setWindowTitle(tr("Title Elements"));
    setModal(true);
    resize(940, 620);
    elements_ = package_.elements();
    previewClock_.start();
    buildUi();
    refreshList();
    if (list_->count() > 0) {
        list_->setCurrentRow(0);
    }
    previewTimer_ = new QTimer(this);
    connect(previewTimer_, &QTimer::timeout, this, [this] { updatePreview(); });
    previewTimer_->start(120);
    updatePreview();
}

void TitleElementDialog::buildUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    const QSize design = canvas_.isValid() ? canvas_ : package_.designSize();
    auto* header = new QLabel(tr("Title package: %1  ·  %2x%3")
                                  .arg(package_.name())
                                  .arg(design.width())
                                  .arg(design.height()),
        this);
    header->setObjectName("cardTitle");
    root->addWidget(header);

    auto* body = new QHBoxLayout;
    body->setSpacing(12);

    list_ = new QListWidget(this);
    list_->setObjectName("titleElementList");
    list_->setMinimumWidth(230);
    list_->setMaximumWidth(310);
    body->addWidget(list_);

    auto* right = new QVBoxLayout;
    right->setSpacing(8);

    preview_ = new QLabel(this);
    preview_->setObjectName("titleElementPreview");
    preview_->setMinimumSize(480, 270);
    preview_->setAlignment(Qt::AlignCenter);
    preview_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    preview_->setStyleSheet(
        QStringLiteral("background-color:#0b0d12; border:1px solid #2b3240;"));
    right->addWidget(preview_, 2);

    auto* properties = new QWidget(this);
    auto* propertyLayout = new QVBoxLayout(properties);
    propertyLayout->setContentsMargins(0, 0, 0, 0);
    propertyLayout->setSpacing(6);

    nameLabel_ = new QLabel(tr("Select an element"), properties);
    nameLabel_->setStyleSheet(QStringLiteral("font-weight:600; font-size:15px;"));
    propertyLayout->addWidget(nameLabel_);
    typeLabel_ = new QLabel(properties);
    typeLabel_->setStyleSheet(QStringLiteral("color:#9aa6b5;"));
    propertyLayout->addWidget(typeLabel_);

    pages_ = new QStackedWidget(properties);

    auto* textPage = new QWidget(pages_);
    auto* textLayout = new QVBoxLayout(textPage);
    textLayout->setContentsMargins(0, 0, 0, 0);
    textLayout->setSpacing(4);
    textEdit_ = new QPlainTextEdit(textPage);
    textEdit_->setObjectName("titleElementText");
    textEdit_->setFixedHeight(92);
    textLayout->addWidget(textEdit_);
    propertyHint_ = new QLabel(textPage);
    propertyHint_->setWordWrap(true);
    propertyHint_->setStyleSheet(QStringLiteral("color:#9aa6b5;"));
    textLayout->addWidget(propertyHint_);
    pages_->addWidget(textPage);

    auto* colourPage = new QWidget(pages_);
    auto* colourLayout = new QHBoxLayout(colourPage);
    colourLayout->setContentsMargins(0, 0, 0, 0);
    colourLayout->setSpacing(8);
    colourButton_ = new QPushButton(tr("Choose Colour…"), colourPage);
    colourButton_->setObjectName("titleElementColour");
    colourValue_ = new QLabel(colourPage);
    colourValue_->setMinimumWidth(80);
    colourReset_ = new QPushButton(tr("Use Package Colour"), colourPage);
    colourLayout->addWidget(colourButton_);
    colourLayout->addWidget(colourValue_);
    colourLayout->addWidget(colourReset_);
    colourLayout->addStretch(1);
    pages_->addWidget(colourPage);

    auto* imagePage = new QWidget(pages_);
    auto* imageLayout = new QHBoxLayout(imagePage);
    imageLayout->setContentsMargins(0, 0, 0, 0);
    imageLayout->setSpacing(6);
    imagePath_ = new QLineEdit(imagePage);
    imagePath_->setObjectName("titleElementImage");
    imagePath_->setPlaceholderText(tr("Use the image stored in the package"));
    imageBrowse_ = new QPushButton(tr("Browse…"), imagePage);
    imageReset_ = new QPushButton(tr("Use Package Image"), imagePage);
    imageLayout->addWidget(imagePath_, 1);
    imageLayout->addWidget(imageBrowse_);
    imageLayout->addWidget(imageReset_);
    pages_->addWidget(imagePage);

    // Effects apply to whichever element is selected, so they sit under the
    // per-type pages rather than being a type of their own.
    effectPage_ = new QWidget(properties);
    effectPage_->setObjectName("titleEffectEditor");
    auto* effectLayout = new QVBoxLayout(effectPage_);
    effectLayout->setContentsMargins(0, 4, 0, 0);
    effectLayout->setSpacing(6);
    auto* effectTitle = new QLabel(tr("EFFECT"), effectPage_);
    effectTitle->setObjectName("cardTitle");
    effectLayout->addWidget(effectTitle);
    auto* effectForm = new QFormLayout;
    effectForm->setSpacing(6);
    effectKind_ = new QComboBox(effectPage_);
    effectKind_->setObjectName("titleEffectKind");
    effectKind_->addItem(tr("None (use package)"), QStringLiteral("package"));
    effectKind_->addItem(tr("Shadow"), QStringLiteral("shadow"));
    effectKind_->addItem(tr("Glow"), QStringLiteral("glow"));
    effectKind_->addItem(tr("Blur"), QStringLiteral("blur"));
    effectKind_->addItem(tr("Skew"), QStringLiteral("skew"));
    effectKind_->addItem(tr("Flip horizontally"), QStringLiteral("flipx"));
    effectKind_->addItem(tr("Flip vertically"), QStringLiteral("flipy"));
    effectForm->addRow(tr("Effect"), effectKind_);
    effectBlur_ = new QSpinBox(effectPage_);
    effectBlur_->setRange(0, 128);
    effectBlur_->setSuffix(tr(" px"));
    effectForm->addRow(tr("Blur / Spread"), effectBlur_);

    auto* offsetRow = new QWidget(effectPage_);
    auto* offsetLayout = new QHBoxLayout(offsetRow);
    offsetLayout->setContentsMargins(0, 0, 0, 0);
    offsetLayout->setSpacing(6);
    effectOffsetX_ = new QSpinBox(offsetRow);
    effectOffsetX_->setRange(-200, 200);
    effectOffsetX_->setPrefix(tr("X "));
    effectOffsetY_ = new QSpinBox(offsetRow);
    effectOffsetY_->setRange(-200, 200);
    effectOffsetY_->setPrefix(tr("Y "));
    offsetLayout->addWidget(effectOffsetX_);
    offsetLayout->addWidget(effectOffsetY_);
    effectForm->addRow(tr("Offset"), offsetRow);

    auto* skewRow = new QWidget(effectPage_);
    auto* skewLayout = new QHBoxLayout(skewRow);
    skewLayout->setContentsMargins(0, 0, 0, 0);
    skewLayout->setSpacing(6);
    effectSkewX_ = new QSpinBox(skewRow);
    effectSkewX_->setRange(-80, 80);
    effectSkewX_->setSuffix(QStringLiteral("°"));
    effectSkewX_->setPrefix(tr("X "));
    effectSkewY_ = new QSpinBox(skewRow);
    effectSkewY_->setRange(-80, 80);
    effectSkewY_->setSuffix(QStringLiteral("°"));
    effectSkewY_->setPrefix(tr("Y "));
    skewLayout->addWidget(effectSkewX_);
    skewLayout->addWidget(effectSkewY_);
    effectForm->addRow(tr("Skew"), skewRow);

    auto* effectColourRow = new QWidget(effectPage_);
    auto* effectColourLayout = new QHBoxLayout(effectColourRow);
    effectColourLayout->setContentsMargins(0, 0, 0, 0);
    effectColourLayout->setSpacing(8);
    effectColour_ = new QPushButton(tr("Choose Colour…"), effectColourRow);
    effectColour_->setObjectName("titleEffectColour");
    effectReset_ = new QPushButton(tr("Use Package Effect"), effectColourRow);
    effectColourLayout->addWidget(effectColour_);
    effectColourLayout->addWidget(effectReset_);
    effectColourLayout->addStretch(1);
    effectForm->addRow(tr("Shadow / Glow Colour"), effectColourRow);
    effectLayout->addLayout(effectForm);
    effectHint_ = new QLabel(effectPage_);
    effectHint_->setWordWrap(true);
    effectHint_->setStyleSheet(QStringLiteral("color:#9aa6b5;"));
    effectLayout->addWidget(effectHint_);
    effectLayout->addStretch(1);

    propertyLayout->addWidget(pages_);
    propertyLayout->addWidget(effectPage_);
    right->addWidget(properties, 1);
    body->addLayout(right, 1);
    root->addLayout(body, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
        this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("OK"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    connect(list_, &QListWidget::currentRowChanged, this, &TitleElementDialog::selectElement);
    connect(textEdit_, &QPlainTextEdit::textChanged, this, &TitleElementDialog::editText);
    connect(colourButton_, &QPushButton::clicked, this, &TitleElementDialog::chooseColour);
    connect(colourReset_, &QPushButton::clicked, this, &TitleElementDialog::resetColour);
    connect(imagePath_, &QLineEdit::textChanged, this, &TitleElementDialog::editImagePath);
    connect(imageBrowse_, &QPushButton::clicked, this, &TitleElementDialog::browseImage);
    connect(imageReset_, &QPushButton::clicked, this, &TitleElementDialog::resetImage);
    connect(effectKind_, &QComboBox::currentIndexChanged, this,
        [this] { editEffects(); });
    connect(effectBlur_, &QSpinBox::valueChanged, this, [this] { editEffects(); });
    connect(effectOffsetX_, &QSpinBox::valueChanged, this, [this] { editEffects(); });
    connect(effectOffsetY_, &QSpinBox::valueChanged, this, [this] { editEffects(); });
    connect(effectSkewX_, &QSpinBox::valueChanged, this, [this] { editEffects(); });
    connect(effectSkewY_, &QSpinBox::valueChanged, this, [this] { editEffects(); });
    connect(effectColour_, &QPushButton::clicked, this,
        &TitleElementDialog::chooseEffectColour);
    connect(effectReset_, &QPushButton::clicked, this, &TitleElementDialog::resetEffects);
}

void TitleElementDialog::refreshList()
{
    const QSignalBlocker blocker(list_);
    list_->clear();
    for (int index = 0; index < elements_.size(); ++index) {
        const auto& element = elements_.at(index);
        auto* item = new QListWidgetItem(
            QStringLiteral("%1  ·  %2").arg(element.name, elementTypeLabel(element.type)),
            list_);
        item->setData(Qt::UserRole, index);
        item->setToolTip(element.value);
    }
}

void TitleElementDialog::selectElement(int row)
{
    currentRow_ = row;
    if (row < 0 || row >= elements_.size()) {
        updating_ = true;
        nameLabel_->setText(tr("No editable elements"));
        typeLabel_->clear();
        pages_->setEnabled(false);
        effectPage_->setEnabled(false);
        updating_ = false;
        return;
    }
    const auto& element = elements_.at(row);
    updating_ = true;
    pages_->setEnabled(true);
    nameLabel_->setText(element.name);
    typeLabel_->setText(tr("Type: %1").arg(elementTypeLabel(element.type)));
    if (element.type == QStringLiteral("text") || element.type == QStringLiteral("ticker")
        || element.type == QStringLiteral("qr")) {
        pages_->setCurrentIndex(0);
        textEdit_->setPlainText(texts_.value(element.name, element.value));
        textEdit_->setPlaceholderText(tr("Use the package text"));
        if (element.type == QStringLiteral("ticker")) {
            propertyHint_->setText(tr("Ticker text scrolls at the speed stored in the package."));
        } else if (element.value.contains(QLatin1String(title_params::kTimerMarker))) {
            propertyHint_->setText(
                tr("Timer supports {0:HH:mm:ss}; Start / Pause / Reset Countdown controls it live."));
        } else if (element.type == QStringLiteral("qr")) {
            propertyHint_->setText(tr("Text encoded by the QR element."));
        } else {
            propertyHint_->setText(tr("Leave empty to use the package default."));
        }
    } else if (element.type == QStringLiteral("colour")) {
        pages_->setCurrentIndex(1);
        const QColor fallback(element.value);
        showColour(colours_.value(element.name, fallback.isValid() ? fallback : Qt::white));
    } else if (element.type == QStringLiteral("image")) {
        pages_->setCurrentIndex(2);
        imagePath_->setText(images_.value(element.name));
        imagePath_->setPlaceholderText(tr("Use the image stored in the package"));
    } else {
        pages_->setCurrentIndex(0);
        textEdit_->setPlainText(texts_.value(element.name, element.value));
        propertyHint_->setText(tr("Leave empty to use the package default."));
    }
    updating_ = false;
    showEffects();
}

const TitleElementInfo* TitleElementDialog::currentInfo() const
{
    if (currentRow_ < 0 || currentRow_ >= elements_.size()) {
        return nullptr;
    }
    return &elements_.at(currentRow_);
}

void TitleElementDialog::editText()
{
    if (updating_) {
        return;
    }
    const auto* info = currentInfo();
    if (!info) {
        return;
    }
    const QString value = textEdit_->toPlainText();
    if (value.isEmpty() || value == info->value) {
        texts_.remove(info->name);
    } else {
        texts_.insert(info->name, value);
    }
    updatePreview();
}

void TitleElementDialog::showColour(const QColor& colour)
{
    const QColor shown = colour.isValid() ? colour : Qt::white;
    colourButton_->setText(shown.name(QColor::HexRgb).toUpper());
    colourButton_->setStyleSheet(QStringLiteral("background:%1; color:%2;")
                                     .arg(shown.name(),
                                         shown.lightness() > 140 ? QStringLiteral("#10141a")
                                                                 : QStringLiteral("#ffffff")));
    colourValue_->setText(shown.name(QColor::HexRgb).toUpper());
}

void TitleElementDialog::chooseColour()
{
    const auto* info = currentInfo();
    if (!info) {
        return;
    }
    QColor initial = colours_.value(info->name);
    if (!initial.isValid()) {
        initial = QColor(info->value);
    }
    const QColor chosen = QColorDialog::getColor(initial.isValid() ? initial : Qt::white,
        this, tr("Element Colour"));
    if (!chosen.isValid()) {
        return;
    }
    colours_.insert(info->name, chosen);
    showColour(chosen);
    updatePreview();
}

void TitleElementDialog::resetColour()
{
    const auto* info = currentInfo();
    if (!info) {
        return;
    }
    colours_.remove(info->name);
    const QColor fallback(info->value);
    showColour(fallback.isValid() ? fallback : Qt::white);
    updatePreview();
}

void TitleElementDialog::editImagePath()
{
    if (updating_) {
        return;
    }
    const auto* info = currentInfo();
    if (!info) {
        return;
    }
    const QString path = imagePath_->text().trimmed();
    if (path.isEmpty()) {
        images_.remove(info->name);
    } else {
        images_.insert(info->name, path);
    }
    updatePreview();
}

void TitleElementDialog::browseImage()
{
    const auto* info = currentInfo();
    if (!info) {
        return;
    }
    const QString start = imagePath_->text().isEmpty()
        ? QString()
        : QFileInfo(imagePath_->text()).absolutePath();
    const QString path = QFileDialog::getOpenFileName(this, tr("Select Element Image"),
        start, tr("Images (*.png *.jpg *.jpeg *.bmp *.webp *.gif)"));
    if (!path.isEmpty()) {
        imagePath_->setText(path);
    }
}

void TitleElementDialog::resetImage()
{
    updating_ = true;
    imagePath_->clear();
    updating_ = false;
    const auto* info = currentInfo();
    if (info) {
        images_.remove(info->name);
    }
    updatePreview();
}

void TitleElementDialog::updatePreview()
{
    if (!preview_ || !package_.isValid()) {
        return;
    }
    const QSize design = canvas_.isValid() ? canvas_ : package_.designSize();
    if (design.isEmpty()) {
        return;
    }
    QSize area = preview_->size();
    if (area.width() < 40 || area.height() < 40) {
        area = QSize(560, 315);
    }
    const qreal aspect = design.height() / qreal(design.width());
    int width = area.width();
    int height = qRound(width * aspect);
    if (height > area.height()) {
        height = area.height();
        width = qRound(height / aspect);
    }
    width = std::max(1, width);
    height = std::max(1, height);
    const QImage image = package_.render(QSize(width, height), texts_, colours_, images_,
        10.0, previewClock_.elapsed() / 1000.0, {}, -1.0, effects_);
    preview_->setPixmap(QPixmap::fromImage(image));
}

void TitleElementDialog::showEffects()
{
    const auto* info = currentInfo();
    updating_ = true;
    if (!info) {
        effectKind_->setEnabled(false);
        updating_ = false;
        return;
    }
    effectKind_->setEnabled(true);
    const QString serialised = effects_.value(info->name);
    const QVector<TitleEffect> parsed = titleEffectsFromString(serialised);
    if (parsed.isEmpty()) {
        effectKind_->setCurrentIndex(0);
        effectBlur_->setValue(0);
        effectOffsetX_->setValue(0);
        effectOffsetY_->setValue(0);
        effectSkewX_->setValue(0);
        effectSkewY_->setValue(0);
        effectColourValue_ = QColor(0, 0, 0, 160);
    } else {
        const TitleEffect& effect = parsed.first();
        const int index = effectKind_->findData(
            effect.kind == TitleEffectKind::Unknown ? QStringLiteral("package")
                                                    : effect.kind == TitleEffectKind::Shadow
                    ? QStringLiteral("shadow")
                    : effect.kind == TitleEffectKind::Glow ? QStringLiteral("glow")
                    : effect.kind == TitleEffectKind::Blur ? QStringLiteral("blur")
                    : effect.kind == TitleEffectKind::Skew ? QStringLiteral("skew")
                    : effect.kind == TitleEffectKind::FlipX ? QStringLiteral("flipx")
                                                            : QStringLiteral("flipy"));
        effectKind_->setCurrentIndex(index >= 0 ? index : 0);
        effectBlur_->setValue(qRound(effect.blur));
        effectOffsetX_->setValue(qRound(effect.offset.x()));
        effectOffsetY_->setValue(qRound(effect.offset.y()));
        effectSkewX_->setValue(qRound(effect.skewDegrees.x()));
        effectSkewY_->setValue(qRound(effect.skewDegrees.y()));
        effectColourValue_ = effect.hasColor ? effect.color : QColor(0, 0, 0, 160);
    }
    const QString packageEffects = info->effects;
    effectHint_->setText(packageEffects.isEmpty()
            ? tr("This element has no effect in the package. Adding one draws it "
                 "behind (Shadow, Glow) or over (Blur, Skew) the artwork.")
            : tr("The package defines %1. Choosing another effect replaces it; "
                 "“Use Package Effect” restores the original.")
                  .arg(packageEffects));
    updating_ = false;
    effectColour_->setText(effectColourValue_.name(QColor::HexArgb).toUpper());
    const QString kind = effectKind_->currentData().toString();
    const bool usesColour = kind == QLatin1String("shadow") || kind == QLatin1String("glow");
    const bool usesBlur = usesColour || kind == QLatin1String("blur");
    const bool usesOffset = kind == QLatin1String("shadow");
    const bool usesSkew = kind == QLatin1String("skew");
    effectColour_->setEnabled(usesColour);
    effectReset_->setEnabled(usesColour);
    effectBlur_->setEnabled(usesBlur);
    effectOffsetX_->setEnabled(usesOffset);
    effectOffsetY_->setEnabled(usesOffset);
    effectSkewX_->setEnabled(usesSkew);
    effectSkewY_->setEnabled(usesSkew);
}

void TitleElementDialog::editEffects()
{
    if (updating_) {
        return;
    }
    const auto* info = currentInfo();
    if (!info) {
        return;
    }
    const QString kind = effectKind_->currentData().toString();
    if (kind == QLatin1String("package")) {
        effects_.remove(info->name);
        updatePreview();
        return;
    }
    TitleEffect effect;
    effect.type = kind;
    effect.kind = kind == QLatin1String("shadow") ? TitleEffectKind::Shadow
        : kind == QLatin1String("glow")            ? TitleEffectKind::Glow
        : kind == QLatin1String("blur")            ? TitleEffectKind::Blur
        : kind == QLatin1String("skew")            ? TitleEffectKind::Skew
        : kind == QLatin1String("flipx")           ? TitleEffectKind::FlipX
                                                   : TitleEffectKind::FlipY;
    effect.blur = effectBlur_->value();
    effect.offset = QPointF(effectOffsetX_->value(), effectOffsetY_->value());
    effect.hasOffset = !effect.offset.isNull();
    effect.skewDegrees = QPointF(effectSkewX_->value(), effectSkewY_->value());
    effect.color = effectColourValue_;
    effect.hasColor = effect.kind == TitleEffectKind::Shadow || effect.kind == TitleEffectKind::Glow;
    effects_.insert(info->name, titleEffectsToString({ effect }));
    effectColour_->setText(effectColourValue_.name(QColor::HexArgb).toUpper());
    const bool usesColour = effect.kind == TitleEffectKind::Shadow
        || effect.kind == TitleEffectKind::Glow;
    effectColour_->setEnabled(usesColour);
    effectReset_->setEnabled(usesColour);
    effectBlur_->setEnabled(usesColour || effect.kind == TitleEffectKind::Blur);
    effectOffsetX_->setEnabled(effect.kind == TitleEffectKind::Shadow);
    effectOffsetY_->setEnabled(effect.kind == TitleEffectKind::Shadow);
    effectSkewX_->setEnabled(effect.kind == TitleEffectKind::Skew);
    effectSkewY_->setEnabled(effect.kind == TitleEffectKind::Skew);
    updatePreview();
}

void TitleElementDialog::chooseEffectColour()
{
    QColor initial = effectColourValue_;
    initial.setAlpha(255);
    const QColor chosen = QColorDialog::getColor(initial, this, tr("Effect Colour"),
        QColorDialog::ShowAlphaChannel);
    if (!chosen.isValid()) {
        return;
    }
    effectColourValue_ = chosen;
    editEffects();
}

void TitleElementDialog::resetEffects()
{
    const auto* info = currentInfo();
    if (!info) {
        return;
    }
    effects_.remove(info->name);
    updating_ = true;
    effectKind_->setCurrentIndex(0);
    updating_ = false;
    updatePreview();
}

QHash<QString, QString> TitleElementDialog::textValues() const { return texts_; }

QHash<QString, QColor> TitleElementDialog::colourValues() const { return colours_; }

QHash<QString, QString> TitleElementDialog::imageValues() const { return images_; }

QHash<QString, QString> TitleElementDialog::effectValues() const { return effects_; }

} // namespace mixvera::ui