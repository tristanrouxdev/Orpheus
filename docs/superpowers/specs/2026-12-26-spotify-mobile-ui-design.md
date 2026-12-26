# Design — Refonte Mobile Spotify d'Orpheus

Date: 2026-12-26

## 1. Objectif & Pourquoi
Offrir à **Orpheus** sur téléphone une interface mobile native fluide et fidèle à Spotify mobile (basée sur les 9 captures d'écran de référence Google Drive + mesures live sur Xiaomi `24095PCADG`, `1220×2712` @ `520 dpi` ≈ `375×834 dp`), tout en conservant **100 % des fonctionnalités d'Orpheus** (recherche YouTube/Spotify, cache local hors-ligne, Jam local, paroles synchronisées LRCLIB, statistiques, styles/tags, import de comptes) et **0 régression sur la version PC**.

## 2. Objectifs / Non-objectifs / Anti-objectifs
- **Objectifs** :
  - Reproduire l'ergonomie Spotify mobile : barre bas 4 onglets (`Accueil`, `Rechercher`, `Bibliothèque`, `+ Créer`), mini-lecteur flottant teinté + lecteur plein écran *Now Playing* avec carte paroles synchronisées, grille 2×4 rapide + carrousels, recherche à barre blanche + tuiles colorées, vue playlist à header dégradé + gros bouton Play vert `#1ED760`, *bottom sheets* tactiles.
  - Garder la version PC (`!OTheme.mobile`) strictement identique (layout, couleurs violettes `#a78bfa`, raccourcis clavier, drag-and-drop).
  - Rester 100 % compatible avec le schéma SQLite existant et la CI GitHub Actions (APK Android Qt 6.8.3 + émulateur Android 15 + installeurs PC).
- **Non-objectifs** :
  - Pas de réécriture Kotlin/Compose ni de changement du moteur audio (`Qt Multimedia` / `libmpv`) ou du schéma SQLite.
  - Pas d'onglets factices sans données (Podcasts / Livres audio).
- **Anti-objectifs** :
  - Ne jamais casser la lecture en arrière-plan Android (le bouton Retour ferme dialogues → feuilles → lecteur → sous-vue → onglet non-Accueil avant `moveTaskToBack()`).
  - Ne jamais laisser de barres système Android claires jurer avec le fond `#121212`.

## 3. Contraintes & Palette Exacte
- Canvas principal : `#121212`
- Carte / tuile rapide : `#282828` (pressé `#333333`)
- Pill / chip inactive : `#2A2A2A`
- Feuille (`BottomSheet`) : `#1F1F1F`, badge icône rond `#3F3F3F`
- Accent Spotify Green : `#1ED760` (pressé `#19B24F`), texte/icône sur vert `#000000`
- Texte : `#FFFFFF` / secondaire `#B3B3B3` / discret `#7A7A7A`
- Dégradé *Cache local* : `#450AF5 → #8E8EE5 → #C4EFD9` (tuile) et `#273C99 → #1B234A → #121212` (header playlist)
- Couleur fallback pochette : `#28303A`
- Scrim bas de navigation : `#00000000 → #D9000000 → #F8030303`
- Proportions : avatar `32×32`, chips `h=32`, tuiles rapides `h=56` (`r=4`), mini-lecteur `h=56` (`r=8`, marges `8`, gap `6`, progression `2 px`), barre nav `h=56`, bouton Play playlist `54×54` vert, bouton Play *Now Playing* `64×64` blanc.
- Compatibilité Qt 6.8 Android : modules `QtQuick`, `QtQuick.Controls`, `QtQuick.Layouts`, `QtQuick.Dialogs` uniquement (pas de `QtQuick.Effects` ni d'API Qt 6.9+).
- Identifiant Android conservé : `package="io.github.killex8569.orpheus"`.

## 4. Architecture retenue (Approche 1)
1. **Coque mobile QML dédiée (`qml/mobile/`) + 4 petits ajouts C++** *(retenue)* :
   - Isolation totale PC / Mobile via `OTheme.mobile` (`Qt.platform.os === "android" || orpheusForceMobile`).
   - `qml/Main.qml` monte `Loader { active: OTheme.mobile; source: "MobileShell.qml" }` sur mobile et laisse la UI PC intacte.
   - Ajouts C++ sans migration SQLite :
     1. Pochettes de playlists (`cover` + mosaïque `covers` jusqu'à 4 URLs) via `Database::playlistCoverSources()`.
     2. Couleur d'accent dynamique (`coverAccentColor` + `accentColor` par playlist) via `src/CoverColor.*` (HSL clamped pour garantir la lisibilité du texte blanc).
     3. Écoutes récentes (`recentTracks` `TrackModel` + liste `"recent"`) via `Database::recentTracks()`.
     4. Propriété `ORPHEUS_MOBILE=1` (`orpheusForceMobile`) + `album` exposé en `Q_PROPERTY`.
2. *QML pur uniquement* — écartée : pas de pochettes de playlists, pas d'écoutes récentes, couleurs figées.
3. *Jetpack Compose + JNI* — écartée : duplication lourde et divergence avec `killex8569/Orpheus`.

## 5. Écrans & Composants Mobiles (`qml/mobile/`)
- `MobileTheme.qml` (singleton tokens & `bottomInset(hasTrack)`)
- `MobileCoverArt.qml` (gradient Cache local, mosaïque 2×2, image simple, placeholder)
- `MobileTrackRow.qml` (60 px, titre vert actif, badge vert téléchargé, tap lecture / long-press + `⋮` menu)
- `MobileBottomSheet.qml` (scrim, slide-up, poignée drag-down)
- `MobileCreateSheet.qml` (Playlist, Jam, Importer, File d'attente, Statistiques)
- `MobileProfileSheet.qml` (Paramètres, Compte/Import, Jam, Stats, File, Mises à jour, cache)
- `MobileTrackSheet.qml` (actions complètes + sous-vue Ajout à playlist + Styles/Tags)
- `MobilePlaylistOptionsSheet.qml` (actions complètes playlist)
- `MobileHomeView.qml` (chips `Tout`/`Playlists`/`Local`/`Stats`, grille 2×4, héro Jam/reprise, carrousels)
- `MobileSearchView.qml` (barre blanche Spotify, switch YouTube/Spotify, tuiles colorées, résultats locaux & en ligne)
- `MobileLibraryView.qml` (filtres, tri, vue liste/grille, épingle Cache local, badge téléchargé)
- `MobilePlaylistView.qml` (header dégradé dans le `ListView`, recherche intégrée, Play vert `54×54`, chips tri/styles/dossier)
- `MobileMiniPlayer.qml` (flottant teinté `56 dp`, swipe piste, barre de progression `2 dp`)
- `MobileNowPlayingSheet.qml` (plein écran dégradé, swipe pochette, contrôles, carte paroles synchronisées défilante)
- `MobileSubViewWrapper.qml` (barre retour `#121212` pour `LyricsView`, `QueueView`, `JamView`, `ImportView`, `SettingsView`, `StatsView`, `UpdatesView`)
- `MobileShell.qml` (navigation 4 onglets, scrim, mini-lecteur, `navigate()`, `handleBack()`)
