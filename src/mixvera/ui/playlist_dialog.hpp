#pragma once

#include "mixvera/core/project.hpp"

#include <QDialog>

#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QSpinBox;

namespace mixvera::ui {

/// Edits the PlayList: ordered inputs, per item duration and
/// transition, loop / manual / clear overlay options. Accepting the dialog
/// stores the list; "Start Playlist" also asks the main window to run it.
class PlaylistDialog final : public QDialog {
    Q_OBJECT

public:
    PlaylistDialog(const std::vector<core::InputDescriptor>& inputs,
        const core::Playlist& playlist, QWidget* parent = nullptr);

    core::Playlist playlist() const { return playlist_; }
    bool startRequested() const { return startRequested_; }

private:
    void refreshAvailable();
    void refreshItems(int selectRow = -1);
    void addSelected();
    void removeSelected();
    void moveSelected(int delta);
    void clearItems();
    void loadItem(int row);
    void applyItemSettings();
    void updateButtons();
    QString inputName(const std::string& id) const;

    std::vector<core::InputDescriptor> inputs_;
    core::Playlist playlist_;
    int currentRow_ = -1;
    bool updating_ = false;
    bool startRequested_ = false;

    QListWidget* available_ = nullptr;
    QListWidget* items_ = nullptr;
    QPushButton* add_ = nullptr;
    QPushButton* remove_ = nullptr;
    QPushButton* up_ = nullptr;
    QPushButton* down_ = nullptr;
    QPushButton* clear_ = nullptr;
    QSpinBox* duration_ = nullptr;
    QComboBox* transition_ = nullptr;
    QSpinBox* transitionDuration_ = nullptr;
    QLabel* itemHint_ = nullptr;
    QCheckBox* loop_ = nullptr;
    QCheckBox* manual_ = nullptr;
    QCheckBox* clearOverlays_ = nullptr;
    QPushButton* start_ = nullptr;
};

} // namespace mixvera::ui
