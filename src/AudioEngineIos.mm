// Lecture audio native iOS par AVFoundation (AVPlayer) : zéro dépendance Qt Multimedia / FFmpeg,
// support des flux HTTP avec User-Agent personnalisé, fichiers locaux .m4a/.mp3/.flac et HLS.

#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <Foundation/Foundation.h>

#include <QCoreApplication>
#include <QMetaObject>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <algorithm>
#include <cmath>
#include <functional>

#include "AudioEngine.h"
#include "IosBridge.h"

namespace {

static void *kItemStatusCtx = &kItemStatusCtx;
static void *kItemDurationCtx = &kItemDurationCtx;
static void *kPlayerTimeControlCtx = &kPlayerTimeControlCtx;

NSString *toNSString(const QString &s)
{
    return [NSString stringWithUTF8String:s.toUtf8().constData()];
}

QString fromNSString(NSString *s)
{
    return s ? QString::fromUtf8([s UTF8String]) : QString();
}

}  // namespace

@interface OrpheusAvObserver : NSObject {
@public
    std::function<void()> onReady;
    std::function<void(double)> onDuration;
    std::function<void(bool)> onPaused;
    std::function<void(bool, QString)> onFinished;
    std::function<void(NSUInteger)> onRouteChange;
}
@property (nonatomic, strong) AVPlayer *player;
@property (nonatomic, strong) AVPlayerItem *currentItem;
@property (nonatomic, assign) BOOL observingPlayer;
@property (nonatomic, assign) BOOL observingItem;
@property (nonatomic, assign) BOOL observingRoute;

- (void)attachPlayer:(AVPlayer *)player;
- (void)attachItem:(AVPlayerItem *)item;
- (void)detachItem;
- (void)detachAll;
@end

@implementation OrpheusAvObserver

- (void)attachPlayer:(AVPlayer *)player
{
    if (self.observingPlayer && self.player) {
        [self.player removeObserver:self forKeyPath:@"timeControlStatus" context:kPlayerTimeControlCtx];
        self.observingPlayer = NO;
    }
    if (!self.observingRoute) {
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(handleRouteChange:)
                                                     name:AVAudioSessionRouteChangeNotification
                                                   object:nil];
        self.observingRoute = YES;
    }
    self.player = player;
    if (player) {
        [player addObserver:self
                 forKeyPath:@"timeControlStatus"
                    options:NSKeyValueObservingOptionNew
                    context:kPlayerTimeControlCtx];
        self.observingPlayer = YES;
    }
}

- (void)attachItem:(AVPlayerItem *)item
{
    [self detachItem];
    if (!item)
        return;
    self.currentItem = item;
    [item addObserver:self
           forKeyPath:@"status"
              options:NSKeyValueObservingOptionNew
              context:kItemStatusCtx];
    [item addObserver:self
           forKeyPath:@"duration"
              options:NSKeyValueObservingOptionNew
              context:kItemDurationCtx];
    NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
    [nc addObserver:self
           selector:@selector(handleEnd:)
               name:AVPlayerItemDidPlayToEndTimeNotification
             object:item];
    [nc addObserver:self
           selector:@selector(handleFailure:)
               name:AVPlayerItemFailedToPlayToEndTimeNotification
             object:item];
    self.observingItem = YES;
}

- (void)detachItem
{
    if (!self.observingItem || !self.currentItem) {
        self.currentItem = nil;
        self.observingItem = NO;
        return;
    }
    AVPlayerItem *item = self.currentItem;
    self.currentItem = nil;
    self.observingItem = NO;
    [item removeObserver:self forKeyPath:@"status" context:kItemStatusCtx];
    [item removeObserver:self forKeyPath:@"duration" context:kItemDurationCtx];
    NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
    [nc removeObserver:self name:AVPlayerItemDidPlayToEndTimeNotification object:item];
    [nc removeObserver:self name:AVPlayerItemFailedToPlayToEndTimeNotification object:item];
}

- (void)detachAll
{
    [self detachItem];
    if (self.observingRoute) {
        [[NSNotificationCenter defaultCenter] removeObserver:self
                                                        name:AVAudioSessionRouteChangeNotification
                                                      object:nil];
        self.observingRoute = NO;
    }
    if (self.observingPlayer && self.player) {
        [self.player removeObserver:self forKeyPath:@"timeControlStatus" context:kPlayerTimeControlCtx];
        self.observingPlayer = NO;
    }
    self.player = nil;
    onReady = {};
    onDuration = {};
    onPaused = {};
    onFinished = {};
    onRouteChange = {};
}

