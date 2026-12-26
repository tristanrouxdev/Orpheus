import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Écran d'accueil mobile style Spotify : filtres en pilules, accès rapide, carte vedette, carrousels et stats.
Item {
    id: root

    signal openProfile()
    signal openPlaylist(var id)
    signal openView(string view)
    signal openTrackMenu(string listName, int row, var info)

    property string activeFilter: "all" // "all" | "playlists" | "local" | "stats"
    property int statsDays: 30

    readonly property var quickPlaylists: (backend.playlists || []).slice(0, 8)
    readonly property var localPlaylists: (backend.playlists || []).filter(p => (p && (p.readyCount || 0) > 0))
    readonly property int gridCardSize: Math.max(80, Math.floor((flick.width - MobileTheme.screenPad * 2 - 12) / 2))

    function fmtNum(n) {
        return Number(n || 0).toLocaleString(Qt.locale(), "f", 0)
    }

    function trackCountText(n) {
        const count = n || 0
        return count + (count > 1 ? " titres" : " titre")
    }

    onActiveFilterChanged: {
        if (activeFilter === "stats")
            backend.loadStats(statsDays)
    }

    onVisibleChanged: {
        if (visible && activeFilter === "stats")
            backend.loadStats(statsDays)
    }

    // ---------- Barre supérieure collante ----------
    Rectangle {
        id: topBar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 56
        color: MobileTheme.bg
        z: 2

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: MobileTheme.screenPad - 6
            anchors.rightMargin: MobileTheme.screenPad
            spacing: 6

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

                        Image {
                            source: OTheme.icon("orpheus")
                            sourceSize: Qt.size(48, 48)
                            width: 22
                            height: 22
                            anchors.centerIn: parent
                        }
                    }
                }
            }

            Flickable {
                id: chipFlick
                Layout.fillWidth: true
                Layout.preferredHeight: MobileTheme.chipHeight
                Layout.alignment: Qt.AlignVCenter
                contentWidth: chipRow.implicitWidth
                contentHeight: height
                flickableDirection: Flickable.HorizontalFlick
                boundsBehavior: Flickable.StopAtBounds
                clip: true

                Row {
                    id: chipRow
                    height: chipFlick.height
                    spacing: 8

                    Repeater {
                        model: [
                            { key: "all", label: "Tout" },
                            { key: "playlists", label: "Playlists" },
                            { key: "local", label: "Local" },
                            { key: "stats", label: "Stats" }
                        ]

                        delegate: AbstractButton {
                            id: chipBtn
                            required property var modelData
                            readonly property bool active: root.activeFilter === modelData.key
                            height: MobileTheme.chipHeight
                            implicitWidth: chipLabel.implicitWidth + 32
                            implicitHeight: MobileTheme.chipHeight
                            padding: 0
                            hoverEnabled: false
                            focusPolicy: Qt.NoFocus
                            onClicked: root.activeFilter = modelData.key

                            background: Rectangle {
                                radius: 16
                                color: chipBtn.active
                                       ? (chipBtn.down ? MobileTheme.accentPressed : MobileTheme.accent)
                                       : (chipBtn.down ? MobileTheme.surfacePressed : MobileTheme.pill)
                            }

                            contentItem: Text {
                                id: chipLabel
                                text: chipBtn.modelData.label
                                color: chipBtn.active ? MobileTheme.accentText : MobileTheme.text
                                font.pixelSize: 13
                                font.weight: chipBtn.active ? Font.DemiBold : Font.Medium
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }
                }
            }
        }
    }

    // ---------- Contenu principal défilable ----------
    Flickable {
        id: flick
        anchors.top: topBar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        contentWidth: width
        contentHeight: mainCol.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        ColumnLayout {
            id: mainCol
            width: flick.width
            spacing: 20

            // ==================== FILTRE : TOUT ====================

            // 1. Grille rapide 2 colonnes (jusqu'à 8 playlists)
            GridLayout {
                visible: root.activeFilter === "all" && root.quickPlaylists.length > 0
                Layout.fillWidth: true
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
                Layout.topMargin: 4
                columns: 2
                columnSpacing: 8
                rowSpacing: 8

                Repeater {
                    model: root.quickPlaylists

                    delegate: AbstractButton {
                        id: quickTile
                        required property var modelData
                        readonly property bool isPlaying: backend.playingPlaylistId === modelData.id && !backend.paused

                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.preferredHeight: 56
                        implicitHeight: 56
                        padding: 0
                        hoverEnabled: false
                        focusPolicy: Qt.NoFocus
                        onClicked: root.openPlaylist(modelData.id)

                        background: Rectangle {
                            radius: 4
                            color: quickTile.down ? MobileTheme.surfacePressed : MobileTheme.surface
                        }

                        contentItem: RowLayout {
                            spacing: 8

                            MobileCoverArt {
                                size: 56
                                radius: 4
                                kind: quickTile.modelData.kind || ""
                                covers: quickTile.modelData.covers || []
                                cover: quickTile.modelData.cover || ""
                                Layout.alignment: Qt.AlignVCenter
                            }

                            Text {
                                text: quickTile.modelData.name || ""
                                color: MobileTheme.text
                                font.pixelSize: 13
                                font.weight: Font.Bold
                                maximumLineCount: 2
                                wrapMode: Text.Wrap
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                                Layout.rightMargin: quickTile.isPlaying ? 0 : 8
                                Layout.alignment: Qt.AlignVCenter
                            }

                            Row {
                                visible: quickTile.isPlaying
                                spacing: 2
                                Layout.rightMargin: 8
                                Layout.alignment: Qt.AlignVCenter
                                Repeater {
                                    model: 3
                                    Rectangle {
                                        width: 3
                                        height: 3
                                        radius: 1.5
                                        color: MobileTheme.accent
                                    }
                                }
                            }
                        }
                    }
                }

                // Maintient 2 colonnes strictement égales s'il n'y a qu'une playlist
                Item {
                    visible: root.quickPlaylists.length === 1
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 1
                }
            }

            // 2a. Carte vedette : Jam en cours
            Text {
                visible: root.activeFilter === "all" && backend.jam.active
                text: "Jam en cours"
                color: MobileTheme.text
                font.pixelSize: 20
                font.weight: Font.Bold
                elide: Text.ElideRight
                Layout.fillWidth: true
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
            }

            Rectangle {
                visible: root.activeFilter === "all" && backend.jam.active
                Layout.fillWidth: true
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
                implicitHeight: jamRow.implicitHeight + 28
                radius: 10
                color: jamCardArea.pressed ? "#224230" : "#193022"
                border.color: MobileTheme.accent
                border.width: 1

                MouseArea {
                    id: jamCardArea
                    anchors.fill: parent
                    onClicked: root.openView("jam")
                }

                RowLayout {
                    id: jamRow
                    anchors {
                        left: parent.left
                        right: parent.right
                        verticalCenter: parent.verticalCenter
                        margins: 14
                    }
                    spacing: 12

                    Rectangle {
                        Layout.preferredWidth: 48
                        Layout.preferredHeight: 48
                        Layout.alignment: Qt.AlignVCenter
                        radius: 24
                        color: "#244732"

                        Icon {
                            anchors.centerIn: parent
                            iconName: "jam"
                            size: 24
                            color: MobileTheme.accent
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 2

                        Text {
                            text: backend.jam.name || "Jam en cours"
                            color: MobileTheme.text
                            font.pixelSize: 15
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Text {
                            visible: text !== ""
                            text: backend.jam.statusText || ""
                            color: MobileTheme.textSecondary
                            font.pixelSize: 13
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Text {
                            readonly property int memberCount: backend.jam.members ? backend.jam.members.length : 0
                            visible: memberCount > 0
                            text: memberCount + (memberCount > 1 ? " participants" : " participant")
                            color: MobileTheme.accent
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }

                    AbstractButton {
                        Layout.preferredWidth: 40
                        Layout.preferredHeight: 40
                        Layout.alignment: Qt.AlignVCenter
                        implicitWidth: 40
                        implicitHeight: 40
                        focusPolicy: Qt.NoFocus
                        hoverEnabled: false
                        onClicked: root.openView("jam")

                        background: Rectangle {
                            radius: 20
                            color: parent.down ? "#E0E0E0" : "#FFFFFF"
                        }

                        contentItem: Item {
                            Icon {
                                anchors.centerIn: parent
                                iconName: "play"
                                size: 18
                                color: "#000000"
                            }
                        }
                    }
                }
            }

            // 2b. Carte vedette : Dernière écoute (index 0 de backend.recentTracks via ListView horizontal)
            ListView {
                id: heroList
                visible: root.activeFilter === "all" && !backend.jam.active && backend.recentTracks.count > 0
                Layout.fillWidth: true
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
                Layout.preferredHeight: 116
                orientation: ListView.Horizontal
                interactive: false
                clip: true
                cacheBuffer: 0
                boundsBehavior: Flickable.StopAtBounds
                model: backend.recentTracks

                delegate: Rectangle {
                    id: heroCard
                    required property int index
                    required property var model

                    readonly property var tId: model ? model.trackId : 0
                    readonly property string tTitle: model ? model.title : ""
                    readonly property string tArtist: model ? model.artist : ""
                    readonly property string tCover: model ? model.cover : ""
                    readonly property string tState: model ? model.trackState : ""
                    readonly property string tQuality: model ? model.quality : ""
                    readonly property string tInPlaylist: model ? model.inPlaylist : ""
                    readonly property string tExtra: model ? model.extra : ""
                    readonly property var tStyles: model ? model.styles : []

                    width: heroList.width
                    height: 116
                    radius: 10
                    color: heroClick.pressed ? MobileTheme.surface : MobileTheme.surfaceElevated
                    clip: true

                    function trackInfo() {
                        return {
                            trackId: tId,
                            title: tTitle,
                            artist: tArtist,
                            cover: tCover,
                            trackState: tState,
                            quality: tQuality,
                            inPlaylist: tInPlaylist,
                            extra: tExtra,
                            styles: tStyles
                        }
                    }

                    MouseArea {
                        id: heroClick
                        anchors.fill: parent
                        onClicked: backend.play("recent", 0)
                        onPressAndHold: root.openTrackMenu("recent", 0, heroCard.trackInfo())
                    }

                    RowLayout {
                        anchors.fill: parent
                        spacing: 0

                        MobileCoverArt {
                            size: 116
                            radius: 10
                            cover: heroCard.tCover
                            Layout.alignment: Qt.AlignVCenter
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.topMargin: 8
                            Layout.bottomMargin: 8
                            Layout.leftMargin: 12
                            Layout.rightMargin: 10
                            spacing: 1

                            Text {
                                text: "Dernière écoute"
                                color: MobileTheme.textSecondary
                                font.pixelSize: 11
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Text {
                                text: heroCard.tTitle
                                color: MobileTheme.text
                                font.pixelSize: 15
                                font.weight: Font.Bold
                                maximumLineCount: 2
                                wrapMode: Text.Wrap
                                elide: Text.ElideRight
                                lineHeight: 1.05
                                Layout.fillWidth: true
                            }

                            Text {
                                text: heroCard.tArtist
                                color: MobileTheme.textSecondary
                                font.pixelSize: 13
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Item { Layout.fillHeight: true }

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 40
                                spacing: 8

                                AbstractButton {
                                    Layout.preferredWidth: 32
                                    Layout.preferredHeight: 32
                                    Layout.alignment: Qt.AlignVCenter
                                    implicitWidth: 32
                                    implicitHeight: 32
                                    focusPolicy: Qt.NoFocus
                                    hoverEnabled: false
                                    onClicked: root.openTrackMenu("recent", 0, heroCard.trackInfo())

                                    background: Rectangle {
                                        radius: 16
                                        color: parent.down ? "#22FFFFFF" : "transparent"
                                    }

                                    contentItem: Item {
                                        Icon {
                                            anchors.centerIn: parent
                                            iconName: "plus-circle"
                                            size: 22
                                            color: MobileTheme.textSecondary
                                        }
                                    }
                                }

                                Item { Layout.fillWidth: true }

                                AbstractButton {
                                    Layout.preferredWidth: 40
                                    Layout.preferredHeight: 40
                                    Layout.alignment: Qt.AlignVCenter
                                    implicitWidth: 40
                                    implicitHeight: 40
                                    focusPolicy: Qt.NoFocus
                                    hoverEnabled: false
                                    onClicked: backend.play("recent", 0)

                                    background: Rectangle {
                                        radius: 20
                                        color: parent.down ? "#E0E0E0" : "#FFFFFF"
                                    }

                                    contentItem: Item {
                                        Icon {
                                            anchors.centerIn: parent
                                            iconName: (backend.currentTrackId === heroCard.tId && heroCard.tId > 0 && !backend.paused) ? "pause" : "play"
                                            size: 18
                                            color: "#000000"
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // 3. Carrousel « Écoutés récemment »
            Text {
                visible: root.activeFilter === "all" && backend.recentTracks.count > 0
                text: "Écoutés récemment"
                color: MobileTheme.text
                font.pixelSize: 20
                font.weight: Font.Bold
                elide: Text.ElideRight
                Layout.fillWidth: true
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
            }

            ListView {
                visible: root.activeFilter === "all" && backend.recentTracks.count > 0
                Layout.fillWidth: true
                Layout.preferredHeight: 196
                orientation: ListView.Horizontal
                spacing: 12
                leftMargin: MobileTheme.screenPad
                rightMargin: MobileTheme.screenPad
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: backend.recentTracks

                delegate: Item {
                    id: recentCard
                    required property int index
                    required property var model

                    readonly property var tId: model ? model.trackId : 0
                    readonly property string tTitle: model ? model.title : ""
                    readonly property string tArtist: model ? model.artist : ""
                    readonly property string tCover: model ? model.cover : ""
                    readonly property string tState: model ? model.trackState : ""
                    readonly property string tQuality: model ? model.quality : ""
                    readonly property string tInPlaylist: model ? model.inPlaylist : ""
                    readonly property string tExtra: model ? model.extra : ""
                    readonly property var tStyles: model ? model.styles : []
                    readonly property bool isCurrent: (tId || 0) > 0 && tId === backend.currentTrackId

                    width: 140
                    height: 196
                    opacity: recentArea.pressed ? 0.75 : 1.0

                    Column {
                        anchors.fill: parent
                        spacing: 6

                        MobileCoverArt {
                            size: 140
                            radius: 6
                            cover: recentCard.tCover
                        }

                        Text {
                            width: 140
                            text: recentCard.tTitle
                            color: recentCard.isCurrent ? MobileTheme.accent : MobileTheme.text
                            font.pixelSize: 13
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                        }

                        Text {
                            width: 140
                            text: recentCard.tArtist
                            color: MobileTheme.textSecondary
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }

                    MouseArea {
                        id: recentArea
                        anchors.fill: parent
                        onClicked: backend.play("recent", recentCard.index)
                        onPressAndHold: root.openTrackMenu("recent", recentCard.index, {
                            trackId: recentCard.tId,
                            title: recentCard.tTitle,
                            artist: recentCard.tArtist,
                            cover: recentCard.tCover,
                            trackState: recentCard.tState,
                            quality: recentCard.tQuality,
                            inPlaylist: recentCard.tInPlaylist,
                            extra: recentCard.tExtra,
                            styles: recentCard.tStyles
                        })
                    }
                }
            }

            // 4. Carrousel « Vos playlists »
            Text {
                visible: root.activeFilter === "all" && backend.playlists.length > 1
                text: "Vos playlists"
                color: MobileTheme.text
                font.pixelSize: 20
                font.weight: Font.Bold
                elide: Text.ElideRight
                Layout.fillWidth: true
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
            }

            ListView {
                visible: root.activeFilter === "all" && backend.playlists.length > 1
                Layout.fillWidth: true
                Layout.preferredHeight: 196
                orientation: ListView.Horizontal
                spacing: 12
                leftMargin: MobileTheme.screenPad
                rightMargin: MobileTheme.screenPad
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: backend.playlists

                delegate: Item {
                    id: plCarouselCard
                    required property var modelData
                    width: 140
                    height: 196
                    opacity: plCarouselArea.pressed ? 0.75 : 1.0

                    Column {
                        anchors.fill: parent
                        spacing: 6

                        MobileCoverArt {
                            size: 140
                            radius: 6
                            kind: plCarouselCard.modelData.kind || ""
                            covers: plCarouselCard.modelData.covers || []
                            cover: plCarouselCard.modelData.cover || ""
                        }

                        Text {
                            width: 140
                            text: plCarouselCard.modelData.name || ""
                            color: backend.playingPlaylistId === plCarouselCard.modelData.id ? MobileTheme.accent : MobileTheme.text
                            font.pixelSize: 13
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                        }

                        Text {
                            width: 140
                            text: root.trackCountText(plCarouselCard.modelData.trackCount)
                            color: MobileTheme.textSecondary
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }

                    MouseArea {
                        id: plCarouselArea
                        anchors.fill: parent
                        onClicked: root.openPlaylist(plCarouselCard.modelData.id)
                    }
                }
            }

            // 5. Carrousel « Vos titres les plus écoutés »
            Text {
                visible: root.activeFilter === "all" && backend.statsTracks.count > 0
                text: "Vos titres les plus écoutés"
                color: MobileTheme.text
                font.pixelSize: 20
                font.weight: Font.Bold
                elide: Text.ElideRight
                Layout.fillWidth: true
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
            }

            ListView {
                visible: root.activeFilter === "all" && backend.statsTracks.count > 0
                Layout.fillWidth: true
                Layout.preferredHeight: 196
                orientation: ListView.Horizontal
                spacing: 12
                leftMargin: MobileTheme.screenPad
                rightMargin: MobileTheme.screenPad
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: backend.statsTracks

                delegate: Item {
                    id: topCard
                    required property int index
                    required property var model

                    readonly property var tId: model ? model.trackId : 0
                    readonly property string tTitle: model ? model.title : ""
                    readonly property string tArtist: model ? model.artist : ""
                    readonly property string tCover: model ? model.cover : ""
                    readonly property string tState: model ? model.trackState : ""
                    readonly property string tQuality: model ? model.quality : ""
                    readonly property string tInPlaylist: model ? model.inPlaylist : ""
                    readonly property string tExtra: model ? model.extra : ""
                    readonly property var tStyles: model ? model.styles : []
                    readonly property bool isCurrent: (tId || 0) > 0 && tId === backend.currentTrackId

                    width: 140
                    height: 196
                    opacity: topArea.pressed ? 0.75 : 1.0

                    Column {
                        anchors.fill: parent
                        spacing: 6

                        MobileCoverArt {
                            size: 140
                            radius: 6
                            cover: topCard.tCover
                        }

                        Text {
                            width: 140
                            text: topCard.tTitle
                            color: topCard.isCurrent ? MobileTheme.accent : MobileTheme.text
                            font.pixelSize: 13
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                        }

                        Text {
                            width: 140
                            text: topCard.tArtist
                            color: MobileTheme.textSecondary
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }

                    MouseArea {
                        id: topArea
                        anchors.fill: parent
                        onClicked: backend.play("stats", topCard.index)
                        onPressAndHold: root.openTrackMenu("stats", topCard.index, {
                            trackId: topCard.tId,
                            title: topCard.tTitle,
                            artist: topCard.tArtist,
                            cover: topCard.tCover,
                            trackState: topCard.tState,
                            quality: topCard.tQuality,
                            inPlaylist: topCard.tInPlaylist,
                            extra: topCard.tExtra,
                            styles: topCard.tStyles
                        })
                    }
                }
            }

            // 6. Carte de bienvenue (état vide)
            Rectangle {
                visible: root.activeFilter === "all" && backend.playlists.length <= 1 && backend.recentTracks.count === 0
                Layout.fillWidth: true
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
                implicitHeight: welcomeCol.implicitHeight + 40
                radius: 12
                color: MobileTheme.surfaceElevated

                ColumnLayout {
                    id: welcomeCol
                    anchors {
                        left: parent.left
                        right: parent.right
                        verticalCenter: parent.verticalCenter
                        margins: 20
                    }
                    spacing: 12

                    Image {
                        source: OTheme.icon("orpheus")
                        sourceSize: Qt.size(96, 96)
                        Layout.preferredWidth: 48
                        Layout.preferredHeight: 48
                        Layout.alignment: Qt.AlignHCenter
                    }

                    Text {
                        text: "Bienvenue sur Orpheus"
                        color: MobileTheme.text
                        font.pixelSize: 20
                        font.weight: Font.Bold
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Text {
                        text: "Recherchez un morceau ou importez vos playlists pour commencer à écouter."
                        color: MobileTheme.textSecondary
                        font.pixelSize: 13
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.topMargin: 4
                        spacing: 10

                        AbstractButton {
                            implicitWidth: searchPillText.implicitWidth + 32
                            implicitHeight: 36
                            focusPolicy: Qt.NoFocus
                            hoverEnabled: false
                            onClicked: root.openView("search")

                            background: Rectangle {
                                radius: 18
                                color: parent.down ? MobileTheme.accentPressed : MobileTheme.accent
                            }

                            contentItem: Text {
                                id: searchPillText
                                text: "Rechercher"
                                color: MobileTheme.accentText
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }

                        AbstractButton {
                            implicitWidth: importPillText.implicitWidth + 32
                            implicitHeight: 36
                            focusPolicy: Qt.NoFocus
                            hoverEnabled: false
                            onClicked: root.openView("import")

                            background: Rectangle {
                                radius: 18
                                color: parent.down ? MobileTheme.surfacePressed : MobileTheme.pill
                            }

                            contentItem: Text {
                                id: importPillText
                                text: "Importer"
                                color: MobileTheme.text
                                font.pixelSize: 13
                                font.weight: Font.Medium
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }
                }
            }

            // ==================== FILTRE : PLAYLISTS ====================

            GridLayout {
                visible: root.activeFilter === "playlists" && backend.playlists.length > 0
                Layout.fillWidth: true
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
                Layout.topMargin: 4
                columns: 2
                columnSpacing: 12
                rowSpacing: 16

                Repeater {
                    model: backend.playlists

                    delegate: AbstractButton {
                        id: plGridTile
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        implicitHeight: plGridCol.implicitHeight
                        padding: 0
                        hoverEnabled: false
                        focusPolicy: Qt.NoFocus
                        onClicked: root.openPlaylist(modelData.id)

                        background: Item {
                            Rectangle {
                                anchors.fill: parent
                                radius: 8
                                color: plGridTile.down ? "#1AFFFFFF" : "transparent"
                            }
                        }

                        contentItem: ColumnLayout {
                            id: plGridCol
                            spacing: 6

                            MobileCoverArt {
                                size: root.gridCardSize
                                radius: 8
                                kind: plGridTile.modelData.kind || ""
                                covers: plGridTile.modelData.covers || []
                                cover: plGridTile.modelData.cover || ""
                                Layout.alignment: Qt.AlignHCenter
                            }

                            Text {
                                text: plGridTile.modelData.name || ""
                                color: backend.playingPlaylistId === plGridTile.modelData.id ? MobileTheme.accent : MobileTheme.text
                                font.pixelSize: 14
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Text {
                                readonly property string sizeStr: plGridTile.modelData.diskSizeText || ""
                                text: root.trackCountText(plGridTile.modelData.trackCount) + (sizeStr !== "" ? " · " + sizeStr : "")
                                color: MobileTheme.textSecondary
                                font.pixelSize: 12
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }
                    }
                }

                Item {
                    visible: backend.playlists.length === 1
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 1
                }
            }

            Text {
                visible: root.activeFilter === "playlists" && backend.playlists.length === 0
                text: "Aucune playlist pour le moment."
                color: MobileTheme.textSecondary
                font.pixelSize: 14
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                Layout.topMargin: 40
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
            }

            // ==================== FILTRE : LOCAL ====================

            Rectangle {
                visible: root.activeFilter === "local"
                Layout.fillWidth: true
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
                Layout.topMargin: 4
                implicitHeight: cacheSummaryRow.implicitHeight + 28
                radius: 10
                color: cacheCardArea.pressed ? MobileTheme.surface : MobileTheme.surfaceElevated

                MouseArea {
                    id: cacheCardArea
                    anchors.fill: parent
                    onClicked: root.openView("settings")
                }

                RowLayout {
                    id: cacheSummaryRow
                    anchors {
                        left: parent.left
                        right: parent.right
                        verticalCenter: parent.verticalCenter
                        margins: 14
                    }
                    spacing: 12

                    Rectangle {
                        Layout.preferredWidth: 48
                        Layout.preferredHeight: 48
                        Layout.alignment: Qt.AlignVCenter
                        radius: 8
                        color: MobileTheme.surface

                        Icon {
                            anchors.centerIn: parent
                            iconName: "disk"
                            size: 24
                            color: MobileTheme.accent
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 2

                        Text {
                            text: "Stockage local"
                            color: MobileTheme.text
                            font.pixelSize: 15
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Text {
                            text: "Cache audio : " + (backend.cacheInfo || "0 Mo")
                            color: MobileTheme.textSecondary
                            font.pixelSize: 13
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }

                    Icon {
                        iconName: "settings"
                        size: 18
                        color: MobileTheme.textSecondary
                        Layout.alignment: Qt.AlignVCenter
                    }
                }
            }

            Text {
                visible: root.activeFilter === "local" && root.localPlaylists.length > 0
                text: "Disponibles hors ligne"
                color: MobileTheme.text
                font.pixelSize: 20
                font.weight: Font.Bold
                elide: Text.ElideRight
                Layout.fillWidth: true
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
            }

            ColumnLayout {
                visible: root.activeFilter === "local" && root.localPlaylists.length > 0
                Layout.fillWidth: true
                spacing: 0

                Repeater {
                    model: root.activeFilter === "local" ? root.localPlaylists : []

                    delegate: AbstractButton {
                        id: localPlRow
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: 68
                        leftPadding: MobileTheme.screenPad
                        rightPadding: MobileTheme.screenPad
                        hoverEnabled: false
                        focusPolicy: Qt.NoFocus
                        onClicked: root.openPlaylist(modelData.id)

                        background: Rectangle {
                            color: localPlRow.down ? "#22FFFFFF" : "transparent"
                        }

                        contentItem: RowLayout {
                            spacing: 12

                            MobileCoverArt {
                                size: 52
                                radius: 4
                                kind: localPlRow.modelData.kind || ""
                                covers: localPlRow.modelData.covers || []
                                cover: localPlRow.modelData.cover || ""
                                Layout.alignment: Qt.AlignVCenter
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignVCenter
                                spacing: 3

                                Text {
                                    text: localPlRow.modelData.name || ""
                                    color: backend.playingPlaylistId === localPlRow.modelData.id ? MobileTheme.accent : MobileTheme.text
                                    font.pixelSize: 15
                                    font.weight: Font.Medium
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 5

                                    Icon {
                                        iconName: "download-circle"
                                        size: 14
                                        color: MobileTheme.accent
                                        Layout.alignment: Qt.AlignVCenter
                                    }

                                    Text {
                                        readonly property int rc: localPlRow.modelData.readyCount || 0
                                        readonly property int tc: localPlRow.modelData.trackCount || 0
                                        readonly property string ds: localPlRow.modelData.diskSizeText || ""
                                        text: rc + " / " + tc + " hors ligne" + (ds !== "" ? " · " + ds : "")
                                        color: MobileTheme.textSecondary
                                        font.pixelSize: 13
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Text {
                visible: root.activeFilter === "local" && root.localPlaylists.length === 0
                text: "Aucun morceau téléchargé hors ligne pour le moment."
                color: MobileTheme.textSecondary
                font.pixelSize: 14
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                Layout.topMargin: 24
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
            }

            // ==================== FILTRE : STATS ====================

            // Pilules de période
            RowLayout {
                visible: root.activeFilter === "stats"
                Layout.fillWidth: true
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
                Layout.topMargin: 4
                spacing: 8

                Repeater {
                    model: [[7, "7 j"], [30, "30 j"], [365, "12 m"], [0, "Tout"]]

                    delegate: AbstractButton {
                        id: periodBtn
                        required property var modelData
                        readonly property bool active: root.statsDays === modelData[0]
                        implicitWidth: periodLbl.implicitWidth + 24
                        implicitHeight: MobileTheme.chipHeight
                        padding: 0
                        hoverEnabled: false
                        focusPolicy: Qt.NoFocus
                        onClicked: {
                            root.statsDays = modelData[0]
                            backend.loadStats(root.statsDays)
                        }

                        background: Rectangle {
                            radius: 16
                            color: periodBtn.active
                                   ? (periodBtn.down ? MobileTheme.accentPressed : MobileTheme.accent)
                                   : (periodBtn.down ? MobileTheme.surfacePressed : MobileTheme.pill)
                        }

                        contentItem: Text {
                            id: periodLbl
                            text: periodBtn.modelData[1]
                            color: periodBtn.active ? MobileTheme.accentText : MobileTheme.text
                            font.pixelSize: 13
                            font.weight: periodBtn.active ? Font.DemiBold : Font.Medium
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }

            // Grille 2×2 des chiffres clés
            GridLayout {
                visible: root.activeFilter === "stats"
                Layout.fillWidth: true
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
                columns: 2
                columnSpacing: 10
                rowSpacing: 10

                Repeater {
                    model: [
                        { label: "Temps d'écoute", value: backend.stats.time || "0 min" },
                        { label: "Écoutes", value: root.fmtNum(backend.stats.plays) },
                        { label: "Titres", value: root.fmtNum(backend.stats.tracks) },
                        { label: "Artistes", value: root.fmtNum(backend.stats.artists) }
                    ]

                    delegate: Rectangle {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        implicitHeight: 82
                        radius: 10
                        color: MobileTheme.surfaceElevated

                        ColumnLayout {
                            anchors {
                                left: parent.left
                                right: parent.right
                                verticalCenter: parent.verticalCenter
                                margins: 14
                            }
                            spacing: 4

                            Text {
                                text: modelData.label
                                color: MobileTheme.textSecondary
                                font.pixelSize: 12
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Text {
                                text: modelData.value
                                color: MobileTheme.text
                                font.pixelSize: 22
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }
                    }
                }
            }

            Text {
                visible: root.activeFilter === "stats" && (backend.stats.plays || 0) === 0
                text: "Aucune écoute comptée sur cette période pour le moment."
                color: MobileTheme.textSecondary
                font.pixelSize: 14
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                Layout.topMargin: 16
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
            }

            // Top artistes (barres horizontales #1ED760)
            Text {
                visible: root.activeFilter === "stats" && backend.statsArtists.length > 0
                text: "Top artistes"
                color: MobileTheme.text
                font.pixelSize: 20
                font.weight: Font.Bold
                elide: Text.ElideRight
                Layout.fillWidth: true
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
            }

            Rectangle {
                visible: root.activeFilter === "stats" && backend.statsArtists.length > 0
                Layout.fillWidth: true
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
                implicitHeight: artistsCol.implicitHeight + 28
                radius: 10
                color: MobileTheme.surfaceElevated

                ColumnLayout {
                    id: artistsCol
                    anchors {
                        left: parent.left
                        right: parent.right
                        verticalCenter: parent.verticalCenter
                        margins: 14
                    }
                    spacing: 12

                    Repeater {
                        model: root.activeFilter === "stats" ? backend.statsArtists : []

                        delegate: ColumnLayout {
                            id: artistBarRow
                            required property int index
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 5

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Text {
                                    text: (artistBarRow.index + 1) + "."
                                    color: MobileTheme.textMuted
                                    font.pixelSize: 12
                                    Layout.preferredWidth: 20
                                }

                                Text {
                                    text: artistBarRow.modelData.name || ""
                                    color: MobileTheme.text
                                    font.pixelSize: 14
                                    font.weight: Font.Medium
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Text {
                                    readonly property string pTxt: artistBarRow.modelData.playsText || ""
                                    readonly property string tTxt: artistBarRow.modelData.time || ""
                                    text: pTxt + (tTxt !== "" ? " · " + tTxt : "")
                                    color: MobileTheme.textSecondary
                                    font.pixelSize: 12
                                }
                            }

                            Item {
                                id: barTrack
                                Layout.fillWidth: true
                                implicitHeight: 6

                                Rectangle {
                                    anchors.fill: parent
                                    radius: 3
                                    color: MobileTheme.pill
                                }

                                Rectangle {
                                    height: parent.height
                                    radius: 3
                                    color: MobileTheme.accent
                                    width: Math.max(6, Math.round(barTrack.width * Math.min(1, Math.max(0, artistBarRow.modelData.share || 0))))
                                }
                            }
                        }
                    }
                }
            }

            // Top morceaux (MobileTrackRow)
            Text {
                visible: root.activeFilter === "stats" && backend.statsTracks.count > 0
                text: "Top morceaux"
                color: MobileTheme.text
                font.pixelSize: 20
                font.weight: Font.Bold
                elide: Text.ElideRight
                Layout.fillWidth: true
                Layout.leftMargin: MobileTheme.screenPad
                Layout.rightMargin: MobileTheme.screenPad
            }

            ColumnLayout {
                visible: root.activeFilter === "stats" && backend.statsTracks.count > 0
                Layout.fillWidth: true
                spacing: 0

                Repeater {
                    model: root.activeFilter === "stats" ? backend.statsTracks : null

                    delegate: MobileTrackRow {
                        id: statRow
                        required property int index
                        required property var model

                        Layout.fillWidth: true
                        listName: "stats"
                        rowIndex: index
                        trackId: model ? model.trackId : 0
                        title: model ? model.title : ""
                        artist: model ? model.artist : ""
                        cover: model ? model.cover : ""
                        trackState: model ? model.trackState : ""
                        quality: model ? model.quality : ""
                        inPlaylist: model ? model.inPlaylist : ""
                        extra: model ? model.extra : ""
                        styles: model ? model.styles : []
                        isCurrent: (statRow.trackId || 0) > 0 && statRow.trackId === backend.currentTrackId

                        onOpenMenu: (r) => root.openTrackMenu("stats", r, {
                            trackId: statRow.trackId,
                            title: statRow.title,
                            artist: statRow.artist,
                            cover: statRow.cover,
                            trackState: statRow.trackState,
                            quality: statRow.quality,
                            inPlaylist: statRow.inPlaylist,
                            extra: statRow.extra,
                            styles: statRow.styles
                        })
                    }
                }
            }

            // Marge basse pour mini-lecteur et barre de navigation
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: MobileTheme.bottomInset(backend.hasTrack)
            }
        }
    }
}
