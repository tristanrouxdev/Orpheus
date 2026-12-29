// Lecture par Qt Multimedia : Android (libmpv n'y est pas disponible).

#include <QAudioDevice>
#include <QAudioOutput>
#include <QMediaDevices>
#include <QMediaPlayer>
#include <QUrl>

#include "AudioEngine.h"
#include "Database.h"
#include "LocalStreamProxy.h"
#ifdef Q_OS_ANDROID
#include "AndroidBridge.h"
#endif

namespace {

QString encodeDeviceId(const QByteArray &raw)
{
    return QString::fromLatin1(raw.toBase64());
}

class QtEngine : public AudioEngine {
public:
    QtEngine(Database *db, double volume, QObject *parent) : AudioEngine(parent), m_db(db)
    {
        m_player.setAudioOutput(&m_output);
        m_selectedDeviceId = m_db ? m_db->setting("audio_device").trimmed() : QString();
        if (m_selectedDeviceId.isEmpty())
            m_selectedDeviceId = QStringLiteral("auto");
        applyCurrentDevice();
        setVolume(volume);

        connect(&m_mediaDevices, &QMediaDevices::audioOutputsChanged, this, [this] {
            m_routeEnsured = false;
            applyCurrentDevice();
            emit audioDevicesChanged();
        });
        connect(&m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus s) {
            if (!m_active)
                return;
            if (s == QMediaPlayer::BufferedMedia || s == QMediaPlayer::LoadedMedia) {
                if (!m_desiredPaused && m_player.playbackState() != QMediaPlayer::PlayingState)
                    m_player.play();
                if (!m_started) {
                    m_started = true;
                    emit loaded();
                    emit restarted();
                }
            } else if (s == QMediaPlayer::EndOfMedia) {
                const quint64 seq = m_loadSeq;
                m_active = false;
                QMetaObject::invokeMethod(
                    this, [this, seq] {
                        if (seq == m_loadSeq)
                            emit finished(false, {});
                    },
                    Qt::QueuedConnection);
            } else if (s == QMediaPlayer::InvalidMedia) {
                const quint64 seq = m_loadSeq;
                const QString msg = m_player.errorString().isEmpty() ? QStringLiteral("fichier illisible") : m_player.errorString();
                m_active = false;
                QMetaObject::invokeMethod(
                    this, [this, seq, msg] {
                        if (seq == m_loadSeq)
                            emit finished(true, msg);
                    },
                    Qt::QueuedConnection);
            }
        });
        connect(&m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error e, const QString &msg) {
            if (!m_active || e == QMediaPlayer::NoError)
                return;
            const quint64 seq = m_loadSeq;
            const QString err = msg.isEmpty() ? QStringLiteral("erreur de lecture") : msg;
            m_active = false;
            QMetaObject::invokeMethod(
                this, [this, seq, err] {
                    if (seq == m_loadSeq)
                        emit finished(true, err);
                },
                Qt::QueuedConnection);
        });
        connect(&m_player, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState s) {
            // Évite les faux états « en pause » pendant le chargement initial d'un flux.
            if (s != QMediaPlayer::PlayingState && !m_started && !m_desiredPaused)
                return;
            emit pausedChanged(s != QMediaPlayer::PlayingState);
        });
        connect(&m_player, &QMediaPlayer::durationChanged, this, [this](qint64 ms) {
            if (ms > 0)
                emit durationChanged(ms / 1000.0);
        });
    }

    // shortcut: titre et User-Agent ignorés (QMediaPlayer n'a pas d'en-têtes HTTP) ; la
    // lecture passe surtout par le fichier téléchargé, le flux n'est qu'un repli.
    bool load(const QString &target, const QString &, const QString &userAgent, bool paused) override
    {
        QUrl url = target.contains(QLatin1String("://")) ? QUrl(target) : QUrl::fromLocalFile(target);
        if (!url.isValid())
            return false;
        ++m_loadSeq;
        m_desiredPaused = paused;
        if (!paused)
            ensureRoute();
        m_active = false;  // pas de signal pour le morceau remplacé
        m_player.stop();
        m_proxy.clear();
        const QString scheme = url.scheme().toLower();
        if (!userAgent.isEmpty() && (scheme == QLatin1String("https") || scheme == QLatin1String("http"))) {
            const QUrl proxied = m_proxy.registerStream(url, userAgent);
            if (proxied.isValid())
                url = proxied;
        }
        m_started = false;
        m_active = true;
        m_player.setSource(url);
        paused ? m_player.pause() : m_player.play();
        return true;
    }

    void stop() override
    {
        ++m_loadSeq;
        m_desiredPaused = true;
        m_active = false;
        m_started = false;
        m_player.stop();
        m_proxy.clear();
    }

    void setPaused(bool paused) override
    {
        m_desiredPaused = paused;
        if (!paused)
            ensureRoute();
        paused ? m_player.pause() : m_player.play();
    }

    void togglePause() override { setPaused(m_player.playbackState() == QMediaPlayer::PlayingState); }

    void seek(double seconds) override
    {
        m_player.setPosition(qint64(qMax(0.0, seconds) * 1000));
        emit restarted();
    }

    void setVolume(double volume) override { m_output.setVolume(float(qBound(0.0, volume / 100.0, 1.0))); }
    void setSpeed(double speed) override { m_player.setPlaybackRate(speed); }
    double position() const override { return m_player.position() / 1000.0; }

    QList<AudioDevice> audioDevices() const override
    {
        QList<AudioDevice> out;
        const QAudioDevice def = QMediaDevices::defaultAudioOutput();
        const QString defLabel = def.isNull() ? QStringLiteral("Automatique (système)")
                                              : QStringLiteral("Automatique (%1)").arg(def.description());
        out.append({QStringLiteral("auto"), defLabel, true});
        for (const QAudioDevice &dev : QMediaDevices::audioOutputs()) {
            const QString id = encodeDeviceId(dev.id());
            if (id.isEmpty())
                continue;
            const QString desc = dev.description().trimmed();
            out.append({id, desc.isEmpty() ? QStringLiteral("Sortie audio") : desc, false});
        }
        return out;
    }

    QString currentAudioDevice() const override
    {
        return m_selectedDeviceId.isEmpty() ? QStringLiteral("auto") : m_selectedDeviceId;
    }

    QString currentAudioDeviceName() const override
    {
        const QAudioDevice active = m_output.device();
        if (!active.isNull() && !active.description().trimmed().isEmpty())
            return active.description().trimmed();
        const QAudioDevice def = QMediaDevices::defaultAudioOutput();
        return def.isNull() ? QStringLiteral("Sortie système") : def.description().trimmed();
    }

    void setAudioDevice(const QString &deviceId) override
    {
        m_selectedDeviceId = deviceId.trimmed().isEmpty() ? QStringLiteral("auto") : deviceId.trimmed();
        applyCurrentDevice();
        emit audioDevicesChanged();
    }

    void refreshAudioDevices() override
    {
        applyCurrentDevice();
        emit audioDevicesChanged();
    }