- (void)dealloc
{
    [self detachAll];
}

- (void)observeValueForKeyPath:(NSString *)keyPath
                      ofObject:(id)object
                        change:(NSDictionary<NSKeyValueChangeKey, id> *)change
                       context:(void *)context
{
    (void)keyPath;
    (void)change;
    if (context == kItemStatusCtx) {
        if (object != self.currentItem)
            return;
        AVPlayerItem *item = self.currentItem;
        if (item.status == AVPlayerItemStatusReadyToPlay) {
            if (onReady)
                onReady();
        } else if (item.status == AVPlayerItemStatusFailed) {
            const QString msg = item.error ? fromNSString(item.error.localizedDescription)
                                           : QStringLiteral("fichier illisible");
            if (onFinished)
                onFinished(true, msg.isEmpty() ? QStringLiteral("fichier illisible") : msg);
        }
    } else if (context == kItemDurationCtx) {
        if (object != self.currentItem)
            return;
        const CMTime d = self.currentItem.duration;
        if (CMTIME_IS_NUMERIC(d)) {
            const double secs = CMTimeGetSeconds(d);
            if (std::isfinite(secs) && secs > 0.0 && onDuration)
                onDuration(secs);
        }
    } else if (context == kPlayerTimeControlCtx) {
        if (object != self.player)
            return;
        const bool paused = (self.player.timeControlStatus == AVPlayerTimeControlStatusPaused);
        if (onPaused)
            onPaused(paused);
    } else {
        [super observeValueForKeyPath:keyPath ofObject:object change:change context:context];
    }
}

- (void)handleEnd:(NSNotification *)note
{
    if (note.object != self.currentItem)
        return;
    if (onFinished)
        onFinished(false, {});
}

- (void)handleFailure:(NSNotification *)note
{
    if (note.object != self.currentItem)
        return;
    NSError *err = note.userInfo[AVPlayerItemFailedToPlayToEndTimeErrorKey];
    const QString msg = err ? fromNSString(err.localizedDescription)
                            : QStringLiteral("erreur de lecture");
    if (onFinished)
        onFinished(true, msg.isEmpty() ? QStringLiteral("erreur de lecture") : msg);
}

- (void)handleRouteChange:(NSNotification *)note
{
    const NSUInteger reason = [note.userInfo[AVAudioSessionRouteChangeReasonKey] unsignedIntegerValue];
    if (onRouteChange)
        onRouteChange(reason);
}

@end

namespace {

class IosEngine : public AudioEngine {
public:
    IosEngine(double volume, QObject *parent)
        : AudioEngine(parent), m_player([[AVPlayer alloc] init]), m_observer([[OrpheusAvObserver alloc] init])
    {
        setVolume(volume);
        m_player.automaticallyWaitsToMinimizeStalling = YES;

        QPointer<IosEngine> guard(this);
        m_observer->onReady = [guard] {
            QMetaObject::invokeMethod(
                qApp, [guard] {
                    if (!guard || !guard->m_active || guard->m_started)
                        return;
                    guard->m_started = true;
                    emit guard->loaded();
                    emit guard->restarted();
                },
                Qt::QueuedConnection);
        };
        m_observer->onDuration = [guard](double secs) {
            QMetaObject::invokeMethod(
                qApp, [guard, secs] {
                    if (guard && guard->m_active && secs > 0.0)
                        emit guard->durationChanged(secs);
                },
                Qt::QueuedConnection);
        };
        m_observer->onPaused = [guard](bool paused) {
            QMetaObject::invokeMethod(
                qApp, [guard, paused] {
                    if (guard && guard->m_active)
                        emit guard->pausedChanged(paused);
                },
                Qt::QueuedConnection);
        };
        m_observer->onFinished = [guard](bool error, QString msg) {
            QMetaObject::invokeMethod(
                qApp, [guard, error, msg] {
                    if (!guard || !guard->m_active)
                        return;
                    guard->m_active = false;
                    emit guard->finished(error, msg);
                },
                Qt::QueuedConnection);
        };
        m_observer->onRouteChange = [guard](NSUInteger reason) {
            QMetaObject::invokeMethod(
                qApp, [guard, reason] {
                    if (!guard)
                        return;
                    if (reason == AVAudioSessionRouteChangeReasonNewDeviceAvailable
                        || reason == AVAudioSessionRouteChangeReasonCategoryChange
                        || reason == AVAudioSessionRouteChangeReasonOverride) {
                        IosBridge::configureAudioSession(false);
                    }
                    emit guard->audioDevicesChanged();
                },
                Qt::QueuedConnection);
        };
        [m_observer attachPlayer:m_player];
    }

