#pragma once

#include <QKeySequence>
#include <QString>

#include <vector>

namespace mixvera::ui {

/// One editable keyboard shortcut. `action` is the stable id stored in
/// QSettings; `label` is the translated name shown in the settings page.
struct ShortcutBinding {
    QString action;
    QString label;
    QKeySequence key;
    QKeySequence defaultKey;
};

} // namespace mixvera::ui
