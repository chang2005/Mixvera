#pragma once

#include "mixvera/core/domain_types.hpp"

#include <QDialog>
#include <QStringList>

#include <vector>

class QLineEdit;
class QLabel;
class QListWidget;
class QPushButton;

namespace mixvera::ui {

/// Chooses inputs and an output folder for simultaneous per-input recording.
/// MainWindow owns the Recorder instances; this dialog only collects intent.
class MultiCorderDialog final : public QDialog {
    Q_OBJECT

public:
    explicit MultiCorderDialog(QWidget* parent = nullptr);

    void setInputs(const std::vector<core::InputDescriptor>& inputs);
    void setFolder(const QString& folder);
    void setRunning(bool running, const QString& status = {});
    QStringList selectedIds() const;

signals:
    void startRequested(const QStringList& ids, const QString& folder);
    void stopRequested();

private:
    QListWidget* inputs_ = nullptr;
    QLineEdit* folder_ = nullptr;
    QLabel* status_ = nullptr;
    QPushButton* start_ = nullptr;
    QPushButton* stop_ = nullptr;
    bool running_ = false;
};

} // namespace mixvera::ui
