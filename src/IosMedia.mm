// iOS : session audio arrière-plan (AVAudioSession), écran verrouillé / Centre de contrôle
// (MPNowPlayingInfoCenter & MPRemoteCommandCenter) et liens profonds (orpheus://collab).

#import <AVFoundation/AVFoundation.h>
#import <Foundation/Foundation.h>
#import <MediaPlayer/MediaPlayer.h>
#import <UIKit/UIKit.h>

#include <QCoreApplication>
#include <QEvent>
#include <QFileOpenEvent>
#include <QMetaObject>
#include <QPointer>
#include <QUrl>
#include <QVariantList>
#include <algorithm>

#include "Backend.h"

namespace {

QPointer<Backend> g_backend;
bool g_pausedByInterruption = false;
NSString *g_cachedCoverUrl = nil;
UIImage *g_cachedCoverImage = nil;
NSURLSessionDataTask *g_coverTask = nil;

NSString *toNSString(const QString &s)
{
    return [NSString stringWithUTF8String:s.toUtf8().constData()];
}

void activateAudioSession()
{
    AVAudioSession *session = [AVAudioSession sharedInstance];
    NSError *err = nil;
    [session setCategory:AVAudioSessionCategoryPlayback error:&err];
    if (err)
        NSLog(@"Orpheus AVAudioSession setCategory error: %@", err.localizedDescription);
    err = nil;
    [session setActive:YES error:&err];
    if (err)
        NSLog(@"Orpheus AVAudioSession setActive error: %@", err.localizedDescription);
}

void applyNowPlaying(const QString &title, const QString &artist, const QString &cover,
                     bool playing, double position, double duration, UIImage *artworkImage)
{
    MPNowPlayingInfoCenter *center = [MPNowPlayingInfoCenter defaultCenter];
    if (title.isEmpty()) {
        center.nowPlayingInfo = nil;
        return;
    }
    NSMutableDictionary *info = [NSMutableDictionary dictionary];
    info[MPMediaItemPropertyTitle] = toNSString(title);
    if (!artist.isEmpty())
        info[MPMediaItemPropertyArtist] = toNSString(artist);
    if (duration > 0)
        info[MPMediaItemPropertyPlaybackDuration] = @(duration);
    info[MPNowPlayingInfoPropertyElapsedPlaybackTime] = @(std::max(0.0, position));
    info[MPNowPlayingInfoPropertyPlaybackRate] = playing ? @1.0 : @0.0;
    if (artworkImage) {
        CGSize size = artworkImage.size;
        UIImage *img = artworkImage;
        MPMediaItemArtwork *artwork =
            [[MPMediaItemArtwork alloc] initWithBoundsSize:size
                                            requestHandler:^UIImage *(CGSize) { return img; }];
        info[MPMediaItemPropertyArtwork] = artwork;
    }
    center.nowPlayingInfo = info;
    (void)cover;
}

void updateNowPlaying(const QString &title, const QString &artist, const QString &cover,
                      bool playing, double position, double duration)
{
    if (playing)
        activateAudioSession();

    NSString *nsCover = toNSString(cover);
    if (cover.isEmpty()) {
        g_cachedCoverUrl = nil;
        g_cachedCoverImage = nil;
        applyNowPlaying(title, artist, cover, playing, position, duration, nil);
        return;
    }
    if (g_cachedCoverUrl && [g_cachedCoverUrl isEqualToString:nsCover]) {
        applyNowPlaying(title, artist, cover, playing, position, duration, g_cachedCoverImage);
        return;
    }

    // Met à jour tout de suite les métadonnées texte, puis attache la pochette dès qu'elle est prête.
    applyNowPlaying(title, artist, cover, playing, position, duration, nil);

    if (g_coverTask) {
        [g_coverTask cancel];
        g_coverTask = nil;
    }
    g_cachedCoverUrl = [nsCover copy];
    g_cachedCoverImage = nil;

    if (cover.startsWith(QLatin1String("file://"))) {
        const QString localPath = QUrl(cover).toLocalFile();
        NSString *nsPath = toNSString(localPath);
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
            UIImage *img = [UIImage imageWithContentsOfFile:nsPath];
            dispatch_async(dispatch_get_main_queue(), ^{
                if (g_cachedCoverUrl && [g_cachedCoverUrl isEqualToString:nsCover] && img) {
                    g_cachedCoverImage = img;
                    applyNowPlaying(title, artist, cover, playing, position, duration, img);
                }
            });
        });
    } else if (cover.startsWith(QLatin1String("http://")) || cover.startsWith(QLatin1String("https://"))) {
        NSURL *url = [NSURL URLWithString:nsCover];
        if (!url)
            return;
        g_coverTask = [NSURLSession.sharedSession
            dataTaskWithURL:url
          completionHandler:^(NSData *data, NSURLResponse *, NSError *error) {
              if (error || !data)
                  return;
              UIImage *img = [UIImage imageWithData:data];
              if (!img)
                  return;
              dispatch_async(dispatch_get_main_queue(), ^{
                  g_coverTask = nil;
                  if (g_cachedCoverUrl && [g_cachedCoverUrl isEqualToString:nsCover]) {
                      g_cachedCoverImage = img;
                      applyNowPlaying(title, artist, cover, playing, position, duration, img);
                  }
              });
          }];
        [g_coverTask resume];
    }
}

