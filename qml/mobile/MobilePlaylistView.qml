import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Vue Playlist mobile style Spotify : en-tête dégradé, actions, filtres par style/tri et liste virtualisée.
Item {
    id: root

    signal back()
    signal openTrackMenu(string listName, int row, var info)
    signal openPlaylistOptions(var pl)
    signal openCollabManage(var pl)
    signal requestFilterFocus()

    readonly property var p: backend.currentPlaylist
    readonly property bool isCache: (p.kind || "") === "cache"
    readonly property bool isLocal: (p.kind || "") === "local"
    readonly property bool isCollab: (p.kind || "") === "collab"
    readonly property color headerColor: (p && p.accentColor)
        ? p.accentColor
        : (isCache ? MobileTheme.cacheHeaderTop : MobileTheme.defaultAccent)
    readonly property bool canSync: ((p.kind === "youtube" || p.kind === "spotify")
                                    && !(p.sourceRef || "").startsWith("pasted:")) || isCollab
    readonly property bool isPlayingThis: backend.playingPlaylistId === p.id && backend.hasTrack
    readonly property bool filtering: backend.playlistFilter !== ""
    readonly property bool editable: !isCache && !isLocal && !filtering && backend.playlistSort === "order"
                                     && backend.playlistStyleFilter === ""

    readonly property var sortOptions: [
        { key: "order", label: "Ordre d'origine" },
        { key: "added_desc", label: "Ajouts récents" },
        { key: "added_asc", label: "Ajouts anciens" },
        { key: "title_asc", label: "Titre (A → Z)" },
        { key: "title_desc", label: "Titre (Z → A)" },
        { key: "artist_asc", label: "Artiste (A → Z)" },
        { key: "album_asc", label: "Album (A → Z)" },
        { key: "duration_asc", label: "Durée (courte → longue)" },
        { key: "duration_desc", label: "Durée (longue → courte)" },
        { key: "plays_desc", label: "Plus écoutés" },
        { key: "style_asc", label: "Style" }
    ]

    // Réinitialise la recherche uniquement lorsqu'une autre playlist est ouverte.
    property var shownId: 0
    onPChanged: {
        const nextId = (p && p.id) ? p.id : 0
        if (nextId !== shownId) {
            shownId = nextId
            if (trackList.headerItem)
                trackList.headerItem.resetFilter()
        }
    }

    Component.onCompleted: shownId = (p && p.id) ? p.id : 0

    function focusFilter() {
        if (trackList.headerItem)
            trackList.headerItem.focusFilter()
        else
            requestFilterFocus()
    }

    component FilterPill: AbstractButton {
        id: pill
        property string iconName: ""
        property string label: ""
        property bool active: false
        property bool outlinedActive: false
        property bool spinning: false

        implicitWidth: pillRow.implicitWidth + 28
        implicitHeight: 32
        width: implicitWidth
        height: 32
        padding: 0
        focusPolicy: Qt.NoFocus

        background: Rectangle {
            radius: 16
            color: pill.active
                ? (pill.down ? MobileTheme.accentPressed : MobileTheme.accent)
                : (pill.down ? "#3A3A3A" : MobileTheme.pill)
            border.width: pill.outlinedActive && !pill.active ? 1 : 0
            border.color: pill.outlinedActive && !pill.active ? MobileTheme.accent : "transparent"
        }

        contentItem: Item {
            RowLayout {
                id: pillRow
                anchors.centerIn: parent
                spacing: 6
                Icon {
                    id: pillIcon
                    visible: pill.iconName !== ""
                    iconName: pill.iconName
                    size: 14
                    color: pill.active
                        ? MobileTheme.accentText
                        : (pill.outlinedActive ? MobileTheme.accent : MobileTheme.text)
                    Layout.alignment: Qt.AlignVCenter
                    RotationAnimator on rotation {
                        running: pill.spinning
                        from: 0; to: 360; duration: 1000; loops: Animation.Infinite
                    }
                }
                Text {
                    text: pill.label
                    color: pill.active
                        ? MobileTheme.accentText
                        : (pill.outlinedActive ? MobileTheme.accent : MobileTheme.text)
                    font.pixelSize: 13
                    font.weight: pill.active || pill.outlinedActive ? Font.DemiBold : Font.Medium
                    Layout.alignment: Qt.AlignVCenter
                }
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        color: MobileTheme.bg
    }

    ListView {
        id: trackList
        anchors.fill: parent
        clip: true
        reuseItems: true
        cacheBuffer: 600
        boundsBehavior: Flickable.StopAtBounds
        model: backend.playlistTracks

        header: Item {
            id: hdrRoot
            width: trackList.width
            height: hdrCol.implicitHeight + 22

            function focusFilter() {
                trackList.positionViewAtBeginning()
                filterField.forceActiveFocus()
                filterField.selectAll()
            }

            function resetFilter() {
                if (filterField.text !== "")
                    filterField.text = ""
                filterTimer.stop()
            }

            Connections {
                target: root
                function onRequestFilterFocus() { hdrRoot.focusFilter() }
            }

            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0.0; color: root.headerColor }
                    GradientStop { position: 0.62; color: Qt.darker(root.headerColor, 2.0) }
                    GradientStop { position: 1.0; color: MobileTheme.bg }
                }
            }

            ColumnLayout {
                id: hdrCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                anchors.topMargin: 12 + backend.safeTop
                spacing: 12

                // 1. Retour + recherche locale dans la playlist
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    AbstractButton {
                        Layout.preferredWidth: 38
                        Layout.preferredHeight: 38
                        focusPolicy: Qt.NoFocus
                        onClicked: root.back()
                        background: Rectangle {
                            radius: 19
                            color: parent.down ? "#77000000" : "#55000000"
                        }
                        contentItem: Item {
                            Icon {
                                anchors.centerIn: parent
                                iconName: "back"
                                size: 20
                                color: MobileTheme.text
                            }
                        }
                    }

                    TextField {
                        id: filterField
                        Layout.fillWidth: true
                        implicitHeight: 38
                        placeholderText: "Rechercher dans la playlist"
                        placeholderTextColor: "#B3FFFFFF"
                        color: MobileTheme.text
                        font.pixelSize: 14
                        leftPadding: 36
                        rightPadding: clearBtn.visible ? 36 : 12
                        verticalAlignment: TextInput.AlignVCenter
                        selectByMouse: true
                        onTextChanged: filterTimer.restart()
                        onAccepted: {
                            filterTimer.stop()
                            backend.filterPlaylist(text)
                        }
                        Keys.onEscapePressed: {
                            text = ""
                            filterTimer.stop()
                            backend.filterPlaylist("")
                            focus = false
                        }

                        background: Rectangle {
                            radius: 8
                            color: "#28FFFFFF"
                            Icon {
                                iconName: "search"
                                size: 16
                                color: MobileTheme.text
                                anchors.verticalCenter: parent.verticalCenter
                                x: 11
                            }
                        }

                        AbstractButton {
                            id: clearBtn
                            visible: filterField.text !== ""
                            width: 32
                            height: 32
                            anchors.right: parent.right
                            anchors.rightMargin: 3
                            anchors.verticalCenter: parent.verticalCenter
                            focusPolicy: Qt.NoFocus
                            onClicked: {
                                filterField.text = ""
                                filterTimer.stop()
                                backend.filterPlaylist("")
                            }
                            background: Rectangle {
                                radius: 16
                                color: parent.down ? "#22FFFFFF" : "transparent"
                            }
                            contentItem: Item {
                                Icon {
                                    anchors.centerIn: parent
                                    iconName: "close"
                                    size: 14
                                    color: MobileTheme.text
                                }
                            }
                        }

                        Timer {
                            id: filterTimer
                            interval: 150
                            onTriggered: backend.filterPlaylist(filterField.text)
                        }
                    }
                }

                // 2. Pochette centrée
                MobileCoverArt {
                    Layout.alignment: Qt.AlignHCenter
                    size: 148
                    radius: 6
                    kind: root.p.kind || ""
                    covers: root.p.covers || []
                    cover: root.p.cover || ""
                }

                // 3. Titre & métadonnées
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4

                    Text {
                        text: root.p.name || ""
                        color: MobileTheme.text
                        font.pixelSize: 26
                        font.weight: Font.Bold
                        maximumLineCount: 2
                        wrapMode: Text.WordWrap
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    Text {
                        text: (root.p.trackCount || 0) + ((root.p.trackCount || 0) > 1 ? " titres • " : " titre • ")
                              + (root.p.durationText || "0:00") + " • "
                              + (root.p.diskSizeText || "0 octet")
                        color: MobileTheme.textSecondary
                        font.pixelSize: 13
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    RowLayout {
                        visible: root.isCollab
                        Layout.fillWidth: true
                        Layout.topMargin: 2
                        spacing: 6

                        Icon {
                            iconName: "users"
                            size: 14
                            color: MobileTheme.accent
                            Layout.alignment: Qt.AlignVCenter
                        }
                        Text {
                            readonly property var members: root.p.collabMembers || []
                            text: members.length > 0
                                  ? ("Collaborative · " + members.join(", "))
                                  : "Playlist collaborative"
                            color: MobileTheme.accent
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                }

                // 4. Barre d'actions : télécharger, synchro, options | aléatoire + lecture
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    AbstractButton {
                        visible: !root.isLocal
                        readonly property bool allReady: (root.p.trackCount || 0) > 0
                                                         && (root.p.readyCount || 0) >= (root.p.trackCount || 0)
                        Layout.preferredWidth: 40
                        Layout.preferredHeight: 40
                        focusPolicy: Qt.NoFocus
                        onClicked: backend.downloadPlaylist(root.p.id)
                        background: Rectangle {
                            radius: 20
                            color: parent.down ? "#22FFFFFF" : "transparent"
                        }
                        contentItem: Item {
                            Icon {
                                anchors.centerIn: parent
                                iconName: "download-circle"
                                size: 26
                                color: parent.parent.allReady ? MobileTheme.accent : MobileTheme.textSecondary
                            }
                        }
                    }

                    AbstractButton {
                        visible: root.isCollab
                        Layout.preferredWidth: 40
                        Layout.preferredHeight: 40
                        focusPolicy: Qt.NoFocus
                        onClicked: root.openCollabManage(root.p)
                        background: Rectangle {
                            radius: 20
                            color: parent.down ? "#22FFFFFF" : "transparent"
                        }
                        contentItem: Item {
                            Icon {
                                anchors.centerIn: parent
                                iconName: "share"
                                size: 21
                                color: MobileTheme.accent
                            }
                        }
                    }

                    AbstractButton {
                        visible: root.canSync || root.isLocal
                        enabled: !root.isLocal || !backend.localScanning
                        opacity: enabled ? 1.0 : 0.45
                        Layout.preferredWidth: 40
                        Layout.preferredHeight: 40
                        focusPolicy: Qt.NoFocus
                        onClicked: root.isLocal ? backend.scanLocalAudio(true) : backend.syncPlaylist(root.p.id)
                        background: Rectangle {
                            radius: 20
                            color: parent.down ? "#22FFFFFF" : "transparent"
                        }
                        contentItem: Item {
                            Icon {
                                anchors.centerIn: parent
                                iconName: "sync"
                                size: 22
                                color: MobileTheme.textSecondary
                            }
                        }
                    }

                    AbstractButton {
                        Layout.preferredWidth: 40
                        Layout.preferredHeight: 40
                        focusPolicy: Qt.NoFocus
                        onClicked: root.openPlaylistOptions(root.p)
                        background: Rectangle {
                            radius: 20
                            color: parent.down ? "#22FFFFFF" : "transparent"
                        }
                        contentItem: Item {
                            Icon {
                                anchors.centerIn: parent
                                iconName: "more-vert"
                                size: 22
                                color: MobileTheme.textSecondary
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }

                    AbstractButton {
                        Layout.preferredWidth: 40
                        Layout.preferredHeight: 40
                        focusPolicy: Qt.NoFocus
                        onClicked: backend.shufflePlaylist(root.p.id)
                        background: Rectangle {
                            radius: 20
                            color: parent.down ? "#22FFFFFF" : "transparent"
                        }
                        contentItem: Item {
                            Icon {
                                anchors.centerIn: parent
                                iconName: "shuffle"
                                size: 24
                                color: backend.shuffle ? MobileTheme.accent : MobileTheme.textSecondary
                            }
                            Rectangle {
                                visible: backend.shuffle
                                width: 4
                                height: 4
                                radius: 2
                                color: MobileTheme.accent
                                anchors.horizontalCenter: parent.horizontalCenter
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: 2
                            }
                        }
                    }

                    AbstractButton {
                        Layout.preferredWidth: 54
                        Layout.preferredHeight: 54
                        focusPolicy: Qt.NoFocus
                        onClicked: root.isPlayingThis
                                   ? backend.togglePlay()
                                   : backend.playPlaylist(root.p.id, backend.shuffle)
                        background: Rectangle {
                            radius: 27
                            color: parent.down ? MobileTheme.accentPressed : MobileTheme.accent
                        }
                        contentItem: Item {
                            Icon {
                                anchors.centerIn: parent
                                iconName: (root.isPlayingThis && !backend.paused) ? "pause" : "play"
                                size: 24
                                color: MobileTheme.accentText
                            }
                        }
                    }
                }

                // 5. Pilules horizontales : Trier, Tous, styles, Analyser styles, Dossier
                Flickable {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 34
                    contentWidth: pillsRow.implicitWidth
                    contentHeight: 34
                    flickableDirection: Flickable.HorizontalFlick
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds

                    Row {
                        id: pillsRow
                        height: 34
                        spacing: 8

                        FilterPill {
                            iconName: "sort"
                            label: "Trier"
                            outlinedActive: backend.playlistSort !== "order"
                            anchors.verticalCenter: parent.verticalCenter
                            onClicked: sortSheet.show()
                        }

                        FilterPill {
                            label: "Tous"
                            active: backend.playlistStyleFilter === ""
                            anchors.verticalCenter: parent.verticalCenter
                            onClicked: backend.setPlaylistStyleFilter("")
                        }

                        Repeater {
                            model: backend.playlistStyles
                            delegate: FilterPill {
                                required property var modelData
                                label: modelData.name + " (" + modelData.count + ")"
                                active: backend.playlistStyleFilter.toLowerCase() === modelData.name.toLowerCase()
                                anchors.verticalCenter: parent.verticalCenter
                                onClicked: backend.setPlaylistStyleFilter(modelData.name)
                            }
                        }

                        FilterPill {
                            iconName: "sync"
                            spinning: backend.analyzingStyles
                            label: backend.analyzingStyles
                                   ? "Analyse… (" + backend.analyzingStylesRemaining + ")"
                                   : "Analyser styles"
                            anchors.verticalCenter: parent.verticalCenter
                            onClicked: backend.analyzePlaylistStyles(root.p.id)
                        }

                        FilterPill {
                            visible: !root.isCache && !root.isLocal && !OTheme.ios
                            iconName: "disk"
                            label: "Dossier"
                            outlinedActive: !!(root.p && root.p.folder)
                            anchors.verticalCenter: parent.verticalCenter
                            onClicked: folderDialog.open()
                        }
                    }
                }
            }
        }

        delegate: MobileTrackRow {
            required property int index
            required property var model

            width: trackList.width
            listName: "playlist"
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
            isCurrent: (trackId || 0) > 0 && trackId === backend.currentTrackId

            onOpenMenu: (r) => root.openTrackMenu("playlist", r, {
                trackId: trackId,
                ytId: model ? (model.ytId || "") : "",
                title: title,
                artist: artist,
                cover: cover,
                trackState: trackState,
                styles: styles
            })
        }

        footer: Item {
            width: trackList.width
            height: MobileTheme.bottomInset(backend.hasTrack, backend.safeBottom)
        }

        // État vide centré dans l'espace restant sous l'en-tête.
        Item {
            visible: trackList.count === 0
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 24
            anchors.rightMargin: 24
            readonly property real headerBottom: trackList.headerItem
                ? (trackList.headerItem.height - (trackList.contentY - trackList.originY))
                : 0
            y: Math.max(0, headerBottom)
            height: Math.max(80, trackList.height - y - MobileTheme.bottomInset(backend.hasTrack, backend.safeBottom))

            Text {
                anchors.centerIn: parent
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                color: MobileTheme.textSecondary
                font.pixelSize: 14
                text: root.filtering
                    ? "Aucun morceau ne correspond à « " + backend.playlistFilter + " »."
                    : backend.playlistStyleFilter !== ""
                        ? "Aucun morceau avec le style « " + backend.playlistStyleFilter + " »."
                        : root.isCache
                            ? "Les morceaux que vous écoutez apparaîtront ici."
                            : root.isLocal
                                ? "Aucun fichier audio détecté dans Download ou Music."
                                : "Playlist vide — ajoutez des morceaux depuis la recherche."
            }
        }
    }

    FolderDialog {
        id: folderDialog
        title: "Dossier des morceaux"
        currentFolder: backend.folderUrl(root.p.folder || "")
        onAccepted: backend.setPlaylistFolder(root.p.id, selectedFolder.toString())
    }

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
                required property var modelData
                readonly property bool selected: backend.playlistSort === modelData.key
                Layout.fillWidth: true
                implicitHeight: 48
                leftPadding: 20
                rightPadding: 20
                focusPolicy: Qt.NoFocus
                onClicked: {
                    backend.setPlaylistSort(modelData.key)
                    sortSheet.close()
                }
                background: Rectangle { color: parent.down ? "#22FFFFFF" : "transparent" }
                contentItem: RowLayout {
                    spacing: 12
                    Text {
                        text: modelData.label
                        color: selected ? MobileTheme.accent : MobileTheme.text
                        font.pixelSize: 15
                        font.weight: selected ? Font.DemiBold : Font.Normal
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Rectangle {
                        visible: selected
                        Layout.preferredWidth: 10
                        Layout.preferredHeight: 10
                        radius: 5
                        color: MobileTheme.accent
                    }
                }
            }
        }
    }
}
