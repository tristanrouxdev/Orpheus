import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Page Artiste plein écran mobile : portrait, auditeurs mensuels, top titres, albums et singles/EP.
Item {
    id: root
    signal back()
    signal openTrackMenu(string listName, int row, var info)

    readonly property var artist: backend.currentArtist
    readonly property string artistName: artist.name || ""
    readonly property string artistImage: artist.image || ""
    readonly property real listeners: Number(artist.monthlyListeners || 0)

    function formatListeners(n) {
        if (n <= 0)
            return ""
        if (n >= 1000000)
            return (n / 1000000).toFixed(1).replace(".", ",") + " M auditeurs mensuels"
        if (n >= 1000)
            return Math.round(n / 1000) + " k auditeurs mensuels"
        return Math.round(n) + " auditeurs mensuels"
    }

    Rectangle {
        anchors.fill: parent
        color: MobileTheme.bg
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Barre retour en haut
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 52 + backend.safeTop
            color: MobileTheme.bg

            RowLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.leftMargin: 6
                anchors.rightMargin: 12
                height: 52
                spacing: 6

                AbstractButton {
                    Layout.preferredWidth: 42
                    Layout.preferredHeight: 42
                    focusPolicy: Qt.NoFocus
                    onClicked: root.back()
                    background: Rectangle {
                        radius: 21
                        color: parent.down ? "#22FFFFFF" : "transparent"
                    }
                    contentItem: Item {
                        Icon {
                            anchors.centerIn: parent
                            iconName: "back"
                            size: 22
                            color: MobileTheme.text
                        }
                    }
                }

                Text {
                    text: root.artistName !== "" ? root.artistName : "Artiste"
                    color: MobileTheme.text
                    font.pixelSize: 17
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }

        Flickable {
            id: flick
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: width
            contentHeight: contentCol.implicitHeight

            ColumnLayout {
                id: contentCol
                width: flick.width
                spacing: 16

                // En-tête artiste
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.topMargin: 8
                    spacing: 14

                    Item {
                        Layout.preferredWidth: 88
                        Layout.preferredHeight: 88
                        clip: true

                        Rectangle {
                            anchors.fill: parent
                            color: MobileTheme.surface
                            Icon {
                                anchors.centerIn: parent
                                iconName: "users"
                                size: 30
                                color: MobileTheme.textSecondary
                                visible: avImg.status !== Image.Ready
                            }
                            Image {
                                id: avImg
                                anchors.fill: parent
                                source: root.artistImage
                                sourceSize: Qt.size(180, 180)
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: true
                            }
                        }
                        Rectangle {
                            anchors.centerIn: parent
                            width: parent.width + 88
                            height: parent.height + 88
                            radius: width / 2
                            color: "transparent"
                            border.width: 44
                            border.color: MobileTheme.bg
                        }
                        Rectangle {
                            anchors.fill: parent
                            radius: width / 2
                            color: "transparent"
                            border.width: 1
                            border.color: "#1FFFFFFF"
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 4

                        Text {
                            text: root.artistName
                            color: MobileTheme.text
                            font.pixelSize: 24
                            font.weight: Font.Bold
                            wrapMode: Text.WordWrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Text {
                            visible: text !== ""
                            text: root.formatListeners(root.listeners)
                            color: MobileTheme.textSecondary
                            font.pixelSize: 13
                            Layout.fillWidth: true
                        }
                    }
                }

                // Boutons Lire / Aléatoire
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    spacing: 10

                    AbstractButton {
                        Layout.preferredHeight: 42
                        implicitWidth: playRow.implicitWidth + 34
                        enabled: !backend.artistLoading && backend.artistTopTracks.count > 0
                        opacity: enabled ? 1.0 : 0.45
                        focusPolicy: Qt.NoFocus
                        onClicked: backend.playArtistTop(false, 0)
                        background: Rectangle {
                            radius: 21
                            color: parent.down ? MobileTheme.accentPressed : MobileTheme.accent
                        }
                        contentItem: Item {
                            RowLayout {
                                id: playRow
                                anchors.centerIn: parent
                                spacing: 7
                                Icon { iconName: "play"; size: 16; color: MobileTheme.accentText }
                                Text { text: "Lire"; color: MobileTheme.accentText; font.pixelSize: 14; font.weight: Font.Bold }
                            }
                        }
                    }

                    AbstractButton {
                        Layout.preferredHeight: 42
                        implicitWidth: shufRow.implicitWidth + 28
                        enabled: !backend.artistLoading && backend.artistTopTracks.count > 0
                        opacity: enabled ? 1.0 : 0.45
                        focusPolicy: Qt.NoFocus
                        onClicked: backend.playArtistTop(true, 0)
                        background: Rectangle {
                            radius: 21
                            color: parent.down ? MobileTheme.surfacePressed : MobileTheme.pill
                        }
                        contentItem: Item {
                            RowLayout {
                                id: shufRow
                                anchors.centerIn: parent
                                spacing: 6
                                Icon { iconName: "shuffle"; size: 16; color: MobileTheme.text }
                                Text { text: "Aléatoire"; color: MobileTheme.text; font.pixelSize: 13; font.weight: Font.Medium }
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }
                }

                // Chargement / Erreur
                RowLayout {
                    visible: backend.artistLoading
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 24
                    Layout.bottomMargin: 24
                    spacing: 10
                    Spinner { size: 20; color: MobileTheme.accent }
                    Text { text: "Chargement de l'artiste…"; color: MobileTheme.textSecondary; font.pixelSize: 14 }
                }

                Text {
                    visible: !backend.artistLoading && backend.artistError !== ""
                    text: backend.artistError
                    color: MobileTheme.err
                    font.pixelSize: 14
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                }

                // Top titres
                ColumnLayout {
                    visible: !backend.artistLoading && backend.artistTopTracks.count > 0
                    Layout.fillWidth: true
                    spacing: 0

                    Text {
                        text: "Populaires"
                        color: MobileTheme.text
                        font.pixelSize: 18
                        font.weight: Font.Bold
                        Layout.fillWidth: true
                        Layout.leftMargin: 16
                        Layout.rightMargin: 16
                        Layout.bottomMargin: 6
                    }

                    Repeater {
                        model: backend.artistTopTracks
                        delegate: MobileTrackRow {
                            id: topRow
                            Layout.fillWidth: true
                            listName: "artistTop"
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
                            isCurrent: topRow.trackId > 0 && topRow.trackId === backend.currentTrackId
                            onOpenMenu: (r) => root.openTrackMenu("artistTop", r, {
                                trackId: topRow.trackId,
                                title: topRow.title,
                                artist: topRow.artist,
                                cover: topRow.cover,
                                trackState: topRow.trackState,
                                styles: topRow.styles
                            })
                        }
                    }
                }

                // Albums
                ColumnLayout {
                    visible: !backend.artistLoading && backend.artistAlbums.length > 0
                    Layout.fillWidth: true
                    spacing: 4

                    Text {
                        text: "Albums"
                        color: MobileTheme.text
                        font.pixelSize: 18
                        font.weight: Font.Bold
                        Layout.fillWidth: true
                        Layout.leftMargin: 16
                        Layout.rightMargin: 16
                        Layout.bottomMargin: 4
                    }

                    Repeater {
                        model: backend.artistAlbums
                        delegate: ItemDelegate {
                            required property var modelData
                            Layout.fillWidth: true
                            height: 68
                            leftPadding: 16
                            rightPadding: 16
                            focusPolicy: Qt.NoFocus
                            onClicked: backend.openSpotifyAlbum(
                                modelData.id, modelData.name, modelData.artist,
                                modelData.cover, modelData.year, modelData.kind)
                            background: Rectangle {
                                color: parent.down ? "#22FFFFFF" : "transparent"
                            }
                            contentItem: RowLayout {
                                spacing: 12
                                MobileCoverArt {
                                    size: 54
                                    radius: 6
                                    cover: modelData.cover || ""
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text {
                                        text: modelData.name || ""
                                        color: MobileTheme.text
                                        font.pixelSize: 15
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Text {
                                        readonly property string meta: {
                                            let parts = []
                                            if (modelData.year) parts.push(modelData.year)
                                            if (modelData.kind) parts.push(modelData.kind)
                                            if ((modelData.trackCount || 0) > 0) parts.push(modelData.trackCount + " titres")
                                            return parts.join(" • ")
                                        }
                                        text: meta
                                        color: MobileTheme.textSecondary
                                        font.pixelSize: 13
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }
                                Icon {
                                    iconName: "plus-circle"
                                    size: 18
                                    color: MobileTheme.textSecondary
                                }
                            }
                        }
                    }
                }

                // Singles et EP
                ColumnLayout {
                    visible: !backend.artistLoading && backend.artistSingles.length > 0
                    Layout.fillWidth: true
                    spacing: 4

                    Text {
                        text: "Singles et EP"
                        color: MobileTheme.text
                        font.pixelSize: 18
                        font.weight: Font.Bold
                        Layout.fillWidth: true
                        Layout.leftMargin: 16
                        Layout.rightMargin: 16
                        Layout.bottomMargin: 4
                    }

                    Repeater {
                        model: backend.artistSingles
                        delegate: ItemDelegate {
                            required property var modelData
                            Layout.fillWidth: true
                            height: 68
                            leftPadding: 16
                            rightPadding: 16
                            focusPolicy: Qt.NoFocus
                            onClicked: backend.openSpotifyAlbum(
                                modelData.id, modelData.name, modelData.artist,
                                modelData.cover, modelData.year, modelData.kind)
                            background: Rectangle {
                                color: parent.down ? "#22FFFFFF" : "transparent"
                            }
                            contentItem: RowLayout {
                                spacing: 12
                                MobileCoverArt {
                                    size: 54
                                    radius: 6
                                    cover: modelData.cover || ""
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text {
                                        text: modelData.name || ""
                                        color: MobileTheme.text
                                        font.pixelSize: 15
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Text {
                                        readonly property string meta: {
                                            let parts = []
                                            if (modelData.year) parts.push(modelData.year)
                                            if (modelData.kind) parts.push(modelData.kind)
                                            if ((modelData.trackCount || 0) > 0) parts.push(modelData.trackCount + " titres")
                                            return parts.join(" • ")
                                        }
                                        text: meta
                                        color: MobileTheme.textSecondary
                                        font.pixelSize: 13
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }
                                Icon {
                                    iconName: "plus-circle"
                                    size: 18
                                    color: MobileTheme.textSecondary
                                }
                            }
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
