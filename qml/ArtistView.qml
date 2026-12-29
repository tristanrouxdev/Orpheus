import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Page Artiste pour ordinateur : portrait, auditeurs mensuels, top titres, albums et singles/EP.
Item {
    id: root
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

    ScrollView {
        id: scroll
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: scroll.availableWidth
            spacing: 18
            WheelScroll { flickable: scroll.contentItem }

            // En-tête artiste
            RowLayout {
                Layout.fillWidth: true
                spacing: 20

                Rectangle {
                    Layout.preferredWidth: 112
                    Layout.preferredHeight: 112
                    radius: 56
                    color: OTheme.panel2
                    clip: true
                    Icon {
                        anchors.centerIn: parent
                        iconName: "users"
                        size: 36
                        color: OTheme.muted
                        visible: avImg.status !== Image.Ready
                    }
                    Image {
                        id: avImg
                        anchors.fill: parent
                        source: root.artistImage
                        sourceSize: Qt.size(224, 224)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        cache: true
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Text {
                        text: "Artiste"
                        color: OTheme.muted
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }
                    Text {
                        text: root.artistName !== "" ? root.artistName : "Artiste"
                        color: OTheme.text
                        font.pixelSize: 32
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Text {
                        visible: text !== ""
                        text: root.formatListeners(root.listeners)
                        color: OTheme.muted
                        font.pixelSize: 13
                    }
                    RowLayout {
                        Layout.topMargin: 6
                        spacing: 10
                        PillButton {
                            text: "Lire"
                            iconName: "play"
                            primary: true
                            enabled: !backend.artistLoading && backend.artistTopTracks.count > 0
                            onClicked: backend.playArtistTop(false, 0)
                        }
                        PillButton {
                            text: "Aléatoire"
                            iconName: "shuffle"
                            enabled: !backend.artistLoading && backend.artistTopTracks.count > 0
                            onClicked: backend.playArtistTop(true, 0)
                        }
                    }
                }
            }

            RowLayout {
                visible: backend.artistLoading
                spacing: 10
                Spinner {}
                Text { text: "Chargement de l'artiste…"; color: OTheme.muted; font.pixelSize: 14 }
            }

            Text {
                visible: !backend.artistLoading && backend.artistError !== ""
                text: backend.artistError
                color: OTheme.err
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            // Top titres
            ColumnLayout {
                visible: !backend.artistLoading && backend.artistTopTracks.count > 0
                Layout.fillWidth: true
                spacing: 8
                Text {
                    text: "Populaires"
                    color: OTheme.text
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                }
                TrackList {
                    Layout.fillWidth: true
                    fitContent: true
                    listName: "artistTop"
                    model: backend.artistTopTracks
                }
            }

            // Albums
            ColumnLayout {
                visible: !backend.artistLoading && backend.artistAlbums.length > 0
                Layout.fillWidth: true
                spacing: 10
                Text {
                    text: "Albums"
                    color: OTheme.text
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 12
                    Repeater {
                        model: backend.artistAlbums
                        delegate: AbstractButton {
                            required property var modelData
                            width: 158
                            height: 204
                            hoverEnabled: true
                            focusPolicy: Qt.NoFocus
                            onClicked: backend.openSpotifyAlbum(
                                modelData.id, modelData.name, modelData.artist,
                                modelData.cover, modelData.year, modelData.kind)
                            background: Rectangle {
                                radius: 10
                                color: parent.hovered ? OTheme.hover : OTheme.panel2
                                border.color: OTheme.border
                            }
                            contentItem: ColumnLayout {
                                spacing: 6
                                Rectangle {
                                    Layout.preferredWidth: 138
                                    Layout.preferredHeight: 138
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 10
                                    radius: 6
                                    color: OTheme.panel
                                    clip: true
                                    Image {
                                        anchors.fill: parent
                                        source: modelData.cover || ""
                                        sourceSize: Qt.size(280, 280)
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                        cache: true
                                    }
                                }
                                Text {
                                    text: modelData.name || ""
                                    color: OTheme.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                    Layout.leftMargin: 10
                                    Layout.rightMargin: 10
                                }
                                Text {
                                    text: [modelData.year || "", modelData.kind || ""].filter(x => x !== "").join(" · ")
                                    color: OTheme.muted
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                    Layout.leftMargin: 10
                                    Layout.rightMargin: 10
                                    Layout.bottomMargin: 8
                                }
                            }
                        }
                    }
                }
            }

            // Singles et EP
            ColumnLayout {
                visible: !backend.artistLoading && backend.artistSingles.length > 0
                Layout.fillWidth: true
                spacing: 10
                Text {
                    text: "Singles et EP"
                    color: OTheme.text
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 12
                    Repeater {
                        model: backend.artistSingles
                        delegate: AbstractButton {
                            required property var modelData
                            width: 158
                            height: 204
                            hoverEnabled: true
                            focusPolicy: Qt.NoFocus
                            onClicked: backend.openSpotifyAlbum(
                                modelData.id, modelData.name, modelData.artist,
                                modelData.cover, modelData.year, modelData.kind)
                            background: Rectangle {
                                radius: 10
                                color: parent.hovered ? OTheme.hover : OTheme.panel2
                                border.color: OTheme.border
                            }
                            contentItem: ColumnLayout {
                                spacing: 6
                                Rectangle {
                                    Layout.preferredWidth: 138
                                    Layout.preferredHeight: 138
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 10
                                    radius: 6
                                    color: OTheme.panel
                                    clip: true
                                    Image {
                                        anchors.fill: parent
                                        source: modelData.cover || ""
                                        sourceSize: Qt.size(280, 280)
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                        cache: true
                                    }
                                }
                                Text {
                                    text: modelData.name || ""
                                    color: OTheme.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                    Layout.leftMargin: 10
                                    Layout.rightMargin: 10
                                }
                                Text {
                                    text: [modelData.year || "", modelData.kind || ""].filter(x => x !== "").join(" · ")
                                    color: OTheme.muted
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                    Layout.leftMargin: 10
                                    Layout.rightMargin: 10
                                    Layout.bottomMargin: 8
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
