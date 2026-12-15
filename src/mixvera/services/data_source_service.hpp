#pragma once

#include "mixvera/core/domain_types.hpp"
#include "mixvera/core/event_bus.hpp"

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <vector>

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

namespace mixvera::services {

/// Replaces every `{{name}}` in `text` with its value. Unknown names are left
/// alone rather than blanked, so a typo shows up on screen instead of silently
/// removing a label.
QString expandDataSourceText(const QString& text, const QHash<QString, QString>& values);

/// Polls named values from a local file, an HTTP endpoint or a literal.
///
/// One timer per source would be a lot of timers for a scoreboard; instead one
/// repeating tick checks which sources are due. A source that fails keeps its
/// last good value and is flagged stale, so a dropped connection freezes the
/// number on screen instead of replacing it with an error.
class DataSourceService final : public QObject {
    Q_OBJECT

public:
    explicit DataSourceService(core::EventBus& bus, QObject* parent = nullptr);
    ~DataSourceService() override;

    /// The shortest interval the UI accepts. A 100 ms poll of an HTTP endpoint
    /// is a denial-of-service on your own server, not a feature.
    static constexpr int kMinimumIntervalMs = 250;

    void setSources(const std::vector<core::DataSource>& sources);
    const QVector<core::DataSource>& sources() const { return sources_; }

    /// Current value per source name. A source that never succeeded is absent.
    QHash<QString, QString> values() const;
    /// Names whose last fetch failed while an older value is still shown.
    QStringList staleNames() const;

    /// Forces every source to fetch now. Used when the dialog closes and when
    /// the project loads.
    void refreshAll();

    void start();
    void stop();
    bool running() const;

    /// Last error per source name, for the dialog's status line.
    QString errorFor(const QString& name) const;

signals:
    /// Emitted after any value or stale flag changed.
    void valuesChanged();

private:
    struct State {
        QString value;
        QString error;
        qint64 dueMs = 0;
        bool stale = false;
        bool pending = false;
    };

    void tick();
    void fetch(int index);
    void apply(int index, const QString& value, const QString& error);
    void finishReply(int index, QNetworkReply* reply);

    core::EventBus& bus_;
    QVector<core::DataSource> sources_;
    QVector<State> states_;
    QTimer* timer_ = nullptr;
    QNetworkAccessManager* network_ = nullptr;
    qint64 clockMs_ = 0;
};

} // namespace mixvera::services
