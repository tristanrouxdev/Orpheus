import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Vue Bibliothèque mobile style Spotify : en-tête collant, recherche, filtres, tri, liste/grille.
Item {
    id: root

    signal openProfile()
    signal openPlaylist(var id)
    signal newPlaylist()
    signal openPlaylistOptions(var pl, int idx, int total)

    property string filterKind: "all"       // "all" | "user" | "downloaded" | "spotify" | "youtube"
    property string sortKey: "order"        // "order" | "name" | "tracks" | "size"
    property bool gridMode: false
    property bool searchOpen: false
    property bool downloadsBannerOpen: false
    property string searchQuery: ""

    readonly property var sortOptions: [
        { key: "order",  label: "Ordre" },
        { key: "name",   label: "Alphabétique" },
        { key: "tracks", label: "Nombre de titres" },
        { key: "size",   label: "Taille disque" }
    ]

    readonly property string currentSortLabel: {
        for (let i = 0; i < sortOptions.length; ++i) {
            if (sortOptions[i].key === sortKey)
                return sortOptions[i].label
        }
        return "Ordre"
    }

    readonly property var filterPills: [
        { key: "all",        label: "Toutes" },
        { key: "user",       label: "Playlists" },
        { key: "collab",     label: "Collaboratives" },
        { key: "downloaded", label: "Téléchargées" },
        { key: "spotify",    label: "Spotify" },
        { key: "youtube",    label: "YouTube" }
    ]

    readonly property var filteredPlaylists: {
        const list = backend.playlists || []
        const q = root.searchQuery.trim().toLowerCase()
        const fk = root.filterKind
        const out = []

        for (let i = 0; i < list.length; ++i) {
            const pl = list[i]
            if (!pl) continue
            const kind = pl.kind || ""
            const ready = pl.readyCount || 0

            if (fk === "user" && kind === "cache") continue
            if (fk === "collab" && kind !== "collab") continue
            if (fk === "downloaded" && !(ready > 0)) continue
            if (fk === "spotify" && kind !== "spotify") continue
            if (fk === "youtube" && kind !== "youtube") continue
            if (q !== "" && (pl.name || "").toLowerCase().indexOf(q) === -1) continue

            const copy = Object.assign({}, pl)
            copy.origIndex = i
            out.push(copy)
        }

        const sk = root.sortKey
        if (sk === "name") {
            out.sort((a, b) => (a.name || "").localeCompare(b.name || ""))
        } else if (sk === "tracks") {
            out.sort((a, b) => (b.trackCount || 0) - (a.trackCount || 0))
        } else if (sk === "size") {
            out.sort((a, b) => (b.diskSize || 0) - (a.diskSize || 0))
        }

        return out
    }

    function originalIndexFor(pl) {
        if (!pl) return -1
        if (pl.origIndex !== undefined)
            return pl.origIndex
        const list = backend.playlists || []
        return list.findIndex(x => x.id === pl.id)
    }

    function subtitleFor(pl) {
        const kind = pl.kind || ""
        const kindLabel = kind === "spotify" ? "Spotify"
                        : kind === "youtube" ? "YouTube"
                        : kind === "local" ? "Appareil"
                        : kind === "collab" ? "Collaborative"
                        : "Playlist"
        const count = pl.trackCount || 0
        const sizeText = pl.diskSizeText || "0 octet"
        if (kind === "collab") {
            const mc = (pl.collabMembers || []).length
            const mText = mc > 0 ? (" • " + mc + (mc > 1 ? " pers." : " pers.")) : ""
            return kindLabel + mText + " • " + count + (count > 1 ? " titres" : " titre")
        }
        return kindLabel + " • " + count + (count > 1 ? " titres • " : " titre • ") + sizeText
    }

    Connections {
        target: backend
        function onDownloadsChanged() {
            if (backend.downloadsCount === 0)
                root.downloadsBannerOpen = false
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // En-tête collant.
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: headerCol.implicitHeight + backend.safeTop
            color: MobileTheme.bg

            ColumnLayout {
                id: headerCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.topMargin: backend.safeTop
                spacing: 8

                // Barre de titre + avatar + actions.
                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 56
                    Layout.leftMargin: 10
                    Layout.rightMargin: 16
                    spacing: 4

                    AbstractButton {
                        id: avatarBtn
                        Layout.preferredWidth: 44
                        Layout.preferredHeight: 44
                        Layout.alignment: Qt.AlignVCenter
                        padding: 0
                        focusPolicy: Qt.NoFocus
                        onClicked: root.openProfile()
                        background: Item {}
                        contentItem: Item {
                            Rectangle {
                                anchors.centerIn: parent
                                width: 32
                                height: 32
                                radius: 16
                                color: avatarBtn.down ? MobileTheme.surfacePressed : MobileTheme.surface
                                border.color: "#1FFFFFFF"
                                border.width: 1
                                Image {
                                    anchors.centerIn: parent
                                    width: 22
                                    height: 22
                                    source: OTheme.icon("orpheus")
                                    sourceSize: Qt.size(44, 44)
                                }
                            }
                        }
                    }

                    Text {
                        text: "Bibliothèque"
                        color: MobileTheme.text
                        font.pixelSize: 23
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                    }

                    // Bouton téléchargements avec indicateur animé et badge compteur.
                    AbstractButton {
                        id: dlBtn
                        Layout.preferredWidth: 36
                        Layout.preferredHeight: 36
                        Layout.alignment: Qt.AlignVCenter
                        focusPolicy: Qt.NoFocus
                        onClicked: {
                            if (backend.downloadsCount > 0)
                                root.downloadsBannerOpen = !root.downloadsBannerOpen
                            else
                                root.downloadsBannerOpen = false
                        }
                        background: Rectangle {
                            radius: 18
                            color: dlBtn.down ? "#22FFFFFF" : "transparent"
                        }
                        contentItem: Item {
                            Icon {
                                id: dlBtnSpin
                                anchors.centerIn: parent
                                visible: backend.downloadsCount > 0
                                iconName: "loader"
                                size: 20
                                color: MobileTheme.accent
                                RotationAnimator on rotation {
                                    running: dlBtnSpin.visible
                                    from: 0; to: 360; duration: 900; loops: Animation.Infinite
                                }
                            }
                            Icon {
                                anchors.centerIn: parent
                                visible: backend.downloadsCount === 0
                                iconName: "download-circle"
                                size: 20
                                color: MobileTheme.textMuted
                            }
                            Rectangle {
                                visible: backend.downloadsCount > 0
                                anchors.top: parent.top
                                anchors.right: parent.right
                                anchors.topMargin: 2
                                anchors.rightMargin: 1
                                height: 15
                                width: Math.max(15, dlCountTxt.implicitWidth + 6)
                                radius: 7.5
                                color: MobileTheme.accent
                                Text {
                                    id: dlCountTxt
                                    anchors.centerIn: parent
                                    text: backend.downloadsCount > 99 ? "99+" : String(backend.downloadsCount)
                                    color: MobileTheme.accentText
                                    font.pixelSize: 9
                                    font.weight: Font.Bold
                                }
                            }
                        }
                    }

                    // Bouton recherche.
                    AbstractButton {
                        id: searchBtn
                        Layout.preferredWidth: 36
                        Layout.preferredHeight: 36
                        Layout.alignment: Qt.AlignVCenter
                        focusPolicy: Qt.NoFocus
                        onClicked: {
                            root.searchOpen = !root.searchOpen
                            if (root.searchOpen) {
                                searchField.forceActiveFocus()
                            } else {
                                searchField.text = ""
                                root.searchQuery = ""
                                searchField.focus = false
                            }
                        }
                        background: Rectangle {
                            radius: 18
                            color: searchBtn.down ? "#22FFFFFF" : "transparent"
                        }
                        contentItem: Item {
                            Icon {
                                anchors.centerIn: parent
                                iconName: root.searchOpen ? "close" : "search"
                                size: 20
                                color: root.searchOpen ? MobileTheme.accent : MobileTheme.text
                            }
                        }
                    }

                    // Bouton nouvelle playlist.
                    AbstractButton {
                        id: addBtn
                        Layout.preferredWidth: 36
                        Layout.preferredHeight: 36
                        Layout.alignment: Qt.AlignVCenter
                        focusPolicy: Qt.NoFocus
                        onClicked: root.newPlaylist()
                        background: Rectangle {
                            radius: 18
                            color: addBtn.down ? "#22FFFFFF" : "transparent"
                        }
                        contentItem: Item {
                            Icon {
                                anchors.centerIn: parent
                                iconName: "plus"
                                size: 22
                                color: MobileTheme.text
                            }
                        }
                    }
                }

                // Champ de recherche inline repliable.
                Rectangle {
                    visible: root.searchOpen
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.preferredHeight: 38
                    radius: 19
                    color: MobileTheme.pill

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 8
                        spacing: 8

                        Icon {
                            iconName: "search"
                            size: 16
                            color: MobileTheme.textSecondary
                            Layout.alignment: Qt.AlignVCenter
                        }

                        TextField {
                            id: searchField
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            placeholderText: "Filtrer les playlists"
                            placeholderTextColor: MobileTheme.textMuted
                            color: MobileTheme.text
                            font.pixelSize: 14
                            padding: 0
                            verticalAlignment: TextInput.AlignVCenter
                            selectByMouse: true
                            background: Item {}
                            onTextChanged: root.searchQuery = text
                        }

                        AbstractButton {
                            id: clearBtn
                            visible: searchField.text !== ""
                            Layout.preferredWidth: 28
                            Layout.preferredHeight: 28
                            Layout.alignment: Qt.AlignVCenter
                            focusPolicy: Qt.NoFocus
                            onClicked: {
                                searchField.text = ""
                                root.searchQuery = ""
                            }
                            background: Rectangle {
                                radius: 14
                                color: clearBtn.down ? "#22FFFFFF" : "transparent"
                            }
                            contentItem: Item {
                                Icon {
                                    anchors.centerIn: parent
                                    iconName: "close"
                                    size: 14
                                    color: MobileTheme.textSecondary
                                }
                            }
                        }
                    }
                }

                // Bandeau horizontal des filtres (pilules).
                Flickable {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 32
                    Layout.bottomMargin: 10
                    contentWidth: pillRow.implicitWidth + 32
                    contentHeight: 32
                    flickableDirection: Flickable.HorizontalFlick
                    boundsBehavior: Flickable.StopAtBounds
                    clip: true

                    Row {
                        id: pillRow
                        x: 16
                        height: 32
                        spacing: 8

                        Repeater {
                            model: root.filterPills
                            delegate: AbstractButton {
                                id: pillBtn
                                required property var modelData
                                readonly property bool active: root.filterKind === modelData.key
                                height: 32
                                implicitWidth: pillLbl.implicitWidth + 28
                                focusPolicy: Qt.NoFocus
                                onClicked: root.filterKind = modelData.key
                                background: Rectangle {
                                    radius: 16
                                    color: pillBtn.active ? MobileTheme.accent
                                                          : (pillBtn.down ? MobileTheme.surfacePressed : MobileTheme.pill)
                                }
                                contentItem: Text {
                                    id: pillLbl
                                    text: pillBtn.modelData.label
                                    color: pillBtn.active ? MobileTheme.accentText : MobileTheme.text
                                    font.pixelSize: 13
                                    font.weight: pillBtn.active ? Font.DemiBold : Font.Medium
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: "#20FFFFFF"
            }
        }

        // Bannière repliable d'état des téléchargements en cours.
        Rectangle {
            visible: root.downloadsBannerOpen && backend.downloadsCount > 0
            Layout.fillWidth: true
            implicitHeight: dlBannerRow.implicitHeight + 16
            color: MobileTheme.surfaceElevated

            RowLayout {
                id: dlBannerRow
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 16
                anchors.rightMargin: 10
                spacing: 10

                Icon {
                    id: dlBannerSpin
                    iconName: "loader"
                    size: 16
                    color: MobileTheme.accent
                    Layout.alignment: Qt.AlignVCenter
                    RotationAnimator on rotation {
                        running: dlBannerSpin.visible
                        from: 0; to: 360; duration: 900; loops: Animation.Infinite
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1
                    Repeater {
                        model: (backend.downloadsText || (backend.downloadsCount + " téléchargement(s) en cours")).split("\n")
                        delegate: Text {
                            required property string modelData
                            required property int index
                            text: modelData
                            color: index === 0 ? MobileTheme.text : MobileTheme.textSecondary
                            font.pixelSize: index === 0 ? 13 : 12
                            font.weight: index === 0 ? Font.Medium : Font.Normal
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                }

                AbstractButton {
                    id: dlCloseBtn
                    Layout.preferredWidth: 32
                    Layout.preferredHeight: 32
                    Layout.alignment: Qt.AlignVCenter
                    focusPolicy: Qt.NoFocus
                    onClicked: root.downloadsBannerOpen = false
                    background: Rectangle {
                        radius: 16
                        color: dlCloseBtn.down ? "#22FFFFFF" : "transparent"
                    }
                    contentItem: Item {
                        Icon {
                            anchors.centerIn: parent
                            iconName: "close"
                            size: 15
                            color: MobileTheme.textSecondary
                        }
                    }
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: MobileTheme.divider
            }
        }

        // Ligne Tri & Bascule Liste/Grille.
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 44

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 12
                spacing: 8

                AbstractButton {
                    id: sortBtn
                    Layout.alignment: Qt.AlignVCenter
                    implicitHeight: 36
                    implicitWidth: sortBtnRow.implicitWidth + 8
                    focusPolicy: Qt.NoFocus
                    onClicked: sortSheet.show()
                    background: Rectangle {
                        radius: 8
                        color: sortBtn.down ? "#18FFFFFF" : "transparent"
                    }
                    contentItem: RowLayout {
                        id: sortBtnRow
                        spacing: 7
                        Icon {
                            iconName: "sort"
                            size: 16
                            color: MobileTheme.text
                            Layout.alignment: Qt.AlignVCenter
                        }
                        Text {
                            text: root.currentSortLabel
                            color: MobileTheme.text
                            font.pixelSize: 13
                            font.weight: Font.Medium
                            Layout.alignment: Qt.AlignVCenter
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                AbstractButton {
                    id: viewBtn
                    Layout.preferredWidth: 36
                    Layout.preferredHeight: 36
                    Layout.alignment: Qt.AlignVCenter
                    focusPolicy: Qt.NoFocus
                    onClicked: root.gridMode = !root.gridMode
                    background: Rectangle {
                        radius: 18
                        color: viewBtn.down ? "#22FFFFFF" : "transparent"
                    }
                    contentItem: Item {
                        Icon {
                            anchors.centerIn: parent
                            iconName: root.gridMode ? "list" : "grid"
                            size: 18
                            color: MobileTheme.text
                        }
                    }
                }
            }
        }

        // Zone principale scrollable (Liste / Grille / État vide).
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            // Mode Liste.
            ListView {
                id: playlistList
                anchors.fill: parent
                visible: !root.gridMode && root.filteredPlaylists.length > 0
                model: root.filteredPlaylists
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                footer: Item {
                    width: 1
                    height: MobileTheme.bottomInset(backend.hasTrack, backend.safeBottom)
                }

                delegate: ItemDelegate {
                    id: plRow
                    required property var modelData
                    required property int index

                    readonly property bool isPlaying: backend.playingPlaylistId === modelData.id
                    readonly property bool isCache: (modelData.kind || "") === "cache"
                    readonly property bool allReady: (modelData.trackCount || 0) > 0
                                                  && (modelData.readyCount || 0) === (modelData.trackCount || 0)

                    width: ListView.view ? ListView.view.width : 0
                    implicitHeight: 76
                    height: 76
                    hoverEnabled: false
                    padding: 0
                    leftPadding: 16
                    rightPadding: 4
                    focusPolicy: Qt.NoFocus

                    onClicked: root.openPlaylist(modelData.id)
                    onPressAndHold: {
                        const origIdx = root.originalIndexFor(modelData)
                        const list = backend.playlists || []
                        root.openPlaylistOptions(list[origIdx] || modelData, origIdx, list.length)
                    }

                    background: Rectangle {
                        color: plRow.down ? "#22FFFFFF" : "transparent"
                    }

                    contentItem: RowLayout {
                        spacing: 12

                        MobileCoverArt {
                            size: 64
                            radius: 4
                            kind: plRow.modelData.kind || ""
                            covers: plRow.modelData.covers || []
                            cover: plRow.modelData.cover || ""
                            Layout.alignment: Qt.AlignVCenter
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 3

                            Text {
                                text: plRow.modelData.name || ""
                                color: plRow.isPlaying ? MobileTheme.accent : MobileTheme.text
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 5

                                Icon {
                                    visible: plRow.isCache
                                    iconName: "pin"
                                    size: 12
                                    color: MobileTheme.accent
                                    Layout.alignment: Qt.AlignVCenter
                                }

                                Icon {
                                    visible: (plRow.modelData.kind || "") === "collab"
                                    iconName: "users"
                                    size: 12
                                    color: MobileTheme.accent
                                    Layout.alignment: Qt.AlignVCenter
                                }

                                Icon {
                                    visible: plRow.allReady
                                    iconName: "download-circle"
                                    size: 13
                                    color: MobileTheme.accent
                                    Layout.alignment: Qt.AlignVCenter
                                }

                                Text {
                                    text: root.subtitleFor(plRow.modelData)
                                    color: MobileTheme.textSecondary
                                    font.pixelSize: 13
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }
                        }

                        AbstractButton {
                            id: plMoreBtn
                            Layout.preferredWidth: 42
                            Layout.preferredHeight: 56
                            Layout.alignment: Qt.AlignVCenter
                            focusPolicy: Qt.NoFocus
                            onClicked: {
                                const origIdx = root.originalIndexFor(plRow.modelData)
                                const list = backend.playlists || []
                                root.openPlaylistOptions(list[origIdx] || plRow.modelData, origIdx, list.length)
                            }
                            background: Rectangle {
                                radius: 21
                                color: plMoreBtn.down ? "#22FFFFFF" : "transparent"
                            }
                            contentItem: Item {
                                Icon {
                                    anchors.centerIn: parent
                                    iconName: "more-vert"
                                    size: 18
                                    color: MobileTheme.textSecondary
                                }
                            }
                        }
                    }
                }
            }

            // Mode Grille (2 colonnes).
            Flickable {
                id: gridFlick
                anchors.fill: parent
                visible: root.gridMode && root.filteredPlaylists.length > 0
                contentWidth: width
                contentHeight: gridCol.implicitHeight
                flickableDirection: Flickable.VerticalFlick
                boundsBehavior: Flickable.StopAtBounds
                clip: true

                Column {
                    id: gridCol
                    width: gridFlick.width
                    topPadding: 4
                    leftPadding: 16
                    rightPadding: 16

                    readonly property int cardW: Math.max(80, Math.floor((gridFlick.width - 32 - 12) / 2))

                    GridLayout {
                        width: gridCol.cardW * 2 + 12
                        columns: 2
                        columnSpacing: 12
                        rowSpacing: 16

                        Repeater {
                            model: root.gridMode ? root.filteredPlaylists : []
                            delegate: ItemDelegate {
                                id: cardDelegate
                                required property var modelData
                                required property int index

                                readonly property bool isPlaying: backend.playingPlaylistId === modelData.id
                                readonly property bool isCache: (modelData.kind || "") === "cache"
                                readonly property bool allReady: (modelData.trackCount || 0) > 0
                                                              && (modelData.readyCount || 0) === (modelData.trackCount || 0)

                                Layout.preferredWidth: gridCol.cardW
                                Layout.alignment: Qt.AlignTop
                                implicitWidth: gridCol.cardW
                                implicitHeight: cardInner.implicitHeight
                                padding: 0
                                hoverEnabled: false
                                focusPolicy: Qt.NoFocus

                                onClicked: root.openPlaylist(modelData.id)
                                onPressAndHold: {
                                    const origIdx = root.originalIndexFor(modelData)
                                    const list = backend.playlists || []
                                    root.openPlaylistOptions(list[origIdx] || modelData, origIdx, list.length)
                                }

                                background: Rectangle {
                                    radius: 6
                                    color: cardDelegate.down ? "#22FFFFFF" : "transparent"
                                }

                                contentItem: Column {
                                    id: cardInner
                                    width: gridCol.cardW
                                    spacing: 6

                                    MobileCoverArt {
                                        size: gridCol.cardW
                                        radius: 6
                                        kind: cardDelegate.modelData.kind || ""
                                        covers: cardDelegate.modelData.covers || []
                                        cover: cardDelegate.modelData.cover || ""
                                    }

                                    Text {
                                        width: gridCol.cardW
                                        text: cardDelegate.modelData.name || ""
                                        color: cardDelegate.isPlaying ? MobileTheme.accent : MobileTheme.text
                                        font.pixelSize: 14
                                        font.weight: Font.Bold
                                        maximumLineCount: 1
                                        elide: Text.ElideRight
                                    }

                                    RowLayout {
                                        width: gridCol.cardW
                                        spacing: 4

                                        Icon {
                                            visible: cardDelegate.isCache
                                            iconName: "pin"
                                            size: 11
                                            color: MobileTheme.accent
                                            Layout.alignment: Qt.AlignVCenter
                                        }

                                        Icon {
                                            visible: cardDelegate.allReady
                                            iconName: "download-circle"
                                            size: 12
                                            color: MobileTheme.accent
                                            Layout.alignment: Qt.AlignVCenter
                                        }

                                        Text {
                                            text: (cardDelegate.modelData.trackCount || 0) + ((cardDelegate.modelData.trackCount || 0) > 1 ? " titres" : " titre")
                                            color: MobileTheme.textSecondary
                                            font.pixelSize: 12
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Item {
                        width: 1
                        height: MobileTheme.bottomInset(backend.hasTrack, backend.safeBottom)
                    }
                }
            }

            // État vide.
            ColumnLayout {
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 280)
                visible: root.filteredPlaylists.length === 0
                spacing: 8

                Icon {
                    iconName: root.searchQuery.trim() !== "" || root.filterKind !== "all" ? "search" : "music"
                    size: 36
                    color: MobileTheme.textMuted
                    Layout.alignment: Qt.AlignHCenter
                }

                Text {
                    text: root.searchQuery.trim() !== "" || root.filterKind !== "all"
                          ? "Aucune playlist correspondante"
                          : "Votre bibliothèque est vide"
                    color: MobileTheme.text
                    font.pixelSize: 16
                    font.weight: Font.Bold
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                Text {
                    text: root.searchQuery.trim() !== "" || root.filterKind !== "all"
                          ? "Essayez un autre filtre ou mot-clé."
                          : "Appuyez sur + pour créer ou importer une playlist."
                    color: MobileTheme.textSecondary
                    font.pixelSize: 13
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }
        }
    }

    // Feuille de choix du tri.
    MobileBottomSheet {
        id: sortSheet
        title: "Trier par"
        bottomOffset: MobileTheme.bottomInset(backend.hasTrack, backend.safeBottom)
        sideMargin: 10
        cardRadius: 20
        fillBottom: false

        Repeater {
            model: root.sortOptions
            delegate: ItemDelegate {
                id: sortOpt
                required property var modelData
                readonly property bool selected: root.sortKey === modelData.key

                Layout.fillWidth: true
                implicitHeight: 50
                leftPadding: 20
                rightPadding: 20
                focusPolicy: Qt.NoFocus

                onClicked: {
                    root.sortKey = modelData.key
                    sortSheet.close()
                }

                background: Rectangle {
                    color: sortOpt.down ? "#22FFFFFF" : "transparent"
                }

                contentItem: RowLayout {
                    spacing: 12

                    Text {
                        text: sortOpt.modelData.label
                        color: sortOpt.selected ? MobileTheme.accent : MobileTheme.text
                        font.pixelSize: 15
                        font.weight: sortOpt.selected ? Font.DemiBold : Font.Normal
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    Rectangle {
                        visible: sortOpt.selected
                        Layout.preferredWidth: 10
                        Layout.preferredHeight: 10
                        radius: 5
                        color: MobileTheme.accent
                        Layout.alignment: Qt.AlignVCenter
                    }
                }
            }
        }
    }
}