private:
    void ensureRoute()
    {
#ifdef Q_OS_ANDROID
        if (!m_routeEnsured) {
            AndroidBridge::ensureMediaAudioRoute();
            m_routeEnsured = true;
        }
#endif
        if (m_selectedDeviceId.isEmpty() || m_selectedDeviceId == QLatin1String("auto")) {
            const QAudioDevice def = QMediaDevices::defaultAudioOutput();
            if (!def.isNull() && m_output.device().id() != def.id())
                m_output.setDevice(def);
        }
    }

    void applyCurrentDevice()
    {
        const QAudioDevice def = QMediaDevices::defaultAudioOutput();
        if (m_selectedDeviceId.isEmpty() || m_selectedDeviceId == QLatin1String("auto")) {
            if (!def.isNull() && m_output.device().id() != def.id())
                m_output.setDevice(def);
            return;
        }
        for (const QAudioDevice &dev : QMediaDevices::audioOutputs()) {
            if (encodeDeviceId(dev.id()) == m_selectedDeviceId) {
                if (m_output.device().id() != dev.id())
                    m_output.setDevice(dev);
                return;
            }
        }
        // Périphérique débranché : retour immédiat sur la sortie par défaut.
        if (!def.isNull() && m_output.device().id() != def.id())
            m_output.setDevice(def);
    }

    Database *m_db = nullptr;
    QMediaDevices m_mediaDevices;
    LocalStreamProxy m_proxy;
    QAudioOutput m_output;  // déclarée avant : détruite après le lecteur qui l'utilise
    QMediaPlayer m_player;
    QString m_selectedDeviceId;
    quint64 m_loadSeq = 0;
    bool m_active = false;       // un morceau est chargé et ses signaux comptent
    bool m_started = false;      // « loaded » déjà émis pour ce morceau
    bool m_desiredPaused = true;
    bool m_routeEnsured = false;
};

}  // namespace

AudioEngine *AudioEngine::create(Database *db, double volume, QObject *parent)
{
    return new QtEngine(db, volume, parent);
}
