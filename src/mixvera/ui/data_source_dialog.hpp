#pragma once

#include "mixvera/core/domain_types.hpp"
#include "mixvera/services/data_source_service.hpp"

#include <QDialog>

#include <vector>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;

namespace mixvera::ui {

/// Editor for the project's named values.
///
/// The list on the left is the set of names a title can bind with `{{name}}`.
/// The right side edits one source: where its value comes from, how often to
/// fetch it and the last value or error, so an operator can see at a glance
/// whether a scoreboard feed is alive.
class DataSourceDialog final : public QDialog {
    Q_OBJECT

public:
    explicit DataSourceDialog(const std::vector<core::DataSource>& sources,
        services::DataSourceService* live, QWidget* parent = nullptr);

    std::vector<core::DataSource> sources() const { return sources_; }

private:
    void buildUi();
    void refreshList();
    void loadSelection();
    void storeSelection();
    void updateLive();
    void addSource();
    void removeSource();

    std::vector<core::DataSource> sources_;
    services::DataSourceService* service_ = nullptr;
    int current_ = -1;
    QListWidget* list_ = nullptr;
    QLineEdit* name_ = nullptr;
    QComboBox* kind_ = nullptr;
    QLineEdit* source_ = nullptr;
    QPushButton* browse_ = nullptr;
    QSpinBox* interval_ = nullptr;
    QLabel* liveState_ = nullptr;
    QPushButton* add_ = nullptr;
    QPushButton* remove_ = nullptr;
};

} // namespace mixvera::ui
