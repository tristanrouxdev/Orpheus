import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Recherche mobile style Spotify : barre blanche fixe en haut, ambiance & résultats défilants.
Item {
    id: root

    signal openProfile()
    signal openPlaylist(var id)
    signal openView(string view)
    signal openTrackMenu(string listName, int row, var info)

    property string source: backend.searchSource !== "" ? backend.searchSource : "youtube"

    readonly property bool isIdle: !backend.searching
                                   && backend.searchResults.count === 0
                                   && backend.localResults.count === 0
                                   && backend.searchError === ""

    readonly property var categoryTiles: {
        const palette = ["#E8115B", "#006450", "#1E3264", "#8D67AB", "#DC148C", "#B02897", "#E13300", "#477D95"]
        const fallback = ["Pop", "Rap", "Électro", "Rock", "Lo-Fi", "Anime & OST"]
        const styles = (backend.allStyles && backend.allStyles.length > 0) ? backend.allStyles : fallback
        const count = Math.min(styles.length, 6)
        let items = []
        for (let i = 0; i < count; ++i) {
            items.push({
                label: styles[i],
                icon: "music",
                action: "style",
                color: palette[i % palette.length]
            })
        }
        items.push({
            label: "Importer Spotify",
            icon: "spotify",
            action: "import",
            color: palette[items.length % palette.length]
        })
        items.push({
            label: "Cache local",
            icon: "disk",
            action: "cache",
            color: palette[items.length % palette.length]
        })
        return items
    }

    Connections {
        target: backend
        function onSearchSourceChanged() {
            if (backend.searchSource !== "")
                root.source = backend.searchSource
        }
    }

    function focusSearch() {
        field.forceActiveFocus()
        field.selectAll()
    }

    function run() {
        if (field.text.trim() === "")
            return
        field.focus = false
        backend.search(field.text, root.source)
    }

    function selectSource(nextSource) {
        root.source = nextSource
        if (field.text.trim() !== "")
            root.run()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // En-tête fixe
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: headerCol.implicitHeight + 32 + backend.safeTop
            color: MobileTheme.bg

            ColumnLayout {
                id: headerCol
                anchors {
                    left: parent.left
                    right: parent.right
                    top: parent.top
                    leftMargin: 16
                    rightMargin: 16
                    topMargin: 16 + backend.safeTop
                    bottomMargin: 16
                }
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: -6
                    spacing: 6

                    AbstractButton {
                        id: avatarBtn
                        Layout.preferredWidth: 44
                        Layout.preferredHeight: 44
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
                                clip: true
                                Image {
                                    anchors.centerIn: parent
                                    width: 22
                                    height: 22
                                    source: OTheme.icon("orpheus")
                                    sourceSize: Qt.size(48, 48)
                                    fillMode: Image.PreserveAspectFit
                                }
                            }
                        }
                    }

                    Text {
                        text: "Rechercher"
                        color: MobileTheme.text
                        font.pixelSize: 24
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }

                // Barre de recherche blanche Spotify
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 46
                    radius: 6
                    color: "#FFFFFF"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 6
                        spacing: 10

                        Icon {
                            iconName: "search"
                            size: 20
                            color: "#121212"
                            Layout.alignment: Qt.AlignVCenter
                        }

                        TextField {
                            id: field
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            color: "#121212"
                            placeholderText: "Que souhaitez-vous écouter ?"
                            placeholderTextColor: "#535353"
                            font.pixelSize: 15
                            font.weight: Font.Medium
                            leftPadding: 0
                            rightPadding: 0
                            topPadding: 0
                            bottomPadding: 0
                            verticalAlignment: TextInput.AlignVCenter
                            selectByMouse: true
                            background: Item {}
                            onAccepted: root.run()
                        }

                        AbstractButton {
                            id: clearBtn
                            visible: field.text !== ""
                            Layout.preferredWidth: 34
                            Layout.preferredHeight: 34
                            Layout.alignment: Qt.AlignVCenter
                            padding: 0
                            focusPolicy: Qt.NoFocus
                            onClicked: {
                                field.clear()
                                field.focus = false
                            }
                            background: Rectangle {
                                radius: 17
                                color: clearBtn.down ? "#1A000000" : "transparent"
                            }
                            contentItem: Item {
                                Icon {
                                    anchors.centerIn: parent
                                    iconName: "close"
                                    size: 18
                                    color: "#121212"
                                }
                            }
                        }
                    }
                }

                // Pilules segmentées YouTube / Spotify
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Repeater {
                        model: [
                            { id: "youtube", label: "YouTube", icon: "youtube" },
                            { id: "spotify", label: "Spotify", icon: "spotify" }
                        ]
                        delegate: AbstractButton {
                            id: segPill
                            required property var modelData
                            readonly property bool active: root.source === modelData.id

                            implicitWidth: pillRow.implicitWidth + 24
                            implicitHeight: 30
                            padding: 0
                            focusPolicy: Qt.NoFocus
                            onClicked: root.selectSource(segPill.modelData.id)

                            background: Rectangle {
                                radius: 15
                                color: segPill.active
                                       ? MobileTheme.accent
                                       : (segPill.down ? MobileTheme.surfacePressed : MobileTheme.pill)
                            }

                            contentItem: Item {
                                RowLayout {
                                    id: pillRow
                                    anchors.centerIn: parent
                                    spacing: 6

                                    Icon {
                                        iconName: segPill.modelData.icon
                                        size: 14
                                        color: segPill.active ? MobileTheme.accentText : MobileTheme.text
                                        Layout.alignment: Qt.AlignVCenter
                                    }

                                    Text {
                                        text: segPill.modelData.label
                                        color: segPill.active ? MobileTheme.accentText : MobileTheme.text
                                        font.pixelSize: 13
                                        font.weight: segPill.active ? Font.DemiBold : Font.Medium
                                        Layout.alignment: Qt.AlignVCenter
                                    }
                                }
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }
                }
            }
        }

        // Corps défilant
        Flickable {
            id: flick
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: width
            contentHeight: bodyCol.implicitHeight

            ColumnLayout {
                id: bodyCol
                width: flick.width
                spacing: 0

                // État initial : tuiles par ambiance + raccourcis Orpheus
                ColumnLayout {
                    visible: root.isIdle
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.topMargin: 4
                    spacing: 12

                    Text {
                        text: "Parcourir par ambiance"
                        color: MobileTheme.text
                        font.pixelSize: 17
                        font.weight: Font.Bold
                        Layout.fillWidth: true
                    }

                    GridLayout {
                        columns: 2
                        columnSpacing: 10
                        rowSpacing: 10
                        Layout.fillWidth: true

                        Repeater {
                            model: root.categoryTiles
                            delegate: AbstractButton {
                                id: tile
                                required property var modelData

                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                Layout.preferredHeight: 92
                                padding: 0
                                focusPolicy: Qt.NoFocus

                                onClicked: {
                                    if (tile.modelData.action === "import") {
                                        root.openView("import")
                                    } else if (tile.modelData.action === "cache") {
                                        for (let i = 0; i < backend.playlists.length; ++i) {
                                            const p = backend.playlists[i]
                                            if (p.kind === "cache") {
                                                root.openPlaylist(p.id)
                                                return
                                            }
                                        }
                                    } else {
                                        field.text = tile.modelData.label
                                        root.run()
                                    }
                                }

                                background: Rectangle {
                                    radius: 6
                                    color: tile.modelData.color
                                    clip: true
                                    opacity: tile.down ? 0.85 : 1.0

                                    Rectangle {
                                        x: parent.width - 42
                                        y: parent.height - 46
                                        width: 54
                                        height: 54
                                        rotation: 24
                                        radius: 6
                                        color: "#33000000"

                                        Icon {
                                            anchors.centerIn: parent
                                            iconName: tile.modelData.icon
                                            size: 26
                                            color: "#FFFFFF"
                                        }
                                    }
                                }

                                contentItem: Item {
                                    Text {
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.topMargin: 12
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 44
                                        text: tile.modelData.label
                                        color: "#FFFFFF"
                                        font.pixelSize: 15
                                        font.weight: Font.Bold
                                        maximumLineCount: 2
                                        wrapMode: Text.Wrap
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }
                    }
                }

                // État chargement
                RowLayout {
                    visible: backend.searching
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 40
                    Layout.bottomMargin: 24
                    spacing: 10

                    Spinner {
                        size: 20
                        color: MobileTheme.accent
                        Layout.alignment: Qt.AlignVCenter
                    }

                    Text {
                        text: "Recherche…"
                        color: MobileTheme.textSecondary
                        font.pixelSize: 14
                        font.weight: Font.Medium
                        Layout.alignment: Qt.AlignVCenter
                    }
                }

                // État erreur
                Text {
                    visible: !backend.searching && backend.searchError !== ""
                    text: backend.searchError
                    color: MobileTheme.err
                    font.pixelSize: 14
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.topMargin: 16
                }

                // Résultats locaux
                ColumnLayout {
                    visible: !backend.searching && backend.localResults.count > 0
                    Layout.fillWidth: true
                    Layout.topMargin: 8
                    spacing: 0

                    Text {
                        text: "Déjà en local"
                        color: MobileTheme.text
                        font.pixelSize: 17
                        font.weight: Font.Bold
                        Layout.fillWidth: true
                        Layout.leftMargin: 16
                        Layout.rightMargin: 16
                        Layout.bottomMargin: 6
                    }

                    Repeater {
                        model: backend.localResults
                        delegate: MobileTrackRow {
                            id: localRow
                            Layout.fillWidth: true
                            listName: "local"
                            rowIndex: index
                            trackId: model.trackId
                            title: model.title
                            artist: model.artist
                            cover: model.cover
                            trackState: model.trackState
                            quality: model.quality
                            inPlaylist: model.inPlaylist
                            extra: model.extra
                            styles: model.styles
                            isCurrent: localRow.trackId > 0 && localRow.trackId === backend.currentTrackId
                            onOpenMenu: (r) => root.openTrackMenu("local", r, {
                                trackId: localRow.trackId,
                                title: localRow.title,
                                artist: localRow.artist,
                                cover: localRow.cover,
                                trackState: localRow.trackState,
                                styles: localRow.styles
                            })
                        }
                    }
                }

                // Résultats distants
                ColumnLayout {
                    visible: !backend.searching && backend.searchResults.count > 0
                    Layout.fillWidth: true
                    Layout.topMargin: backend.localResults.count > 0 ? 14 : 8
                    spacing: 0

                    Text {
                        text: backend.searchSource === "spotify" ? "Résultats Spotify" : "Résultats YouTube"
                        color: MobileTheme.text
                        font.pixelSize: 17
                        font.weight: Font.Bold
                        Layout.fillWidth: true
                        Layout.leftMargin: 16
                        Layout.rightMargin: 16
                        Layout.bottomMargin: 6
                    }

                    Repeater {
                        model: backend.searchResults
                        delegate: MobileTrackRow {
                            id: searchRow
                            Layout.fillWidth: true
                            listName: "search"
                            rowIndex: index
                            trackId: model.trackId
                            title: model.title
                            artist: model.artist
                            cover: model.cover
                            trackState: model.trackState
                            quality: model.quality
                            inPlaylist: model.inPlaylist
                            extra: model.extra
                            styles: model.styles
                            isCurrent: searchRow.trackId > 0 && searchRow.trackId === backend.currentTrackId
                            onOpenMenu: (r) => root.openTrackMenu("search", r, {
                                trackId: searchRow.trackId,
                                title: searchRow.title,
                                artist: searchRow.artist,
                                cover: searchRow.cover,
                                trackState: searchRow.trackState,
                                styles: searchRow.styles
                            })
                        }
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: MobileTheme.bottomInset(backend.hasTrack, backend.safeBottom)
                }
            }
        }
    }
}
