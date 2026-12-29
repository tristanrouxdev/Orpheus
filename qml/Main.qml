import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: OTheme.mobile ? 412 : 1280
    height: OTheme.mobile ? 915 : 820
    minimumWidth: OTheme.mobile ? 0 : 720
    minimumHeight: OTheme.mobile ? 0 : 540
    visible: true
    title: backend.hasTrack ? backend.title + " — Orpheus" : "Orpheus"
    color: OTheme.mobile ? MobileTheme.bg : OTheme.bg
    font.family: OTheme.font
    font.pixelSize: 14

    // Palette sombre pour les contrôles standard (menus, info-bulles, listes déroulantes).
    palette {
        window: OTheme.mobile ? MobileTheme.sheetBg : OTheme.panel2
        windowText: OTheme.text
        base: OTheme.mobile ? MobileTheme.sheetBg : OTheme.panel2
        alternateBase: OTheme.mobile ? MobileTheme.bg : OTheme.panel
        text: OTheme.text
        button: OTheme.mobile ? MobileTheme.pill : OTheme.panel2
        buttonText: OTheme.text
        highlight: OTheme.mobile ? MobileTheme.accent : OTheme.accentStrong
        highlightedText: OTheme.mobile ? MobileTheme.accentText : "white"
        toolTipBase: "#2a2a38"
        toolTipText: OTheme.text
        mid: OTheme.border
        dark: OTheme.border
        light: OTheme.hover
        midlight: OTheme.hover
        placeholderText: OTheme.muted
    }

    property string view: "search"
    property var playlistId: 0
    property string previousView: "search"
    property var previousPlaylistId: 0

    // Bouton « Paroles » : ouvre la vue, ou revient à la vue précédente.
    function toggleLyrics() {
        if (view === "lyrics")
            navigate(previousView, previousPlaylistId)
        else
            navigate("lyrics", 0)
    }

    function navigate(v, id) {
        if (OTheme.mobile && mobileShell.item) {
            mobileShell.item.navigate(v, id)
            return
        }
        if (v === "lyrics" && view !== "lyrics") {
            previousView = view
            previousPlaylistId = playlistId
        }
        if (v === "playlist")
            backend.openPlaylist(id)
        playlistId = id
        view = v
        // Sur PC, redonne le focus au champ de recherche.
        if (v === "search" && !OTheme.mobile)
            Qt.callLater(searchView.focusSearch)
    }

    // Android, bouton Retour : ferme dialogues → feuilles → lecteur → sous-vue → onglet non-Accueil,
    // puis passe en arrière-plan si la musique joue (quitter l'arrêterait).
    onClosing: (close) => {
        if (!OTheme.mobile)
            return
        if (styleDialog.opened) {
            close.accepted = false
            styleDialog.reject()
        } else if (nameDialog.opened) {
            close.accepted = false
            nameDialog.reject()
        } else if (deleteDialog.opened) {
            close.accepted = false
            deleteDialog.reject()
        } else if (mobileShell.item && mobileShell.item.handleBack()) {
            close.accepted = false
        } else if (backend.hasTrack && !backend.paused) {
            close.accepted = false
            backend.moveTaskToBack()
        }
    }

    // ---------- Téléphone : coque Spotify mobile ----------
    Loader {
        id: mobileShell
        anchors.fill: parent
        active: OTheme.mobile
        source: "MobileShell.qml"
    }

    // ---------- Dialogues ----------
    property string pendingList: ""
    property int pendingRow: -1
    property var renameId: 0

    function askNewPlaylist(list, row) {
        pendingList = list || ""
        pendingRow = row === undefined ? -1 : row
        renameId = 0
        nameDialog.title = "Nouvelle playlist"
        nameField.text = ""
        nameDialog.open()
    }
    function askRename(id, name) {
        renameId = id
        nameDialog.title = "Renommer la playlist"
        nameField.text = name
        nameDialog.open()
    }
    function askDelete(id, name) {
        deleteDialog.playlistId = id
        deleteDialog.name = name
        deleteDialog.open()
    }
    function askEditStyles(trackId, title, artist, currentStyles) {
        styleDialog.trackId = trackId
        styleDialog.trackTitle = title || ""
        styleDialog.trackArtist = artist || ""
        styleDialog.selectedStyles = currentStyles ? currentStyles.slice() : []
        customStyleField.text = ""
        styleDialog.open()
    }

    Dialog {
        id: nameDialog
        anchors.centerIn: parent
        modal: true
        width: Math.min(380, win.width - 32)
        standardButtons: Dialog.Ok | Dialog.Cancel
        onOpened: nameField.forceActiveFocus()
        background: Rectangle { radius: 12; color: OTheme.mobile ? MobileTheme.sheetBg : OTheme.panel2; border.color: OTheme.border }
        header: Text { text: nameDialog.title; color: OTheme.text; font.pixelSize: 17; font.weight: Font.DemiBold; padding: 18; bottomPadding: 0 }
        TextField {
            id: nameField
            width: parent.width
            placeholderText: "Nom de la playlist"
            color: OTheme.text
            selectByMouse: true
            onAccepted: nameDialog.accept()
            background: Rectangle { radius: 8; color: OTheme.panel; border.color: nameField.activeFocus ? OTheme.accent : OTheme.border }
        }
        onAccepted: {
            if (nameField.text.trim() === "") return
            if (win.renameId) {
                backend.renamePlaylist(win.renameId, nameField.text)
                backend.openPlaylist(win.renameId)
            } else {
                const id = backend.createPlaylist(nameField.text, win.pendingList, win.pendingRow)
                if (id && win.pendingRow < 0) win.navigate("playlist", id)
            }
        }
    }

    Dialog {
        id: deleteDialog
        property var playlistId: 0
        property string name
        anchors.centerIn: parent
        modal: true
        width: Math.min(400, win.width - 32)
        standardButtons: Dialog.Yes | Dialog.No
        background: Rectangle { radius: 12; color: OTheme.mobile ? MobileTheme.sheetBg : OTheme.panel2; border.color: OTheme.border }
        header: Text { text: "Supprimer la playlist ?"; color: OTheme.text; font.pixelSize: 17; font.weight: Font.DemiBold; padding: 18; bottomPadding: 0 }
        Text {
            width: parent.width
            text: "« " + deleteDialog.name + " » sera supprimée. Les fichiers restent dans le cache local."
            color: OTheme.muted
            wrapMode: Text.WordWrap
        }
        onAccepted: { backend.deletePlaylist(playlistId); win.navigate(OTheme.mobile ? "library" : "search", 0) }
    }

    Dialog {
        id: styleDialog
        property var trackId: 0
        property string trackTitle: ""
        property string trackArtist: ""
        property var selectedStyles: []
        readonly property var displayedStyles: {
            const list = backend.allStyles.slice()
            for (let i = 0; i < selectedStyles.length; ++i) {
                const s = selectedStyles[i]
                if (!list.some(x => x.toLowerCase() === s.toLowerCase()))
                    list.push(s)
            }
            return list
        }
        function isSelected(style) {
            return selectedStyles.some(s => s.toLowerCase() === style.toLowerCase())
        }
        function toggleStyle(style) {
            const next = selectedStyles.slice()
            const idx = next.findIndex(s => s.toLowerCase() === style.toLowerCase())
            if (idx >= 0)
                next.splice(idx, 1)
            else
                next.push(style)
            selectedStyles = next
        }
        function addCustomStyle() {
            const clean = customStyleField.text.trim()
            if (clean === "") return
            if (!isSelected(clean)) {
                const next = selectedStyles.slice()
                next.push(clean)
                selectedStyles = next
            }
            customStyleField.text = ""
        }
        function syncFromBackend() {
            if (trackId > 0)
                selectedStyles = backend.trackStyles(trackId)
        }
        anchors.centerIn: parent
        modal: true
        width: Math.min(540, win.width - 32)
        standardButtons: Dialog.Ok | Dialog.Cancel
        background: Rectangle { radius: 12; color: OTheme.mobile ? MobileTheme.sheetBg : OTheme.panel2; border.color: OTheme.border }
        header: ColumnLayout {
            spacing: 2
            Text {
                text: "Styles / Tags"
                color: OTheme.text; font.pixelSize: 17; font.weight: Font.DemiBold
                Layout.leftMargin: 18; Layout.rightMargin: 18; Layout.topMargin: 18
            }
            Text {
                text: styleDialog.trackTitle + (styleDialog.trackArtist ? " — " + styleDialog.trackArtist : "")
                color: OTheme.muted; font.pixelSize: 12; elide: Text.ElideRight
                Layout.fillWidth: true; Layout.leftMargin: 18; Layout.rightMargin: 18
            }
        }
        ColumnLayout {
            width: parent.width
            spacing: 12
            Flickable {
                id: styleChipsFlick
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(240, Math.max(120, win.height * 0.35))
                contentWidth: width
                contentHeight: styleChipsFlow.implicitHeight
                flickableDirection: Flickable.VerticalFlick
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                Flow {
                    id: styleChipsFlow
                    width: styleChipsFlick.width
                    spacing: 6
                    Repeater {
                        model: styleDialog.displayedStyles
                        delegate: PillButton {
                            required property string modelData
                            implicitHeight: 30
                            text: modelData
                            checked: styleDialog.isSelected(modelData)
                            onClicked: styleDialog.toggleStyle(modelData)
                        }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                TextField {
                    id: customStyleField
                    Layout.fillWidth: true
                    implicitHeight: 34
                    placeholderText: "Style personnalisé (ex. Super motivante)"
                    placeholderTextColor: OTheme.muted
                    color: OTheme.text
                    selectByMouse: true
                    onAccepted: styleDialog.addCustomStyle()
                    background: Rectangle {
                        radius: 8; color: OTheme.panel
                        border.color: customStyleField.activeFocus ? OTheme.accent : OTheme.border
                    }
                }
                PillButton { text: "Ajouter"; implicitHeight: 34; onClicked: styleDialog.addCustomStyle() }
            }
            RowLayout {
                Layout.fillWidth: true
                PillButton {
                    text: "Auto-détecter"
                    iconName: "sync"
                    implicitHeight: 34
                    onClicked: backend.detectTrackStyles(styleDialog.trackId)
                }
            }
        }
        onAccepted: backend.setTrackStyles(styleDialog.trackId, styleDialog.selectedStyles)
    }

    // ---------- Raccourcis ----------
    Shortcut { sequence: "Ctrl+K"; onActivated: win.navigate("search", 0) }
    // Dans une playlist, Ctrl+F cherche dans la playlist ; ailleurs, recherche en ligne.
    Shortcut {
        sequences: ["Ctrl+F"]
        onActivated: win.view === "playlist" ? playlistView.focusFilter() : win.navigate("search", 0)
    }
    // Les raccourcis à une touche ne s'appliquent pas pendant la saisie de texte.
    readonly property bool typing: activeFocusItem instanceof TextInput || activeFocusItem instanceof TextEdit
    Shortcut { sequence: "Space"; enabled: !win.typing; onActivated: backend.togglePlay() }
    Shortcut { sequence: "Media Play"; enabled: !mprisActive; onActivated: backend.togglePlay() }
    Shortcut { sequence: "Media Next"; enabled: !mprisActive; onActivated: backend.next() }
    Shortcut { sequence: "Media Previous"; enabled: !mprisActive; onActivated: backend.prev() }
    Shortcut { sequence: "Shift+Right"; enabled: !win.typing; onActivated: backend.next() }
    Shortcut { sequence: "Shift+Left"; enabled: !win.typing; onActivated: backend.prev() }
    Shortcut { sequence: "Right"; enabled: !win.typing; onActivated: backend.seekRelative(10) }
    Shortcut { sequence: "Left"; enabled: !win.typing; onActivated: backend.seekRelative(-10) }
    Shortcut { sequence: "Up"; enabled: !win.typing; onActivated: backend.setVolume(backend.volume + 5) }
    Shortcut { sequence: "Down"; enabled: !win.typing; onActivated: backend.setVolume(backend.volume - 5) }
    Shortcut { sequence: "S"; enabled: !win.typing; onActivated: backend.toggleShuffle() }
    Shortcut { sequence: "R"; enabled: !win.typing; onActivated: backend.cycleRepeat() }
    Shortcut { sequence: "L"; enabled: !win.typing; onActivated: win.toggleLyrics() }

    // ---------- Disposition (ordinateur uniquement) ----------
    Item {
        anchors.fill: parent
        visible: !OTheme.mobile
        enabled: !OTheme.mobile

        RowLayout {
            anchors.fill: parent
            anchors.bottomMargin: player.height
            spacing: 0

            Sidebar {
                Layout.preferredWidth: win.width < 920 ? 210 : 250
                Layout.fillHeight: true
                view: win.view
                playlistId: win.playlistId
                onNavigate: (v, id) => win.navigate(v, id)
                onNewPlaylist: win.askNewPlaylist("", -1)
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: win.width < 920 ? 18 : 28
                Layout.bottomMargin: 8
                currentIndex: ["search", "playlist", "queue", "import", "settings", "lyrics", "stats", "jam", "updates", "artist", "collection"].indexOf(win.view)

                SearchView { id: searchView }
                PlaylistView { id: playlistView }
                QueueView {}
                ImportView {
                    onOpenSettings: win.navigate("settings", 0)
                    onOpenPlaylist: (id) => win.navigate("playlist", id)
                }
                SettingsView {}
                LyricsView {}
                StatsView {}
                JamView {}
                UpdatesView {}
                ArtistView {}
                ColumnLayout {
                    id: collectionView
                    spacing: 14
                    readonly property var item: backend.currentCollection
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 18
                        Rectangle {
                            Layout.preferredWidth: 108
                            Layout.preferredHeight: 108
                            radius: 8
                            color: OTheme.panel2
                            clip: true
                            Image {
                                anchors.fill: parent
                                source: collectionView.item.cover || ""
                                sourceSize: Qt.size(216, 216)
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: true
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            Text {
                                text: collectionView.item.kind || "Collection"
                                color: OTheme.muted
                                font.pixelSize: 12
                            }
                            Text {
                                text: collectionView.item.title || collectionView.item.name || ""
                                color: OTheme.text
                                font.pixelSize: 28
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            RowLayout {
                                spacing: 8
                                AbstractButton {
                                    visible: !!(collectionView.item.artist)
                                    padding: 0
                                    focusPolicy: Qt.NoFocus
                                    onClicked: backend.openArtist(
                                        collectionView.item.artistId || "",
                                        collectionView.item.artist || "", "")
                                    background: Item {}
                                    contentItem: Text {
                                        text: collectionView.item.artist || ""
                                        color: OTheme.accent
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                    }
                                }
                                Text {
                                    text: collectionView.item.year || collectionView.item.subtitle || ""
                                    color: OTheme.muted
                                    font.pixelSize: 13
                                }
                            }
                            RowLayout {
                                Layout.topMargin: 4
                                spacing: 8
                                PillButton {
                                    text: "Lire"
                                    iconName: "play"
                                    primary: true
                                    enabled: !backend.collectionLoading && backend.collectionTracks.count > 0
                                    onClicked: backend.playCollection(false, 0)
                                }
                                PillButton {
                                    text: "Aléatoire"
                                    iconName: "shuffle"
                                    enabled: !backend.collectionLoading && backend.collectionTracks.count > 0
                                    onClicked: backend.playCollection(true, 0)
                                }
                                PillButton {
                                    text: "Enregistrer"
                                    iconName: "plus"
                                    enabled: !backend.collectionLoading && backend.collectionTracks.count > 0
                                    onClicked: backend.saveCollectionAsPlaylist(false)
                                }
                                PillButton {
                                    text: "Télécharger"
                                    iconName: "download-circle"
                                    enabled: !backend.collectionLoading && backend.collectionTracks.count > 0
                                    onClicked: backend.saveCollectionAsPlaylist(true)
                                }
                            }
                        }
                    }
                    RowLayout {
                        visible: backend.collectionLoading
                        spacing: 10
                        Spinner {}
                        Text { text: "Chargement des morceaux…"; color: OTheme.muted; font.pixelSize: 14 }
                    }
                    TrackList {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: !backend.collectionLoading
                        listName: "collection"
                        model: backend.collectionTracks
                    }
                }
            }
        }

        PlayerBar {
            id: player
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 92
            lyricsOpen: win.view === "lyrics"
            onToggleLyrics: win.toggleLyrics()
        }
    }

    Toasts {
        id: toasts
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: OTheme.mobile ? MobileTheme.bottomInset(backend.hasTrack, backend.safeBottom) + 8 : player.height + 16
        width: parent.width
        z: 50
    }

    Connections {
        target: backend
        function onToast(message, error) { toasts.show(message, error) }
        function onCollabPlaylistOpened(id) {
            if (!OTheme.mobile && id > 0)
                win.navigate("playlist", id)
        }
        function onArtistPageOpened() {
            if (!OTheme.mobile)
                win.navigate("artist", 0)
        }
        function onCollectionOpened() {
            if (!OTheme.mobile)
                win.navigate("collection", 0)
        }
        function onStylesCatalogChanged() {
            if (styleDialog.opened && styleDialog.trackId > 0)
                styleDialog.syncFromBackend()
        }
    }
}
