#pragma once

#include "mixvera/core/domain_types.hpp"

#include <QColor>
#include <QDialog>
#include <QHash>

#include <map>
#include <string>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTabWidget;
class QWidget;

namespace mixvera::ui {

/// Creates a new input, or edits the capture settings of an existing one.
class AddInputDialog final : public QDialog {
    Q_OBJECT

public:
    explicit AddInputDialog(QWidget* parent = nullptr);

    void loadFrom(const core::InputDescriptor& input);
    void lockKind(bool locked);

    core::InputDescriptor descriptor() const;
    int count() const;

private:
    void buildUi();
    void populateCategories();
    void updatePage();
    void refreshName();
    void browseFile();
    void browseFolder();
    void browsePlaylist();
    void pickColour();
    void pickChromaColour();
    void updateChromaControls();
    void updateTitleStyleControls();
    void rememberRecent(const QString& path);
    void selectKind(core::InputKind kind);

    QListWidget* categoryList_ = nullptr;
    QLabel* hint_ = nullptr;
    QLabel* unsupportedReason_ = nullptr;
    QLineEdit* name_ = nullptr;
    QStackedWidget* pages_ = nullptr;
    QTabWidget* detailsTabs_ = nullptr;
    QListWidget* recentList_ = nullptr;
    QCheckBox* alpha_ = nullptr;
    QCheckBox* interlaced_ = nullptr;
    QSpinBox* count_ = nullptr;
    QPushButton* clear_ = nullptr;
    QDialogButtonBox* buttons_ = nullptr;
    QPushButton* okButton_ = nullptr;
    core::InputKind kind_ = core::InputKind::MediaFile;
    bool nameEdited_ = false;

    QComboBox* monitor_ = nullptr;
    QComboBox* window_ = nullptr;
    QComboBox* camera_ = nullptr;
    QComboBox* pattern_ = nullptr;
    QLineEdit* file_ = nullptr;
    QPushButton* browse_ = nullptr;
    QPlainTextEdit* text_ = nullptr;
    QComboBox* titleStyle_ = nullptr;
    QFormLayout* titleForm_ = nullptr;
    QWidget* packageRow_ = nullptr;
    QLineEdit* packagePath_ = nullptr;
    QPushButton* packageBrowse_ = nullptr;
    QPushButton* editElements_ = nullptr;
    QLabel* packageInfo_ = nullptr;
    QLineEdit* subtitle_ = nullptr;
    QPlainTextEdit* captions_ = nullptr;
    QSpinBox* tickerSpeed_ = nullptr;
    QSpinBox* textSize_ = nullptr;
    QComboBox* align_ = nullptr;
    QPushButton* colour_ = nullptr;

    QLineEdit* photosFolder_ = nullptr;
    QPushButton* photosBrowse_ = nullptr;
    QSpinBox* photosInterval_ = nullptr;
    QCheckBox* photosLoop_ = nullptr;
    QCheckBox* photosShuffle_ = nullptr;

    QLineEdit* sequenceFolder_ = nullptr;
    QPushButton* sequenceBrowse_ = nullptr;
    QSpinBox* sequenceFps_ = nullptr;
    QCheckBox* sequenceLoop_ = nullptr;

    QPlainTextEdit* playlistFiles_ = nullptr;
    QPushButton* playlistBrowse_ = nullptr;
    QCheckBox* playlistLoop_ = nullptr;
    QCheckBox* playlistShuffle_ = nullptr;

    QLineEdit* delayFile_ = nullptr;
    QPushButton* delayBrowse_ = nullptr;
    QSpinBox* delaySeconds_ = nullptr;

    QLineEdit* dvdPath_ = nullptr;
    QPushButton* dvdBrowse_ = nullptr;
    QCheckBox* dvdLoop_ = nullptr;

    QComboBox* ndiSource_ = nullptr;

    QLineEdit* streamUrl_ = nullptr;
    QComboBox* streamTransport_ = nullptr;
    QSpinBox* streamFps_ = nullptr;
    QCheckBox* streamLoop_ = nullptr;

    QSpinBox* replaySeconds_ = nullptr;
    QSpinBox* replaySpeed_ = nullptr;
    QCheckBox* replayLoop_ = nullptr;

    QLineEdit* pptFile_ = nullptr;
    QPushButton* pptBrowse_ = nullptr;
    QSpinBox* pptInterval_ = nullptr;
    QCheckBox* pptLoop_ = nullptr;

    QComboBox* virtualCamera_ = nullptr;
    QLineEdit* virtualBackground_ = nullptr;
    QPushButton* virtualBrowse_ = nullptr;
    QSpinBox* virtualScale_ = nullptr;

    QLineEdit* browserUrl_ = nullptr;
    QSpinBox* browserWidth_ = nullptr;
    QSpinBox* browserHeight_ = nullptr;

    QSpinBox* fxPanX_ = nullptr;
    QSpinBox* fxPanY_ = nullptr;
    QSpinBox* fxZoomX_ = nullptr;
    QSpinBox* fxZoomY_ = nullptr;
    QSpinBox* fxRotate_ = nullptr;
    QCheckBox* fxMirror_ = nullptr;
    QSpinBox* fxCropLeft_ = nullptr;
    QSpinBox* fxCropTop_ = nullptr;
    QSpinBox* fxCropRight_ = nullptr;
    QSpinBox* fxCropBottom_ = nullptr;
    QSpinBox* fxBorderWidth_ = nullptr;
    QSpinBox* fxBorderRadius_ = nullptr;
    QPushButton* fxBorderColour_ = nullptr;
    QSpinBox* fxBrightness_ = nullptr;
    QSpinBox* fxContrast_ = nullptr;
    QSpinBox* fxSaturation_ = nullptr;
    QSpinBox* fxHue_ = nullptr;
    QSpinBox* fxGamma_ = nullptr;
    QSpinBox* fxSharpen_ = nullptr;
    QLineEdit* fxCategory_ = nullptr;
    QColor fxBorderValue_ = QColor(255, 255, 255);
    QSpinBox* countdownSeconds_ = nullptr;
    QLineEdit* competition_ = nullptr;
    QLineEdit* homeName_ = nullptr;
    QLineEdit* awayName_ = nullptr;
    QSpinBox* homeScore_ = nullptr;
    QSpinBox* awayScore_ = nullptr;
    QColor colourValue_ = QColor("#284cb8");

    QWidget* chromaPanel_ = nullptr;
    QCheckBox* chromaEnabled_ = nullptr;
    QComboBox* chromaPreset_ = nullptr;
    QPushButton* chromaColour_ = nullptr;
    QSpinBox* chromaSimilarity_ = nullptr;
    QSpinBox* chromaSmoothness_ = nullptr;
    QSpinBox* chromaSpill_ = nullptr;
    QComboBox* chromaRegionMode_ = nullptr;
    QSpinBox* chromaRegionX_ = nullptr;
    QSpinBox* chromaRegionY_ = nullptr;
    QSpinBox* chromaRegionW_ = nullptr;
    QSpinBox* chromaRegionH_ = nullptr;
    QLineEdit* chromaRegionPoints_ = nullptr;
    QColor chromaValue_ = QColor("#00ff00");

    QHash<QString, QString> elementTexts_;
    QHash<QString, QColor> elementColours_;
    QHash<QString, QString> elementImages_;

    QString id_;
    std::map<std::string, std::string> baseParams_;
};

} // namespace mixvera::ui