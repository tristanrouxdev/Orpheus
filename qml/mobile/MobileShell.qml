import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Coque principale Spotify mobile (4 onglets bas, mini-lecteur flottant, lecteur plein écran, feuilles).
Item {
    id: root

    property string activeTab: "home"    // home | search | library
    property string subView: ""          // "" | playlist | lyrics | queue | jam | import | settings | stats | updates
    property var playlistId: 0
    property bool createOpen: false
    property bool profileOpen: false
    property bool nowPlayingOpen: false

    readonly property var subViewTitles: ({
        "lyrics": "Paroles",
        "queue": "File d'attente",
        "jam": "Jam",
        "import": "Importer",
        "settings": "Paramètres",
        "stats": "Statistiques",
        "updates": "Mises à jour"
    })

    // API appelée par Main.qml (et ORPHEUS_VIEW).
    function navigate(v, id) {
        if (v === "home") {
            activeTab = "home"
            subView = ""
            createOpen = false
            profileOpen = false
            nowPlayingOpen = false
        } else if (v === "search") {
            activeTab = "search"
            subView = ""
            createOpen = false
            profileOpen = false
            nowPlayingOpen = false
        } else if (v === "library") {
            activeTab = "library"
            subView = ""
            createOpen = false
            profileOpen = false
            nowPlayingOpen = false
        } else if (v === "create") {
            createOpen = true
            profileOpen = false
            nowPlayingOpen = false
        } else if (v === "profile") {
            profileOpen = true
            createOpen = false
            nowPlayingOpen = false
        } else if (v === "nowplaying") {
            nowPlayingOpen = true
            createOpen = false
            profileOpen = false
        } else if (v === "playlist") {
            createOpen = false
            profileOpen = false
            nowPlayingOpen = false
            playlistId = id
            backend.openPlaylist(id)
            subView = "playlist"
        } else if (v === "lyrics" || v === "queue" || v === "jam" || v === "import"
                   || v === "settings" || v === "stats" || v === "updates") {
            createOpen = false
            profileOpen = false
            nowPlayingOpen = false
            subView = v
        }
    }

    // Bouton Retour Android : renvoie true si consommé.
    function handleBack() {
        if (trackSheet.open) {
            if (trackSheet.playlistPicker)
                trackSheet.playlistPicker = false
            else
                trackSheet.close()
            return true
        }
        if (playlistOptionsSheet.open) {
            playlistOptionsSheet.close()
            return true
        }
        if (createOpen) {
            createOpen = false
            return true
        }
        if (profileOpen) {
            profileOpen = false
            return true
        }
        if (nowPlayingOpen) {
            nowPlayingOpen = false
            return true
        }
        if (subView !== "") {
            subView = ""
            return true
        }
        if (activeTab !== "home") {
            activeTab = "home"
            return true
        }
        return false
    }

    function openCurrentTrackActions() {
        if (!backend.hasTrack)
            return
        // Cherche le morceau en cours dans la file pour exposer l'index réel.
        const row = backend.queueIndex
        if (row >= 0) {
            trackSheet.openFor("queue", row, {
                trackId: backend.currentTrackId,
                title: backend.title,
                artist: backend.artist,
                cover: backend.cover,
                trackState: backend.source === "local" ? "ready" : "",
                styles: backend.currentTrackId > 0 ? backend.trackStyles(backend.currentTrackId) : []
            }, false)
        }
    }

    Rectangle {
        anchors.fill: parent
        color: MobileTheme.bg
    }

    // ---------- Couche 1 : Vues principales (onglets) ----------
    StackLayout {
        anchors.fill: parent
        visible: root.subView === ""
        currentIndex: ["home", "search", "library"].indexOf(root.activeTab)

        MobileHomeView {
            onOpenProfile: root.profileOpen = true
            onOpenPlaylist: (id) => root.navigate("playlist", id)
            onOpenView: (v) => root.navigate(v, 0)
            onOpenTrackMenu: (list, row, info) => trackSheet.openFor(list, row, info, false)
        }

        MobileSearchView {
            id: searchView
            onOpenProfile: root.profileOpen = true
            onOpenPlaylist: (id) => root.navigate("playlist", id)
            onOpenView: (v) => root.navigate(v, 0)
            onOpenTrackMenu: (list, row, info) => trackSheet.openFor(list, row, info, false)
        }

        MobileLibraryView {
            onOpenProfile: root.profileOpen = true
            onOpenPlaylist: (id) => root.navigate("playlist", id)
            onNewPlaylist: ApplicationWindow.window.askNewPlaylist("", -1)
            onOpenPlaylistOptions: (pl, idx, total) => playlistOptionsSheet.openFor(pl, idx, total)
        }
    }

    // ---------- Couche 1b : Sous-vues (playlist + vues Orpheus existantes) ----------
    MobilePlaylistView {
        anchors.fill: parent
        visible: root.subView === "playlist"
        onBack: root.subView = ""
        onOpenTrackMenu: (list, row, info) => {
            const p = backend.currentPlaylist
            const canEdit = p.kind !== "cache" && backend.playlistFilter === ""
                            && backend.playlistSort === "order" && backend.playlistStyleFilter === ""
            trackSheet.openFor(list, row, info, canEdit)
        }
        onOpenPlaylistOptions: (pl) => {
            const idx = backend.playlists.findIndex(x => x.id === pl.id)
            playlistOptionsSheet.openFor(pl, idx, backend.playlists.length)
        }
    }

    MobileSubViewWrapper {
        anchors.fill: parent
        visible: root.subView !== "" && root.subView !== "playlist"
        title: root.subViewTitles[root.subView] || ""
        onBack: root.subView = ""

        StackLayout {
            anchors.fill: parent
            currentIndex: ["lyrics", "queue", "jam", "import", "settings", "stats", "updates"].indexOf(root.subView)

            LyricsView {}
            QueueView {}
            JamView {}
            ImportView {
                onOpenSettings: root.navigate("settings", 0)
                onOpenPlaylist: (id) => root.navigate("playlist", id)
            }
            SettingsView {}
            StatsView {}
            UpdatesView {}
        }
    }

    // ---------- Couche 2 : Dégradé noir de la barre de navigation ----------
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: MobileTheme.navBarHeight + (backend.hasTrack ? MobileTheme.miniPlayerHeight + 36 : 24)
        z: 10
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#00000000" }
            GradientStop { position: 0.42; color: "#D9000000" }
            GradientStop { position: 1.0; color: "#F8030303" }
        }
    }

    // ---------- Couche 3 : Mini-lecteur flottant ----------
    MobileMiniPlayer {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        anchors.bottom: navBar.top
        anchors.bottomMargin: MobileTheme.miniPlayerGap
        z: 12
        visible: backend.hasTrack && !root.createOpen
        onOpenPlayer: root.nowPlayingOpen = true
        onOpenJam: root.navigate("jam", 0)
        onOpenTrackActions: root.openCurrentTrackActions()
    }

    // ---------- Couche 4 : Barre de navigation basse (4 onglets Spotify) ----------
    Item {
        id: navBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: MobileTheme.navBarHeight
        z: 15

        component NavTab: AbstractButton {
            id: tabBtn
            property string iconName: ""
            property string label: ""
            property bool active: false
            property bool isCloseCircle: false
            Layout.fillWidth: true
            Layout.fillHeight: true
            focusPolicy: Qt.NoFocus

            background: Item {}
            contentItem: ColumnLayout {
                spacing: 3
                Item {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: tabBtn.isCloseCircle ? 42 : 26
                    Layout.preferredHeight: tabBtn.isCloseCircle ? 42 : 26
                    Rectangle {
                        anchors.fill: parent
                        radius: 21
                        visible: tabBtn.isCloseCircle
                        color: MobileTheme.text
                    }
                    Icon {
                        anchors.centerIn: parent
                        iconName: tabBtn.iconName
                        size: tabBtn.isCloseCircle ? 20 : 23
                        color: tabBtn.isCloseCircle ? MobileTheme.accentText
                             : (tabBtn.active ? MobileTheme.text : MobileTheme.textSecondary)
                    }
                }
                Text {
                    visible: !tabBtn.isCloseCircle
                    text: tabBtn.label
                    color: tabBtn.active ? MobileTheme.text : MobileTheme.textSecondary
                    font.pixelSize: 11
                    font.weight: tabBtn.active ? Font.DemiBold : Font.Normal
                    Layout.alignment: Qt.AlignHCenter
                }
            }
        }

        RowLayout {
            anchors.fill: parent
            spacing: 0

            NavTab {
                iconName: root.activeTab === "home" && root.subView === "" && !root.createOpen ? "home-filled" : "home"
                label: "Accueil"
                active: root.activeTab === "home" && root.subView === "" && !root.createOpen
                onClicked: root.navigate("home", 0)
            }
            NavTab {
                iconName: "search"
                label: "Rechercher"
                active: root.activeTab === "search" && root.subView === "" && !root.createOpen
                onClicked: root.navigate("search", 0)
            }
            NavTab {
                iconName: root.activeTab === "library" && root.subView === "" && !root.createOpen ? "library-filled" : "library"
                label: "Bibliothèque"
                active: (root.activeTab === "library" || root.subView === "playlist") && !root.createOpen
                onClicked: root.navigate("library", 0)
            }
            NavTab {
                iconName: root.createOpen ? "close" : "plus"
                label: "Créer"
                isCloseCircle: root.createOpen
                onClicked: root.createOpen = !root.createOpen
            }
        }
    }

    // ---------- Couche 5 : Feuilles & Lecteur plein écran ----------
    MobileCreateSheet {
        z: 14
        open: root.createOpen
        onClosed: root.createOpen = false
        onCreatePlaylist: ApplicationWindow.window.askNewPlaylist("", -1)
        onOpenView: (v) => root.navigate(v, 0)
    }

    MobileProfileSheet {
        z: 25
        open: root.profileOpen
        onClosed: root.profileOpen = false
        onOpenView: (v) => root.navigate(v, 0)
    }

    MobileNowPlayingSheet {
        z: 35
        open: root.nowPlayingOpen
        onClosed: root.nowPlayingOpen = false
        onOpenJam: root.navigate("jam", 0)
        onOpenLyrics: root.navigate("lyrics", 0)
        onOpenQueue: root.navigate("queue", 0)
        onOpenTrackActions: root.openCurrentTrackActions()
    }

    MobileTrackSheet {
        id: trackSheet
        z: 45
    }

    MobilePlaylistOptionsSheet {
        id: playlistOptionsSheet
        z: 45
        onChooseFolder: (id, name, currentFolder) => {
            sharedFolderDialog.playlistId = id
            sharedFolderDialog.title = "Dossier de « " + name + " »"
            sharedFolderDialog.currentFolder = backend.folderUrl(currentFolder)
            sharedFolderDialog.open()
        }
    }

    FolderDialog {
        id: sharedFolderDialog
        property var playlistId: 0
        onAccepted: if (playlistId > 0) backend.setPlaylistFolder(playlistId, selectedFolder.toString())
    }
}
