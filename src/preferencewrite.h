#pragma once

#include <QSettings>
#include <utility>

namespace PreferenceWrite {

inline bool failed = false;

// The hub polls for failed preference writes alongside best scores.
inline bool takeFailed()
{
    return std::exchange(failed, false);
}

inline void save(const QString& key, const QVariant& value)
{
    QSettings settings;
    settings.setValue(key, value);
    settings.sync();
    if (settings.status() != QSettings::NoError)
        failed = true;
}

} // namespace PreferenceWrite