class DeepLinkFilter : public QObject {
public:
    explicit DeepLinkFilter(Backend *backend) : QObject(backend), m_backend(backend) {}

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override
    {
        if (ev->type() == QEvent::FileOpen) {
            auto *fo = static_cast<QFileOpenEvent *>(ev);
            const QString u = fo->url().toString();
            if (!u.isEmpty() && m_backend)
                m_backend->handleDeepLink(u);
            return true;
        }
        return QObject::eventFilter(obj, ev);
    }

private:
    QPointer<Backend> m_backend;
};

void setupRemoteCommands()
{
    MPRemoteCommandCenter *rcc = [MPRemoteCommandCenter sharedCommandCenter];

    rcc.playCommand.enabled = YES;
    [rcc.playCommand addTargetWithHandler:^MPRemoteCommandHandlerStatus(MPRemoteCommandEvent *) {
        QMetaObject::invokeMethod(
            qApp, [] {
                if (g_backend && g_backend->paused())
                    g_backend->togglePlay();
            },
            Qt::QueuedConnection);
        return MPRemoteCommandHandlerStatusSuccess;
    }];

    rcc.pauseCommand.enabled = YES;
    [rcc.pauseCommand addTargetWithHandler:^MPRemoteCommandHandlerStatus(MPRemoteCommandEvent *) {
        QMetaObject::invokeMethod(
            qApp, [] {
                if (g_backend && !g_backend->paused())
                    g_backend->togglePlay();
            },
            Qt::QueuedConnection);
        return MPRemoteCommandHandlerStatusSuccess;
    }];

    rcc.togglePlayPauseCommand.enabled = YES;
    [rcc.togglePlayPauseCommand addTargetWithHandler:^MPRemoteCommandHandlerStatus(MPRemoteCommandEvent *) {
        QMetaObject::invokeMethod(
            qApp, [] {
                if (g_backend)
                    g_backend->togglePlay();
            },
            Qt::QueuedConnection);
        return MPRemoteCommandHandlerStatusSuccess;
    }];

    rcc.nextTrackCommand.enabled = YES;
    [rcc.nextTrackCommand addTargetWithHandler:^MPRemoteCommandHandlerStatus(MPRemoteCommandEvent *) {
        QMetaObject::invokeMethod(
            qApp, [] {
                if (g_backend)
                    g_backend->next();
            },
            Qt::QueuedConnection);
        return MPRemoteCommandHandlerStatusSuccess;
    }];

    rcc.previousTrackCommand.enabled = YES;
    [rcc.previousTrackCommand addTargetWithHandler:^MPRemoteCommandHandlerStatus(MPRemoteCommandEvent *) {
        QMetaObject::invokeMethod(
            qApp, [] {
                if (g_backend)
                    g_backend->prev();
            },
            Qt::QueuedConnection);
        return MPRemoteCommandHandlerStatusSuccess;
    }];

    rcc.changePlaybackPositionCommand.enabled = YES;
    [rcc.changePlaybackPositionCommand addTargetWithHandler:^MPRemoteCommandHandlerStatus(MPRemoteCommandEvent *event) {
        auto *posEvent = static_cast<MPChangePlaybackPositionCommandEvent *>(event);
        const double secs = posEvent.positionTime;
        QMetaObject::invokeMethod(
            qApp, [secs] {
                if (g_backend)
                    g_backend->seek(secs);
            },
            Qt::QueuedConnection);
        return MPRemoteCommandHandlerStatusSuccess;
    }];
}

