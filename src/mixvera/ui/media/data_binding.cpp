#include "mixvera/ui/media/data_binding.hpp"

#include "mixvera/services/data_source_service.hpp"

namespace mixvera::ui {

namespace {

QHash<QString, QString>& table()
{
    static QHash<QString, QString> values;
    return values;
}

} // namespace

void setBoundValues(const QHash<QString, QString>& values)
{
    table() = values;
}

const QHash<QString, QString>& boundValues()
{
    return table();
}

QString expandBound(const QString& text)
{
    if (text.isEmpty() || !text.contains(QLatin1String("{{"))) {
        return text;
    }
    // The expansion lives in the service layer so the dialog and the renderer
    // agree on what an unknown name does.
    return services::expandDataSourceText(text, table());
}

} // namespace mixvera::ui
