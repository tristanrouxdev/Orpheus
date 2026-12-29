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
    readonly property bool createOpen: createSheet.open
    readonly property bool profileOpen: profileSheet.open
    readonly property bool nowPlayingOpen: nowPlayingSheet.open

    onWidthChanged: if (OTheme.ios) backend.refreshSafeArea()
    onHeightChanged: if (OTheme.ios) backend.refreshSafeArea()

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
            createSheet.close()
            profileSheet.close()
            nowPlayingSheet.close()
        } else if (v === "search") {
            activeTab = "search"
            subView = ""
            createSheet.close()
            profileSheet.close()
            nowPlayingSheet.close()
        } else if (v === "library") {
            activeTab = "library"
            subView = ""
            createSheet.close()
            profileSheet.close()
            nowPlayingSheet.close()
        } else if (v === "create") {
            profileSheet.close()
            nowPlayingSheet.close()
            createSheet.show()
        } else if (v === "profile") {
            createSheet.close()
            nowPlayingSheet.close()
            profileSheet.show()
        } else if (v === "nowplaying") {
            createSheet.close()
            profileSheet.close()
            nowPlayingSheet.show()
        } else if (v === "playlist") {
            createSheet.close()
            profileSheet.close()
            nowPlayingSheet.close()
            playlistId = id
            backend.openPlaylist(id)
            subView = "playlist"
        } else if (v === "lyrics" || v === "queue" || v === "jam" || v === "import"
                   || v === "settings" || v === "stats" || v === "updates") {
            createSheet.close()
            profileSheet.close()
            nowPlayingSheet.close()
            subView = v
        }
    }

    // Bouton Retour Android : renvoie true si consommé.
    function handleBack() {
        if (collabSheet.open) {
            collabSheet.close()
            return true
        }
        if (collectionSheet.open) {
            collectionSheet.close()
            return true
        }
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
        if (createSheet.open) {
            createSheet.close()
            return true
        }
        if (profileSheet.open) {
            profileSheet.close()
            return true
        }
        if (nowPlayingSheet.open) {
            nowPlayingSheet.close()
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
            onOpenProfile: { createSheet.close(); profileSheet.show() }
            onOpenPlaylist: (id) => root.navigate("playlist", id)
            onOpenView: (v) => root.navigate(v, 0)
            onOpenTrackMenu: (list, row, info) => trackSheet.openFor(list, row, info, false)
            onOpenDiscoverCollection: (kind, item) => {
                backend.openDiscoverCollection(kind, item)
                collectionSheet.show()
            }
        }

        MobileSearchView {
            id: searchView
            onOpenProfile: { createSheet.close(); profileSheet.show() }
            onOpenPlaylist: (id) => root.navigate("playlist", id)
            onOpenView: (v) => root.navigate(v, 0)
            onOpenTrackMenu: (list, row, info) => trackSheet.openFor(list, row, info, false)
        }

        MobileLibraryView {
            onOpenProfile: { createSheet.close(); profileSheet.show() }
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
        onOpenCollabManage: (pl) => collabSheet.openManage(pl)
    }

    MobileArtistView {
        anchors.fill: parent
        visible: root.subView === "artist"
        onBack: root.subView = ""
        onOpenTrackMenu: (list, row, info) => trackSheet.openFor(list, row, info, false)
    }

    MobileSubViewWrapper {
        anchors.fill: parent
        visible: root.subView !== "" && root.subView !== "playlist" && root.subView !== "artist"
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
        height: MobileTheme.navBarHeight + backend.safeBottom + (backend.hasTrack ? MobileTheme.miniPlayerHeight + 36 : 24)
        z: 10
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#00000000" }
            GradientStop { position: 0.42; color: "#D9000000" }
            GradientStop { position: 1.0; color: "#F8030303" }
        }
    }

    // ---------- Couche 3 : Mini-lecteur flottant ----------
    MobileMiniPlayer {
        id: miniPlayer
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        anchors.bottom: navBar.top
        anchors.bottomMargin: MobileTheme.miniPlayerGap
        z: 12
        visible: backend.hasTrack && !root.createOpen
        onOpenPlayer: { createSheet.close(); profileSheet.close(); nowPlayingSheet.show() }
        onOpenJam: root.navigate("jam", 0)
        onOpenTrackActions: root.openCurrentTrackActions()
    }

    // ---------- Couche 3b : Bandeau de mise à jour disponible ----------
    Rectangle {
        id: updateBanner
        visible: (backend.updates.updateAvailable || backend.updates.downloading)
                 && !backend.updates.bannerDismissed
                 && !root.createOpen
                 && root.subView !== "updates"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        anchors.bottom: miniPlayer.visible ? miniPlayer.top : navBar.top
        anchors.bottomMargin: 8
        height: bannerRow.implicitHeight + 16
        radius: 12
        color: "#18271E"
        border.color: "#331ED760"
        border.width: 1
        z: 13

        RowLayout {
            id: bannerRow
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 12
            anchors.rightMargin: 8
            spacing: 10

            Icon {
                iconName: "update"
                size: 20
                color: MobileTheme.accent
                Layout.alignment: Qt.AlignVCenter
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3

                MouseArea {
                    Layout.fillWidth: true
                    implicitHeight: bannerTextCol.implicitHeight
                    onClicked: root.navigate("updates", 0)

                    ColumnLayout {
                        id: bannerTextCol
                        width: parent.width
                        spacing: 1

                        Text {
                            text: backend.updates.downloading
                                  ? "Mise à jour en cours"
                                  : ("Mise à jour disponible · " + backend.updates.latestVersion
                                     + (backend.updates.latestCommit !== "" ? " (" + backend.updates.latestCommit + ")" : ""))
                            color: MobileTheme.text
                            font.pixelSize: 13
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Text {
                            text: backend.updates.downloading
                                  ? backend.updates.downloadStatus
                                  : "Appuyez pour télécharger et installer"
                            color: MobileTheme.textSecondary
                            font.pixelSize: 11
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                }

                Rectangle {
                    visible: backend.updates.downloading
                    Layout.fillWidth: true
                    Layout.preferredHeight: 4
                    radius: 2
                    color: "#2A3F32"

                    Rectangle {
                        width: Math.max(0, Math.min(parent.width, parent.width * backend.updates.downloadProgress))
                        height: parent.height
                        radius: 2
                        color: MobileTheme.accent
                    }
                }
            }

            AbstractButton {
                id: bannerActionBtn
                Layout.preferredHeight: 32
                implicitWidth: bannerActionLabel.implicitWidth + 24
                focusPolicy: Qt.NoFocus
                onClicked: {
                    if (backend.updates.downloading)
                        backend.updates.cancelDownload()
                    else if (backend.updates.canSelfUpdate)
                        backend.updates.downloadAndInstall()
                    else
                        root.navigate("updates", 0)
                }
                background: Rectangle {
                    radius: 16
                    color: backend.updates.downloading
                           ? (bannerActionBtn.down ? "#33FFFFFF" : "#22FFFFFF")
                           : (bannerActionBtn.down ? MobileTheme.accentPressed : MobileTheme.accent)
                }
                contentItem: Text {
                    id: bannerActionLabel
                    text: backend.updates.downloading ? "Annuler" : "Mettre à jour"
                    color: backend.updates.downloading ? MobileTheme.text : MobileTheme.accentText
                    font.pixelSize: 12
                    font.weight: Font.Bold
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }

            AbstractButton {
                id: bannerCloseBtn
                visible: !backend.updates.downloading
                Layout.preferredWidth: 30
                Layout.preferredHeight: 30
                focusPolicy: Qt.NoFocus
                onClicked: backend.updates.dismissBanner()
                background: Rectangle {
                    radius: 15
                    color: bannerCloseBtn.down ? "#22FFFFFF" : "transparent"
                }
                contentItem: Item {
                    Icon {
                        anchors.centerIn: parent
                        iconName: "close"
                        size: 16
                        color: MobileTheme.textSecondary
                    }
                }
            }
        }
    }

    // ---------- Couche 4 : Barre de navigation basse (4 onglets Spotify) ----------
    Item {
        id: navBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: backend.safeBottom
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
                iconName: createSheet.open ? "close" : "plus"
                label: "Créer"
                isCloseCircle: createSheet.open
                onClicked: { profileSheet.close(); createSheet.toggle() }
            }
        }
    }

    // ---------- Couche 5 : Feuilles & Lecteur plein écran ----------
    MobileCreateSheet {
        id: createSheet
        z: 14
        onCreatePlaylist: ApplicationWindow.window.askNewPlaylist("", -1)
        onOpenCollabCreate: collabSheet.openCreate("new")
        onOpenView: (v) => root.navigate(v, 0)
    }

    MobileProfileSheet {
        id: profileSheet
        z: 25
        onOpenView: (v) => root.navigate(v, 0)
    }

    MobileNowPlayingSheet {
        id: nowPlayingSheet
        z: 35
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
        onOpenCollabManage: (pl) => collabSheet.openManage(pl)
    }

    MobileCollectionSheet {
        id: collectionSheet
        z: 40
        onOpenTrackMenu: (list, row, info) => trackSheet.openFor(list, row, info, false)
    }

    MobileCollabSheet {
        id: collabSheet
        z: 46
        onOpenSettings: root.navigate("settings", 0)
    }

    Connections {
        target: backend
        function onCollabPlaylistOpened(id) {
            if (id > 0)
                root.navigate("playlist", id)
        }
        function onArtistPageOpened() {
            createSheet.close()
            profileSheet.close()
            nowPlayingSheet.close()
            collectionSheet.close()
            trackSheet.close()
            root.subView = "artist"
        }
        function onCollectionOpened() {
            createSheet.close()
            profileSheet.close()
            nowPlayingSheet.close()
            trackSheet.close()
            collectionSheet.show()
        }
    }

    FolderDialog {
        id: sharedFolderDialog
        property var playlistId: 0
        onAccepted: if (playlistId > 0) backend.setPlaylistFolder(playlistId, selectedFolder.toString())
    }
}
