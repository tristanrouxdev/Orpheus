#include "IosBridge.h"

#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#import <WebKit/WebKit.h>

#include <QCoreApplication>
#include <QMetaObject>
#include <QPointer>
#include <algorithm>
#include <cmath>
#include <memory>

namespace {

UIWindow *activeWindow()
{
    NSSet<UIScene *> *scenes = UIApplication.sharedApplication.connectedScenes;
    UIWindow *fallback = nil;
    for (UIScene *scene in scenes) {
        if (![scene isKindOfClass:[UIWindowScene class]])
            continue;
        UIWindowScene *windowScene = static_cast<UIWindowScene *>(scene);
        for (UIWindow *win in windowScene.windows) {
            if (!fallback)
                fallback = win;
            if (win.isKeyWindow)
                return win;
        }
    }
    return fallback;
}

UIViewController *topViewController()
{
    UIWindow *win = activeWindow();
    UIViewController *vc = win ? win.rootViewController : nil;
    while (vc && vc.presentedViewController)
        vc = vc.presentedViewController;
    return vc;
}

NSString *toNSString(const QString &s)
{
    return [NSString stringWithUTF8String:s.toUtf8().constData()];
}

QString fromNSString(NSString *s)
{
    return s ? QString::fromUtf8([s UTF8String]) : QString();
}

}  // namespace

@interface OrpheusSpotifyLoginController : UIViewController <WKNavigationDelegate, WKHTTPCookieStoreObserver>
@property (nonatomic, strong) WKWebView *webView;
@property (nonatomic, assign) BOOL delivered;
@property (nonatomic, copy) void (^onCookieFound)(NSString *cookie);
@end

@implementation OrpheusSpotifyLoginController

- (void)viewDidLoad
{
    [super viewDidLoad];
    self.title = @"Connexion Spotify";
    self.view.backgroundColor = [UIColor colorWithRed:0x12 / 255.0 green:0x12 / 255.0 blue:0x12 / 255.0 alpha:1.0];
    if (@available(iOS 13.0, *))
        self.overrideUserInterfaceStyle = UIUserInterfaceStyleDark;

    UIBarButtonItem *closeBtn = [[UIBarButtonItem alloc] initWithTitle:@"Fermer"
                                                                 style:UIBarButtonItemStyleDone
                                                                target:self
                                                                action:@selector(closeTapped)];
    self.navigationItem.leftBarButtonItem = closeBtn;

    WKWebViewConfiguration *config = [[WKWebViewConfiguration alloc] init];
    config.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];

    self.webView = [[WKWebView alloc] initWithFrame:self.view.bounds configuration:config];
    self.webView.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    self.webView.navigationDelegate = self;
    self.webView.backgroundColor = self.view.backgroundColor;
    self.webView.opaque = NO;
    [self.view addSubview:self.webView];

    [config.websiteDataStore.httpCookieStore addObserver:self];

    NSURL *url = [NSURL URLWithString:@"https://accounts.spotify.com/login?continue=https%3A%2F%2Fopen.spotify.com%2F"];
    [self.webView loadRequest:[NSURLRequest requestWithURL:url]];
}

- (void)dealloc
{
    if (self.webView)
        [self.webView.configuration.websiteDataStore.httpCookieStore removeObserver:self];
}

- (void)closeTapped
{
    [self dismissViewControllerAnimated:YES completion:nil];
}

- (void)inspectCookies
{
    if (self.delivered || !self.webView)
        return;
    WKHTTPCookieStore *store = self.webView.configuration.websiteDataStore.httpCookieStore;
    __weak OrpheusSpotifyLoginController *weakSelf = self;
    [store getAllCookies:^(NSArray<NSHTTPCookie *> *cookies) {
        OrpheusSpotifyLoginController *strongSelf = weakSelf;
        if (!strongSelf || strongSelf.delivered)
            return;
        for (NSHTTPCookie *cookie in cookies) {
            NSString *domain = [cookie.domain lowercaseString];
            if ([cookie.name isEqualToString:@"sp_dc"] && [domain containsString:@"spotify.com"] && cookie.value.length > 0) {
                strongSelf.delivered = YES;
                NSString *value = [cookie.value copy];
                dispatch_async(dispatch_get_main_queue(), ^{
                    if (strongSelf.onCookieFound)
                        strongSelf.onCookieFound(value);
                    [strongSelf dismissViewControllerAnimated:YES completion:nil];
                });
                return;
            }
        }
    }];
}

