#include "sound.h"

#include <QCoreApplication>
#include "preferencewrite.h"
#include <QSoundEffect>
#include <QUrl>
#include <cmath>

namespace {
// A function, not a constant: nothing is built at static-initialisation time,
// and QStringLiteral's data is static, so the copy this returns costs nothing.
QString mutedKey() { return QStringLiteral("audio/muted"); } // untranslated: settings key
QString volumeKey() { return QStringLiteral("audio/volume"); } // untranslated: settings key
}

Sound& Sound::instance()
{
    static Sound sound;
    return sound;
}

Sound::Sound()
{
    // The offscreen platform has no audio device, and the test suite runs
    // there — creating effects would only produce warnings. Matched on the
    // PREFIX: the plugin takes arguments after a colon (`offscreen:enable_fonts`
    // is the one used here), and an exact comparison reads those spellings as a
    // real display and builds effects against a device that is not there.
    m_available = !qgetenv("QT_QPA_PLATFORM")   // untranslated: an environment variable
                       .startsWith("offscreen"); // untranslated: a platform plugin
    // Stored like the legibility switch beside it in the toolbar. Without this
    // the mute was discarded on every launch, while README introduces the two
    // as a pair and says the setting is remembered.
    m_muted = QSettings().value(mutedKey(), false).toBool();
    // Set in Preferences (GHUB-0068) and kept the same way.
    m_volume = volumeFrom(QSettings().value(volumeKey(), m_volume), m_volume);

    // The effects are parentless QObjects held by a static, and a static is
    // destroyed after main has returned and taken the application with it --
    // so they were never deleted at all, and an AddressSanitizer run reported
    // them as leaks at every exit (GHUB-0058). They are deleted from the
    // application's own destructor instead, the way CardArt empties its pixmap
    // caches. Not QCoreApplication::aboutToQuit: that comes from the event
    // loop, and --shot returns from main without ever running one.
    qAddPostRoutine([] { instance().releaseEffects(); });
}

void Sound::releaseEffects()
{
    for (Voices& voices : m_effects)
        for (QSoundEffect* effect : voices.players)
            delete effect;
    m_effects.clear();
    // Nothing may build a fresh set once the application is going away.
    m_available = false;
}

double Sound::volumeFrom(const QVariant& stored, double fallback)
{
    // toDouble() answers 0.0 for text, and 0 is silence: a damaged setting
    // must not mute every sound while the switch still says on.
    bool ok = false;
    const double value = stored.toDouble(&ok);
    return ok && std::isfinite(value) ? qBound(0.0, value, 1.0) : fallback;
}

void Sound::setMuted(bool muted)
{
    if (m_muted == muted)
        return;
    m_muted = muted;
    PreferenceWrite::save(mutedKey(), muted);
}

void Sound::setVolume(double volume, bool store)
{
    m_volume = qBound(0.0, volume, 1.0);
    if (store)
        PreferenceWrite::save(volumeKey(), m_volume);
    for (Voices& voices : m_effects)
        for (QSoundEffect* effect : voices.players)
            effect->setVolume(float(m_volume));
}

void Sound::play(const QString& name)
{
    m_lastRequested = name;
    if (m_muted || !m_available)
        return;

    auto it = m_effects.find(name);
    if (it == m_effects.end()) {
        // Built on first use, so a game never pays for sounds it does not play.
        Voices voices;
        voices.players.reserve(kVoices);
        for (int i = 0; i < kVoices; ++i) {
            auto* effect = new QSoundEffect;
            // On the first voice only, or one missing file warns kVoices times.
            // Nothing else reports this: a sound that will not load plays in
            // silence, which is what a muted game sounds like -- so an empty
            // resource, the one failure that takes every effect at once, is
            // indistinguishable from working audio at runtime.
            if (i == 0) {
                QObject::connect(effect, &QSoundEffect::statusChanged, effect, [effect, name] {
                    if (effect->status() == QSoundEffect::Error)
                        qWarning("Sound \"%s\" could not be loaded; it will play silently.",
                                 qPrintable(name));
                });
            }
            effect->setSource(QUrl(QStringLiteral("qrc:/sounds/%1.wav").arg(name))); // untranslated: a resource path
            effect->setVolume(float(m_volume));
            voices.players.push_back(effect);
        }
        it = m_effects.insert(name, voices);
    }

    Voices& voices = *it;
    // Round-robin so rapid repeats overlap instead of cutting each other off.
    QSoundEffect* effect = voices.players[std::size_t(voices.next)];
    voices.next = (voices.next + 1) % kVoices;
    effect->play();
}
