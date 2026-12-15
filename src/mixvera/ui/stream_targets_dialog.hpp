#pragma once

#include "mixvera/core/domain_types.hpp"
#include "mixvera/core/project.hpp"

#include <QDialog>
#include <QString>

#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;

namespace mixvera::ui {

/// Editor for the project's stream destinations.
///
/// One list entry per target with its own resolution, frame rate, bitrate,
/// encoder, codec and programme bus, so a 1080p RTMP push and a 720p SRT feed
/// can run side by side. The protocol is read from the URL and immediately
/// restricts the codec matrix: HEVC needs SRT/UDP/RTP, or RTMP with enhanced
/// RTMP ticked (labelled best effort).
class StreamTargetsDialog final : public QDialog {
    Q_OBJECT

public:
    explicit StreamTargetsDialog(const std::vector<core::ProjectStreamTarget>& targets,
        int projectFps, QWidget* parent = nullptr);

    std::vector<core::ProjectStreamTarget> targets() const;

private:
    void buildUi();
    void refreshList();
    void loadSelection();
    void storeSelection();
    void addTarget();
    void removeTarget();
    void updateMatrix();
    void setEditorsEnabled(bool enabled);

    std::vector<core::ProjectStreamTarget> targets_;
    int projectFps_ = 30;
    int current_ = -1;
    bool loading_ = false;

    QListWidget* list_ = nullptr;
    QPushButton* addButton_ = nullptr;
    QPushButton* removeButton_ = nullptr;

    QCheckBox* enabled_ = nullptr;
    QLineEdit* name_ = nullptr;
    QLineEdit* url_ = nullptr;
    QLineEdit* key_ = nullptr;
    QLabel* protocolLabel_ = nullptr;
    QComboBox* scale_ = nullptr;
    QComboBox* fps_ = nullptr;
    QComboBox* preset_ = nullptr;
    QSpinBox* bitrate_ = nullptr;
    QComboBox* codec_ = nullptr;
    QComboBox* encoder_ = nullptr;
    QCheckBox* enhancedRtmp_ = nullptr;
    QComboBox* audioBus_ = nullptr;
    QLabel* matrixNote_ = nullptr;
};

} // namespace mixvera::ui