- (void)cookiesDidChangeInCookieStore:(WKHTTPCookieStore *)cookieStore
{
    (void)cookieStore;
    [self inspectCookies];
}

- (void)webView:(WKWebView *)webView didFinishNavigation:(WKNavigation *)navigation
{
    (void)webView;
    (void)navigation;
    [self inspectCookies];
}

@end

namespace IosBridge {

SafeArea safeAreaInsets()
{
    SafeArea out;
    if (!NSThread.isMainThread)
        return out;
    UIWindow *win = activeWindow();
    if (!win)
        return out;
    UIEdgeInsets insets = win.safeAreaInsets;
    out.top = static_cast<int>(std::lround(std::max(0.0, static_cast<double>(insets.top))));
    out.bottom = static_cast<int>(std::lround(std::max(0.0, static_cast<double>(insets.bottom))));
    out.left = static_cast<int>(std::lround(std::max(0.0, static_cast<double>(insets.left))));
    out.right = static_cast<int>(std::lround(std::max(0.0, static_cast<double>(insets.right))));
    return out;
}

void configureAppearance()
{
    dispatch_async(dispatch_get_main_queue(), ^{
        for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
            if (![scene isKindOfClass:[UIWindowScene class]])
                continue;
            UIWindowScene *ws = static_cast<UIWindowScene *>(scene);
            for (UIWindow *win in ws.windows) {
                if (@available(iOS 13.0, *))
                    win.overrideUserInterfaceStyle = UIUserInterfaceStyleDark;
            }
        }
    });
}

void showSpotifyLogin(QObject *receiver, std::function<void(QString cookie)> onCookie)
{
    QPointer<QObject> guard(receiver);
    auto cb = std::make_shared<std::function<void(QString)>>(std::move(onCookie));
    dispatch_async(dispatch_get_main_queue(), ^{
        UIViewController *presenter = topViewController();
        if (!presenter)
            return;
        OrpheusSpotifyLoginController *loginVC = [[OrpheusSpotifyLoginController alloc] init];
        loginVC.onCookieFound = ^(NSString *cookieValue) {
            const QString cookie = fromNSString(cookieValue);
            QMetaObject::invokeMethod(
                qApp, [guard, cb, cookie] {
                    if (guard && *cb)
                        (*cb)(cookie);
                },
                Qt::QueuedConnection);
        };
        UINavigationController *nav = [[UINavigationController alloc] initWithRootViewController:loginVC];
        if (@available(iOS 13.0, *))
            nav.overrideUserInterfaceStyle = UIUserInterfaceStyleDark;
        nav.navigationBar.barStyle = UIBarStyleBlack;
        nav.navigationBar.tintColor = [UIColor colorWithRed:0x1E / 255.0 green:0xD7 / 255.0 blue:0x60 / 255.0 alpha:1.0];
        nav.modalPresentationStyle = UIModalPresentationPageSheet;
        [presenter presentViewController:nav animated:YES completion:nil];
    });
}

void shareText(const QString &title, const QString &text)
{
    NSString *nsText = toNSString(text);
    NSString *nsTitle = toNSString(title);
    dispatch_async(dispatch_get_main_queue(), ^{
        UIViewController *presenter = topViewController();
        if (!presenter)
            return;
        NSArray *items = nsText.length > 0 ? @[ nsText ] : @[];
        UIActivityViewController *activity = [[UIActivityViewController alloc] initWithActivityItems:items
                                                                               applicationActivities:nil];
        if (nsTitle.length > 0)
            activity.title = nsTitle;
        if (activity.popoverPresentationController) {
            activity.popoverPresentationController.sourceView = presenter.view;
            activity.popoverPresentationController.sourceRect =
                CGRectMake(CGRectGetMidX(presenter.view.bounds), CGRectGetMidY(presenter.view.bounds), 1, 1);
            activity.popoverPresentationController.permittedArrowDirections = 0;
        }
        [presenter presentViewController:activity animated:YES completion:nil];
    });
}

}  // namespace IosBridge