void setupAudioSessionObservers()
{
    NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];

    [nc addObserverForName:AVAudioSessionInterruptionNotification
                    object:nil
                     queue:[NSOperationQueue mainQueue]
                usingBlock:^(NSNotification *note) {
                    const NSUInteger type =
                        [note.userInfo[AVAudioSessionInterruptionTypeKey] unsignedIntegerValue];
                    if (type == AVAudioSessionInterruptionTypeBegan) {
                        QMetaObject::invokeMethod(
                            qApp, [] {
                                if (g_backend && g_backend->hasTrack() && !g_backend->paused()) {
                                    g_pausedByInterruption = true;
                                    g_backend->togglePlay();
                                }
                            },
                            Qt::QueuedConnection);
                    } else if (type == AVAudioSessionInterruptionTypeEnded) {
                        const NSUInteger options =
                            [note.userInfo[AVAudioSessionInterruptionOptionKey] unsignedIntegerValue];
                        if (options & AVAudioSessionInterruptionOptionShouldResume) {
                            QMetaObject::invokeMethod(
                                qApp, [] {
                                    if (g_pausedByInterruption && g_backend && g_backend->hasTrack()
                                        && g_backend->paused()) {
                                        g_pausedByInterruption = false;
                                        activateAudioSession();
                                        g_backend->togglePlay();
                                    }
                                },
                                Qt::QueuedConnection);
                        } else {
                            g_pausedByInterruption = false;
                        }
                    }
                }];

    [nc addObserverForName:AVAudioSessionRouteChangeNotification
                    object:nil
                     queue:[NSOperationQueue mainQueue]
                usingBlock:^(NSNotification *note) {
                    const NSUInteger reason =
                        [note.userInfo[AVAudioSessionRouteChangeReasonKey] unsignedIntegerValue];
                    if (reason == AVAudioSessionRouteChangeReasonOldDeviceUnavailable) {
                        QMetaObject::invokeMethod(
                            qApp, [] {
                                if (g_backend && g_backend->hasTrack() && !g_backend->paused())
                                    g_backend->togglePlay();
                            },
                            Qt::QueuedConnection);
                    }
                }];
}

}  // namespace

void setupIosMedia(Backend *backend)
{
    g_backend = backend;
    activateAudioSession();
    setupRemoteCommands();
    setupAudioSessionObservers();
    qApp->installEventFilter(new DeepLinkFilter(backend));

    auto update = [backend](bool force) {
        static QVariantList last;
        const QString title = backend->hasTrack() ? backend->title() : QString();
        const bool playing = !backend->paused() || backend->loading();
        const QVariantList now{title, backend->artist(), backend->cover(), playing, backend->loading(),
                               backend->duration()};
        if (now == last && !force)
            return;
        last = now;
        updateNowPlaying(title, backend->artist(), backend->cover(), playing,
                         backend->position(), backend->duration());
    };

    QObject::connect(backend, &Backend::trackChanged, backend, [update] { update(false); });
    QObject::connect(backend, &Backend::playerChanged, backend, [update] { update(false); });
    QObject::connect(backend, &Backend::seeked, backend, [update] { update(true); });
}
