# Orpheus Spotify-Style Mobile UI Redesign — Implementation Plan

> **For agentic workers:** Execute task-by-task with TDD for C++ changes and offscreen visual verification for QML changes.

**Goal:** Fork `killex8569/Orpheus` to `tristanrouxdev/Orpheus`, build a dedicated Spotify-mobile QML interface (`qml/mobile/`) backed by minimal C++ additions (playlist cover mosaics, recent tracks, dynamic cover accent color, `ORPHEUS_MOBILE=1` preview mode) while leaving the desktop UI 100% untouched, verify via C++ unit tests + offscreen visual screenshots + GitHub Actions CI (Android APK + Android 15 emulator + Fedora RPM), and deploy/verify the APK on the user's connected Xiaomi phone via Wireless ADB.

**Architecture:** Isolate all mobile UI under `qml/mobile/` mounted conditionally via `Loader { active: OTheme.mobile; source: "MobileShell.qml" }` in `qml/Main.qml`, keeping desktop (`!OTheme.mobile`) completely unchanged. Add four small, schema-compatible C++ extensions (`Playlist` covers/accentColor, `recentTracks` `TrackModel`, `coverAccentColor` `QColor`, `orpheusForceMobile` context property) tested with Qt Test (`tests/tst_core.cpp`).

**Tech Stack:** C++20, Qt 6.5+/6.8 (Core, Gui, Qml, Quick, QuickControls2, Sql, Network, Test, Multimedia/Svg on Android), CMake + Ninja, VectorCraft CLI, Rootless Podman (`registry.fedoraproject.org/fedora:44`), GitHub Actions CI, Wireless ADB.

**Spec:** `docs/superpowers/specs/2026-12-26-spotify-mobile-ui-design.md`

## Tasks
- [ ] Task 1: Fork repo, clone workspace, save spec/plan, build `orpheus-dev:f44` Podman container, verify baseline build & tests.
- [ ] Task 2: Minimal C++ Backend extensions with TDD (`src/CoverColor.*`, `Database::playlistCoverSources`, `Database::recentTracks`, `Backend::recentTracks`, `Backend::coverAccentColor`, `Backend::album`, `orpheusForceMobile`, `ORPHEUS_REPO`).
- [ ] Task 3: Generate VectorCraft SVG icons (`icons/*.svg`) and update Android dark system bar theme (`android/res/values*/styles.xml`).
- [ ] Task 4: Mobile foundation components & bottom sheets (`MobileTheme`, `MobileCoverArt`, `MobileTrackRow`, `MobileBottomSheet`, `MobileCreateSheet`, `MobileProfileSheet`, `MobileTrackSheet`, `MobilePlaylistOptionsSheet`).
- [ ] Task 5: Core Spotify mobile screens (`MobileHomeView`, `MobileSearchView`, `MobileLibraryView`, `MobilePlaylistView`).
- [ ] Task 6: Floating mini-player, full-screen Now Playing + Lyrics card, `MobileSubViewWrapper`, `MobileShell`, wire `OTheme.qml`, `Main.qml`, `CMakeLists.txt`.
- [ ] Task 7: Local container build, C++ unit tests, seeded + empty offscreen visual screenshot audit (desktop + 7 mobile screens), stderr zero-QML-warning check, and review checkpoint.
- [ ] Task 8: Push to `tristanrouxdev/Orpheus`, verify GitHub Actions CI, inspect emulator screenshot/logcat, and safely deploy APK to Xiaomi phone via Wireless ADB.