    ~IosEngine() override
    {
        m_active = false;
        [m_observer detachAll];
        [m_player pause];
        [m_player replaceCurrentItemWithPlayerItem:nil];
    }

    bool load(const QString &target, const QString &, const QString &userAgent, bool paused) override
    {
        if (target.isEmpty())
            return false;
        NSURL *url = nil;
        AVPlayerItem *item = nil;
        if (target.contains(QLatin1String("://"))) {
            const QUrl qurl(target);
            if (!qurl.isValid())
                return false;
            if (qurl.isLocalFile()) {
                url = [NSURL fileURLWithPath:toNSString(qurl.toLocalFile())];
                item = [AVPlayerItem playerItemWithURL:url];
            } else {
                url = [NSURL URLWithString:toNSString(target)];
                if (!url)
                    return false;
                if (!userAgent.isEmpty()) {
                    NSDictionary *headers = @{@"User-Agent": toNSString(userAgent)};
                    AVURLAsset *asset = [AVURLAsset URLAssetWithURL:url
                                                            options:@{@"AVURLAssetHTTPHeaderFieldsKey": headers}];
                    item = [AVPlayerItem playerItemWithAsset:asset];
                } else {
                    item = [AVPlayerItem playerItemWithURL:url];
                }
            }
        } else {
            url = [NSURL fileURLWithPath:toNSString(target)];
            if (!url)
                return false;
            item = [AVPlayerItem playerItemWithURL:url];
        }
        if (!item)
            return false;
        item.audioTimePitchAlgorithm = AVAudioTimePitchAlgorithmSpectral;
        item.preferredForwardBufferDuration = 15.0;

        m_active = false;
        m_started = false;
        m_desiredPaused = paused;
        [m_player pause];
        [m_observer attachItem:item];
        [m_player replaceCurrentItemWithPlayerItem:item];
        m_active = true;
        if (paused) {
            [m_player pause];
            emit pausedChanged(true);
        } else {
            IosBridge::configureAudioSession(true);
            m_player.rate = float(m_speed);
            emit pausedChanged(false);
        }
        return true;
    }

    void stop() override
    {
        m_active = false;
        m_started = false;
        m_desiredPaused = true;
        [m_player pause];
        [m_observer detachItem];
        [m_player replaceCurrentItemWithPlayerItem:nil];
    }

    void setPaused(bool paused) override
    {
        m_desiredPaused = paused;
        if (paused) {
            [m_player pause];
        } else {
            IosBridge::configureAudioSession(true);
            m_player.rate = float(m_speed);
        }
    }

    void togglePause() override
    {
        const bool isPlaying = (m_player.timeControlStatus != AVPlayerTimeControlStatusPaused);
        setPaused(isPlaying);
    }

    void seek(double seconds) override
    {
        const CMTime target = CMTimeMakeWithSeconds(std::max(0.0, seconds), 600);
        [m_player seekToTime:target toleranceBefore:kCMTimeZero toleranceAfter:kCMTimeZero];
        emit restarted();
    }

    void setVolume(double volume) override
    {
        m_player.volume = float(qBound(0.0, volume / 100.0, 1.0));
    }

    void setSpeed(double speed) override
    {
        m_speed = qBound(0.5, speed, 2.0);
        if (!m_desiredPaused && m_player.timeControlStatus != AVPlayerTimeControlStatusPaused)
            m_player.rate = float(m_speed);
    }

    double position() const override
    {
        const CMTime t = [m_player currentTime];
        if (!CMTIME_IS_NUMERIC(t))
            return 0.0;
        const double secs = CMTimeGetSeconds(t);
        return (std::isfinite(secs) && secs > 0.0) ? secs : 0.0;
    }

    QList<AudioDevice> audioDevices() const override
    {
        return {{QStringLiteral("auto"), IosBridge::currentAudioOutputName(), true}};
    }

    QString currentAudioDevice() const override { return QStringLiteral("auto"); }
    QString currentAudioDeviceName() const override { return IosBridge::currentAudioOutputName(); }
    void refreshAudioDevices() override { emit audioDevicesChanged(); }

private:
    AVPlayer *m_player = nil;
    OrpheusAvObserver *m_observer = nil;
    double m_speed = 1.0;
    bool m_active = false;
    bool m_started = false;
    bool m_desiredPaused = true;
};

}  // namespace

AudioEngine *AudioEngine::create(Database *, double volume, QObject *parent)
{
    return new IosEngine(volume, parent);
}
