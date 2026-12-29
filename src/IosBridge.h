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

// Audio : routage propre vers casque/Bluetooth/AirPlay et sélecteur natif AVRoutePickerView.
void configureAudioSession(bool activate);
QString currentAudioOutputName();
void showAudioOutputPicker();

// Stockage sécurisé (Keychain iOS) pour les identifiants sensibles.
QString keychainGet(const QString &key);
bool keychainSet(const QString &key, const QString &value);
void keychainRemove(const QString &key);

// Exclut un dossier (cache audio / pochettes) de la sauvegarde iCloud.
void excludeFromBackup(const QString &path);

}  // namespace IosBridge
