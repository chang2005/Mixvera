#pragma once

#include <QHash>
#include <QString>

namespace mixvera::ui {

/// Process-wide table of the named values titles bind with `{{name}}`.
///
/// The title providers live in the media layer and are rebuilt whenever an
/// input changes, so they cannot hold a pointer to the data source service.
/// A small table in this layer keeps the dependency one way: the main window
/// pushes values in, the title providers read them out.
void setBoundValues(const QHash<QString, QString>& values);

/// Current table, for tests and for providers that want to resolve once.
const QHash<QString, QString>& boundValues();

/// Replaces every `{{name}}` with its value. Unknown names are left as written
/// so a typo is visible on screen instead of silently disappearing.
QString expandBound(const QString& text);

} // namespace mixvera::ui
