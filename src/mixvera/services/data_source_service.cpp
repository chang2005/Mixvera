#include "mixvera/services/data_source_service.hpp"

#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>

#include <algorithm>

namespace mixvera::services {

namespace {

constexpr int kTickMs = 100;

/// A value longer than this is almost certainly not a score or a temperature;
/// it would also blow up a title layout, so it is truncated.
constexpr int kMaxValueLength = 512;

QString tidy(const QString& raw)
{
    QString value = raw;
    value.replace("\r\n", "\n");
    value.replace('\r', '\n');
    // A file usually ends with a newline; a title should not show it as a gap.
    while (value.endsWith('\n') || value.endsWith(' ')) {
        value.chop(1);
    }
    if (value.size() > kMaxValueLength) {
        value = value.left(kMaxValueLength);
    }
    return value;
}

} // namespace

QString expandDataSourceText(const QString& text, const QHash<QString, QString>& values)
{
    if (text.isEmpty() || values.isEmpty()) {
        return text;
    }
    QString result = text;
    // Walk the text once so a value that itself contains braces is not
    // expanded again.
    QString out;
    out.reserve(result.size());
    int index = 0;
    while (index < result.size()) {
        const int open = result.indexOf(QStringLiteral("{{"), index);
        if (open < 0) {
            out.append(result.mid(index));
            break;
        }
        const int close = result.indexOf(QStringLiteral("}}"), open + 2);
        if (close < 0) {
            out.append(result.mid(index));
            break;
        }
        out.append(result.mid(index, open - index));
        const QString name = result.mid(open + 2, close - open - 2).trimmed();
        const auto it = values.constFind(name);
        if (it != values.constEnd()) {
            out.append(it.value());
        } else {
            // An unknown name is left as written so the mistake is visible.
            out.append(result.mid(open, close - open + 2));
        }
        index = close + 2;
    }
    return out;
}

DataSourceService::DataSourceService(core::EventBus& bus, QObject* parent)
    : QObject(parent)
    , bus_(bus)
{
    timer_ = new QTimer(this);
    timer_->setInterval(kTickMs);
    connect(timer_, &QTimer::timeout, this, &DataSourceService::tick);
}

DataSourceService::~DataSourceService() = default;

void DataSourceService::setSources(const std::vector<core::DataSource>& sources)
{
    sources_.clear();
    for (const auto& source : sources) {
        core::DataSource copy = source;
        copy.intervalMs = std::max(copy.intervalMs, kMinimumIntervalMs);
        sources_.append(copy);
    }
    states_.clear();
    states_.resize(sources_.size());
    // Everything is due immediately, so a project load fills the titles within
    // one tick instead of waiting out each interval.
    for (auto& state : states_) {
        state.dueMs = 0;
    }
    if (running()) {
        tick();
    }
    emit valuesChanged();
}

QHash<QString, QString> DataSourceService::values() const
{
    QHash<QString, QString> result;
    for (int index = 0; index < sources_.size(); ++index) {
        const State& state = states_.at(index);
        if (state.value.isEmpty() && state.error.isEmpty()) {
            continue;
        }
        result.insert(QString::fromStdString(sources_.at(index).name), state.value);
    }
    return result;
}

QStringList DataSourceService::staleNames() const
{
    QStringList names;
    for (int index = 0; index < sources_.size(); ++index) {
        if (states_.at(index).stale) {
            names.append(QString::fromStdString(sources_.at(index).name));
        }
    }
    return names;
}

QString DataSourceService::errorFor(const QString& name) const
{
    for (int index = 0; index < sources_.size(); ++index) {
        if (QString::fromStdString(sources_.at(index).name) == name) {
            return states_.at(index).error;
        }
    }
    return {};
}

void DataSourceService::refreshAll()
{
    for (auto& state : states_) {
        state.dueMs = 0;
    }
    tick();
}

void DataSourceService::start()
{
    if (!timer_->isActive()) {
        timer_->start();
    }
    refreshAll();
}

void DataSourceService::stop()
{
    timer_->stop();
}

bool DataSourceService::running() const
{
    return timer_ && timer_->isActive();
}

void DataSourceService::tick()
{
    clockMs_ += kTickMs;
    for (int index = 0; index < sources_.size(); ++index) {
        State& state = states_[index];
        if (!sources_.at(index).enabled) {
            continue;
        }
        if (state.pending || clockMs_ < state.dueMs) {
            continue;
        }
        state.dueMs = clockMs_ + std::max(sources_.at(index).intervalMs, kMinimumIntervalMs);
        fetch(index);
    }
}

void DataSourceService::fetch(int index)
{
    if (index < 0 || index >= sources_.size()) {
        return;
    }
    const core::DataSource& source = sources_.at(index);
    State& state = states_[index];

    switch (source.kind) {
    case core::DataSourceKind::Literal:
        apply(index, QString::fromStdString(source.source), {});
        return;

    case core::DataSourceKind::File: {
        QFile file(QString::fromStdString(source.source));
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            apply(index, QString(), tr("The file could not be read: %1").arg(file.errorString()));
            return;
        }
        apply(index, tidy(QString::fromUtf8(file.readAll())), {});
        return;
    }

    case core::DataSourceKind::Http: {
        if (!network_) {
            network_ = new QNetworkAccessManager(this);
        }
        const QUrl url(QString::fromStdString(source.source));
        if (!url.isValid() || (url.scheme() != QLatin1String("http")
                                  && url.scheme() != QLatin1String("https"))) {
            apply(index, QString(), tr("The URL is not a valid http or https address."));
            return;
        }
        QNetworkRequest request(url);
        request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Mixvera"));
        request.setTransferTimeout(std::max(3000, source.intervalMs * 2));
        state.pending = true;
        QNetworkReply* reply = network_->get(request);
        connect(reply, &QNetworkReply::finished, this, [this, index, reply] {
            finishReply(index, reply);
        });
        return;
    }
    }
}

void DataSourceService::finishReply(int index, QNetworkReply* reply)
{
    if (!reply) {
        return;
    }
    reply->deleteLater();
    if (index < 0 || index >= states_.size()) {
        return;
    }
    states_[index].pending = false;
    if (reply->error() != QNetworkReply::NoError) {
        // A 404 keeps the last good value on screen and flags it stale, which
        // is what an operator wants to see rather than a blank score.
        apply(index, QString(), tr("The request failed: %1").arg(reply->errorString()));
        return;
    }
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status >= 400) {
        apply(index, QString(), tr("The server answered %1.").arg(status));
        return;
    }
    apply(index, tidy(QString::fromUtf8(reply->readAll())), {});
}

void DataSourceService::apply(int index, const QString& value, const QString& error)
{
    State& state = states_[index];
    const bool hadValue = !state.value.isEmpty();
    if (error.isEmpty()) {
        state.value = value;
        state.error.clear();
        state.stale = false;
    } else {
        state.error = error;
        // Without a previous value there is nothing to keep, so the name simply
        // stays unknown and the title keeps its placeholder.
        state.stale = hadValue;
    }
    bus_.publish({"datasource/updated", sources_.at(index).name});
    emit valuesChanged();
}

} // namespace mixvera::services
