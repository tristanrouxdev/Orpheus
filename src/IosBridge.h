#pragma once

// iOS uniquement : pont natif vers UIKit / WebKit / safe areas.

#include <QString>
#include <functional>

class QObject;

namespace IosBridge {

struct SafeArea {
    int top = 0;
    int bottom = 0;
    int left = 0;
    int right = 0;
};

SafeArea safeAreaInsets();
void configureAppearance();
void showSpotifyLogin(QObject *receiver, std::function<void(QString cookie)> onCookie);
void shareText(const QString &title, const QString &text);

}  // namespace IosBridge
