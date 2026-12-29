#include "AndroidBridge.h"

#include <QCoreApplication>
#include <QJniObject>
#include <QPointer>
#include <QThreadPool>
#include <QtCore/qcoreapplication_platform.h>

namespace {

constexpr char kClass[] = "io/github/killex8569/orpheus/OrpheusAndroid";
constexpr char kCtxToString[] = "(Landroid/content/Context;)Ljava/lang/String;";

QString callString(const char *method)
{
    // Référence locale gardée le temps de l'appel, relue à chaque fois pour ne pas
    // pointer vers une Activity détruite si Android recrée QtActivity.
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    return QJniObject::callStaticObjectMethod(kClass, method, kCtxToString, ctx.object()).toString();
}

// Appel Java bloquant (décompression, réseau) dans un thread de travail ; réponse dans
// le thread principal.
void runBlocking(QObject *receiver, const char *method, std::function<void(QString)> done)
{
    QPointer<QObject> guard = receiver;
    QThreadPool::globalInstance()->start([guard, method, done] {
        const QString result = callString(method);
        QMetaObject::invokeMethod(
            qApp, [guard, done, result] {
                if (guard)
                    done(result);
            },
            Qt::QueuedConnection);
    });
}

}  // namespace

namespace AndroidBridge {

YtDlpLaunch ytdlpLaunch()
{
    // Mêmes chemins et variables que YoutubeDL.execute() (youtubedl-android 0.18.1).
    static const YtDlpLaunch launch = [] {
        const QString lib = callString("nativeLibDir");
        const QString base = callString("noBackupDir") + "/youtubedl-android";
        const QString cache = callString("cacheDir");
        const QString python = base + "/packages/python";
        YtDlpLaunch l;
        l.python = lib + "/libpython.so";
        l.script = base + "/yt-dlp/yt-dlp";
        l.quickjs = lib + "/libqjs.so";
        l.extraArgs = {"--ffmpeg-location", lib + "/libffmpeg.so", "--cache-dir", cache + "/yt-dlp"};
        l.env = QProcessEnvironment::systemEnvironment();
        l.env.insert("LD_LIBRARY_PATH", python + "/usr/lib:" + base + "/packages/ffmpeg/usr/lib:" + base
                                            + "/packages/aria2c/usr/lib");
        l.env.insert("SSL_CERT_FILE", python + "/usr/etc/tls/cert.pem");
        l.env.insert("PATH", l.env.value("PATH") + ":" + lib);
        l.env.insert("PYTHONHOME", python + "/usr");
        l.env.insert("HOME", python + "/usr");
        l.env.insert("TMPDIR", cache);
        return l;
    }();
    return launch;
}

void initYtDlp(QObject *receiver, std::function<void(QString)> done)
{
    runBlocking(receiver, "initYtDlp", std::move(done));
}

void updateYtDlp(QObject *receiver, std::function<void(QString, bool)> done)
{
    // Réponse Java : « ok:message » ou « error:message ».
    runBlocking(receiver, "updateYtDlp", [done](QString r) { done(r.section(':', 1), r.startsWith(QLatin1String("ok:"))); });
}

void setMulticastLock(bool on)
{
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    QJniObject::callStaticMethod<void>(kClass, "setMulticastLock", "(Landroid/content/Context;Z)V", ctx.object(), jboolean(on));
}

void updateMedia(const QString &title, const QString &artist, const QString &cover, bool playing, double position,
                 double duration, bool shuffle, int repeat)
{
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    QJniObject::callStaticMethod<void>(
        kClass, "updateMedia",
        "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;ZJJZI)V", ctx.object(),
        QJniObject::fromString(title).object<jstring>(), QJniObject::fromString(artist).object<jstring>(),
        QJniObject::fromString(cover).object<jstring>(), jboolean(playing), jlong(position * 1000),
        jlong(duration * 1000), jboolean(shuffle), jint(repeat));
}

void requestNotificationPermission()
{
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    QJniObject::callStaticMethod<void>(kClass, "requestNotificationPermission", "(Landroid/content/Context;)V", ctx.object());
}

QString sharedStorage()
{
    // QStandardPaths ne donne que les dossiers propres à l'application.
    return QJniObject::callStaticObjectMethod("android/os/Environment", "getExternalStorageDirectory", "()Ljava/io/File;").toString();
}

bool requestStoragePermission()
{
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    return QJniObject::callStaticMethod<jboolean>(kClass, "requestStoragePermission", "(Landroid/content/Context;)Z", ctx.object());
}

bool hasAudioPermission()
{
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    return QJniObject::callStaticMethod<jboolean>(kClass, "hasAudioPermission", "(Landroid/content/Context;)Z", ctx.object());
}

bool requestAudioPermission()
{
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    return QJniObject::callStaticMethod<jboolean>(kClass, "requestAudioPermission", "(Landroid/content/Context;)Z", ctx.object());
}

void scanLocalAudio(QObject *receiver, const QString &coversDir, std::function<void(QString)> done)
{
    QPointer<QObject> guard = receiver;
    QThreadPool::globalInstance()->start([guard, coversDir, done = std::move(done)] {
        const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
        const QString json = QJniObject::callStaticObjectMethod(
                                 kClass, "scanLocalAudio",
                                 "(Landroid/content/Context;Ljava/lang/String;)Ljava/lang/String;", ctx.object(),
                                 QJniObject::fromString(coversDir).object<jstring>())
                                 .toString();
        QMetaObject::invokeMethod(
            qApp, [guard, done, json] {
                if (guard)
                    done(json);
            },
            Qt::QueuedConnection);
    });
}

QString updatesCacheDir()
{
    return callString("updatesCacheDir");
}

bool canInstallPackages()
{
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    return QJniObject::callStaticMethod<jboolean>(kClass, "canInstallPackages", "(Landroid/content/Context;)Z", ctx.object());
}

QString installApk(const QString &apkPath)
{
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    return QJniObject::callStaticObjectMethod(
               kClass, "installApk",
               "(Landroid/content/Context;Ljava/lang/String;)Ljava/lang/String;", ctx.object(),
               QJniObject::fromString(apkPath).object<jstring>())
        .toString();
}

void showSpotifyLogin()
{
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    QJniObject::callStaticMethod<void>(kClass, "showSpotifyLogin", "(Landroid/content/Context;)V", ctx.object());
}

void shareText(const QString &title, const QString &text)
{
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    QJniObject::callStaticMethod<void>(
        kClass, "shareText",
        "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)V", ctx.object(),
        QJniObject::fromString(title).object<jstring>(), QJniObject::fromString(text).object<jstring>());
}

QString consumePendingDeepLink()
{
    return QJniObject::callStaticObjectMethod(kClass, "consumePendingDeepLink", "()Ljava/lang/String;").toString();
}

void ensureMediaAudioRoute()
{
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    QJniObject::callStaticMethod<void>(kClass, "ensureMediaAudioRoute", "(Landroid/content/Context;)V", ctx.object());
}

void saveSessionSetting(const QString &key, const QString &value)
{
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    QJniObject::callStaticMethod<void>(
        kClass, "saveSessionSetting", "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)V",
        ctx.object(), QJniObject::fromString(key).object<jstring>(), QJniObject::fromString(value).object<jstring>());
}

QString loadSessionSetting(const QString &key)
{
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    return QJniObject::callStaticObjectMethod(
               kClass, "loadSessionSetting", "(Landroid/content/Context;Ljava/lang/String;)Ljava/lang/String;",
               ctx.object(), QJniObject::fromString(key).object<jstring>())
        .toString();
}

void removeSessionSetting(const QString &key)
{
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    QJniObject::callStaticMethod<void>(
        kClass, "removeSessionSetting", "(Landroid/content/Context;Ljava/lang/String;)V",
        ctx.object(), QJniObject::fromString(key).object<jstring>());
}

void moveTaskToBack()
{
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    QJniObject::callStaticMethod<void>(kClass, "moveTaskToBack", "(Landroid/content/Context;)V", ctx.object());
}

}  // namespace AndroidBridge
