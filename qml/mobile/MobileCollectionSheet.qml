import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Feuille de détail pour un mix, une radio, un album ou un artiste de l'accueil découverte.
MobileBottomSheet {
    id: root
    showHandle: true
    bottomOffset: MobileTheme.bottomInset(backend.hasTrack, backend.safeBottom)
    sideMargin: 0
    cardRadius: 22
    fillBottom: true

    signal openTrackMenu(string listName, int row, var info)

    readonly property var item: backend.currentCollection
    readonly property string kind: item.collectionKind || ""
    readonly property bool isArtist: kind === "artist"
    readonly property string heading: item.title || item.name || ""
    readonly property string subheading: {
        if (isArtist) {
            const tc = item.trackCount || 0
            return tc > 0 ? ("Artiste · " + tc + (tc > 1 ? " titres locaux" : " titre local")) : "Artiste"
        }
        if (item.subtitle)
            return item.subtitle
        const parts = []
        if (item.kind) parts.push(item.kind)
        if (item.artist) parts.push(item.artist)
        if (item.year) parts.push(item.year)
        return parts.join(" · ")
    }

    // En-tête de la collection
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 18
        Layout.rightMargin: 18
        Layout.topMargin: 4
        Layout.bottomMargin: 8
        spacing: 14

        Item {
            Layout.preferredWidth: 72
            Layout.preferredHeight: 72
            Layout.alignment: Qt.AlignVCenter
            clip: true

            MobileCoverArt {
                visible: !root.isArtist
                size: 72
                radius: 8
                covers: root.item.covers || []
                cover: root.item.cover || ""
            }

            // Portrait circulaire sans shader (masque par bordure épaisse de la couleur de fond).
            Item {
                visible: root.isArtist
                anchors.fill: parent
                clip: true
                Rectangle {
                    anchors.fill: parent
                    color: MobileTheme.surface
                    Icon {
                        anchors.centerIn: parent
                        iconName: "music"
                        size: 26
                        color: MobileTheme.textSecondary
                        visible: artImg.status !== Image.Ready
                    }
                    Image {
                        id: artImg
                        anchors.fill: parent
                        source: root.isArtist ? (root.item.cover || "") : ""
                        sourceSize: Qt.size(160, 160)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        cache: true
                    }
                }
                Rectangle {
                    anchors.centerIn: parent
                    width: parent.width + 64
                    height: parent.height + 64
                    radius: width / 2
                    color: "transparent"
                    border.width: 32
                    border.color: MobileTheme.sheetBg
                }
                Rectangle {
                    anchors.fill: parent
                    radius: width / 2
                    color: "transparent"
                    border.width: 1
                    border.color: "#1FFFFFFF"
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: 4

            Text {
                text: root.heading
                color: MobileTheme.text
                font.pixelSize: 19
                font.weight: Font.Bold
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            Text {
                visible: root.subheading !== "" && !(root.item.artist && !root.isArtist)
                text: root.subheading
                color: MobileTheme.textSecondary
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            RowLayout {
                visible: !!(root.item.artist && !root.isArtist)
                Layout.fillWidth: true
                spacing: 4
                AbstractButton {
                    padding: 0
                    focusPolicy: Qt.NoFocus
                    onClicked: {
                        const aid = root.item.artistId || ""
                        const aname = root.item.artist || ""
                        root.close()
                        backend.openArtist(aid, aname, "")
                    }
                    background: Item {}
                    contentItem: Text {
                        text: root.item.artist || ""
                        color: MobileTheme.accent
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                }
                Text {
                    visible: !!(root.item.year || root.item.kind)
                    text: [root.item.kind || "", root.item.year || ""].filter(x => x !== "").map(x => "· " + x).join(" ")
                    color: MobileTheme.textSecondary
                    font.pixelSize: 13
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }

        AbstractButton {
            Layout.preferredWidth: 36
            Layout.preferredHeight: 36
            Layout.alignment: Qt.AlignTop
            focusPolicy: Qt.NoFocus
            onClicked: root.close()
            background: Rectangle { radius: 18; color: parent.down ? "#22FFFFFF" : "transparent" }
            contentItem: Item {
                Icon { anchors.centerIn: parent; iconName: "close"; size: 18; color: MobileTheme.textSecondary }
            }
        }
    }

    // Boutons d'action
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 18
        Layout.rightMargin: 18
        Layout.bottomMargin: 10
        spacing: 10

        AbstractButton {
            Layout.preferredHeight: 40
            implicitWidth: playLblRow.implicitWidth + 32
            padding: 0
            enabled: !backend.collectionLoading && backend.collectionTracks.count > 0
            opacity: enabled ? 1.0 : 0.45
            focusPolicy: Qt.NoFocus
            onClicked: { backend.playCollection(false, 0); root.close() }
            background: Rectangle {
                radius: 20
                color: parent.down ? MobileTheme.accentPressed : MobileTheme.accent
            }
            contentItem: Item {
                RowLayout {
                    id: playLblRow
                    anchors.centerIn: parent
                    spacing: 6
                    Icon { iconName: "play"; size: 16; color: MobileTheme.accentText }
                    Text { text: "Lire"; color: MobileTheme.accentText; font.pixelSize: 14; font.weight: Font.Bold }
                }
            }
        }

        AbstractButton {
            Layout.preferredWidth: 40
            Layout.preferredHeight: 40
            enabled: !backend.collectionLoading && backend.collectionTracks.count > 0
            opacity: enabled ? 1.0 : 0.45
            focusPolicy: Qt.NoFocus
            onClicked: { backend.playCollection(true, 0); root.close() }
            background: Rectangle { radius: 20; color: parent.down ? MobileTheme.surfacePressed : MobileTheme.pill }
            contentItem: Item {
                Icon { anchors.centerIn: parent; iconName: "shuffle"; size: 18; color: MobileTheme.text }
            }
        }

        AbstractButton {
            Layout.preferredHeight: 40
            implicitWidth: saveRow.implicitWidth + 22
            padding: 0
            enabled: !backend.collectionLoading && backend.collectionTracks.count > 0
            opacity: enabled ? 1.0 : 0.45
            focusPolicy: Qt.NoFocus
            onClicked: { backend.saveCollectionAsPlaylist(false); root.close() }
            background: Rectangle { radius: 20; color: parent.down ? MobileTheme.surfacePressed : MobileTheme.pill }
            contentItem: Item {
                RowLayout {
                    id: saveRow
                    anchors.centerIn: parent
                    spacing: 6
                    Icon { iconName: "plus"; size: 15; color: MobileTheme.text }
                    Text { text: "Enregistrer"; color: MobileTheme.text; font.pixelSize: 13; font.weight: Font.Medium }
                }
            }
        }

        AbstractButton {
            Layout.preferredHeight: 40
            implicitWidth: dlRow.implicitWidth + 22
            padding: 0
            enabled: !backend.collectionLoading && backend.collectionTracks.count > 0
            opacity: enabled ? 1.0 : 0.45
            focusPolicy: Qt.NoFocus
            onClicked: { backend.saveCollectionAsPlaylist(true); root.close() }
            background: Rectangle { radius: 20; color: parent.down ? MobileTheme.surfacePressed : MobileTheme.pill }
            contentItem: Item {
                RowLayout {
                    id: dlRow
                    anchors.centerIn: parent
                    spacing: 6
                    Icon { iconName: "download-circle"; size: 15; color: MobileTheme.accent }
                    Text { text: "Télécharger"; color: MobileTheme.text; font.pixelSize: 13; font.weight: Font.Medium }
                }
            }
        }

        Item { Layout.fillWidth: true }
    }

    // Chargement
    RowLayout {
        visible: backend.collectionLoading
        Layout.alignment: Qt.AlignHCenter
        Layout.topMargin: 24
        Layout.bottomMargin: 24
        spacing: 10
        Spinner { visible: true }
        Text { text: "Chargement des morceaux…"; color: MobileTheme.textSecondary; font.pixelSize: 14 }
    }

    // Liste des morceaux (max ~52% de la hauteur pour défilement fluide)
    ListView {
        visible: !backend.collectionLoading && backend.collectionTracks.count > 0
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(420, Math.max(180, backend.collectionTracks.count * 60))
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: backend.collectionTracks

        delegate: MobileTrackRow {
            id: colRow
            required property int index
            required property var model
            width: ListView.view ? ListView.view.width : 0
            listName: "collection"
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
            isCurrent: (colRow.trackId || 0) > 0 && colRow.trackId === backend.currentTrackId

            onOpenMenu: (r) => root.openTrackMenu("collection", r, {
                trackId: colRow.trackId,
                ytId: model ? (model.ytId || "") : "",
                title: colRow.title,
                artist: colRow.artist,
                cover: colRow.cover,
                trackState: colRow.trackState,
                styles: colRow.styles
            })
        }
    }

    Text {
        visible: !backend.collectionLoading && backend.collectionTracks.count === 0
        text: "Aucun morceau disponible pour cette sélection."
        color: MobileTheme.textSecondary
        font.pixelSize: 14
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
        Layout.margins: 24
    }
}
