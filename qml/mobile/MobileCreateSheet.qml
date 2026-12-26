import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Feuille « + Créer » calquée sur la capture Spotify mobile (flottante juste au-dessus de la barre bas).
MobileBottomSheet {
    id: root
    showHandle: false
    bottomOffset: MobileTheme.navBarHeight + 10
    sideMargin: 10
    cardRadius: 22
    fillBottom: false

    signal createPlaylist()
    signal openCollabCreate()
    signal openView(string view)

    component CreateOption: ItemDelegate {
        id: opt
        property string iconName: ""
        property string heading: ""
        property string description: ""
        property string badge: ""
        Layout.fillWidth: true
        implicitHeight: Math.max(66, optRow.implicitHeight + 18)
        leftPadding: 18
        rightPadding: 18
        focusPolicy: Qt.NoFocus
        background: Rectangle { color: opt.down ? "#22FFFFFF" : "transparent" }
        contentItem: RowLayout {
            id: optRow
            spacing: 16
            Rectangle {
                Layout.preferredWidth: 48
                Layout.preferredHeight: 48
                radius: 24
                color: MobileTheme.sheetIconBg
                Icon {
                    anchors.centerIn: parent
                    iconName: opt.iconName
                    size: 22
                    color: MobileTheme.text
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Text {
                        text: opt.heading
                        color: MobileTheme.text
                        font.pixelSize: 16
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                    }
                    Rectangle {
                        visible: opt.badge !== ""
                        color: MobileTheme.accent
                        radius: 8
                        implicitWidth: badgeText.implicitWidth + 12
                        implicitHeight: 18
                        Text {
                            id: badgeText
                            anchors.centerIn: parent
                            text: opt.badge
                            color: MobileTheme.accentText
                            font.pixelSize: 10
                            font.weight: Font.Bold
                        }
                    }
                }
                Text {
                    text: opt.description
                    color: MobileTheme.textSecondary
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }
    }

    CreateOption {
        iconName: "music"
        heading: "Playlist"
        description: "Créez une playlist personnalisée"
        onClicked: { root.close(); root.createPlaylist() }
    }
    CreateOption {
        iconName: "users"
        heading: "Playlist collaborative"
        description: "Créez une playlist avec vos proches."
        onClicked: { root.close(); root.openCollabCreate() }
    }
    CreateOption {
        iconName: "jam"
        heading: "Jam"
        badge: backend.jam.active ? "En cours" : ""
        description: backend.jam.active
                     ? (backend.jam.name + " · " + backend.jam.members.length + " participant(s)")
                     : "Écoutez à l'unisson sur le réseau local"
        onClicked: { root.close(); root.openView("jam") }
    }
    CreateOption {
        iconName: "download"
        heading: "Importer dans la Bibliothèque"
        description: "Importez depuis Spotify ou YouTube"
        onClicked: { root.close(); root.openView("import") }
    }
    CreateOption {
        iconName: "queue"
        heading: "File d'attente"
        description: backend.queueModel.count > 0
                     ? (backend.queueModel.count + " morceau(x) en attente")
                     : "Consultez et réorganisez la lecture"
        onClicked: { root.close(); root.openView("queue") }
    }
    CreateOption {
        iconName: "stats"
        heading: "Statistiques"
        description: "Votre temps d'écoute et vos tops"
        onClicked: { root.close(); root.openView("stats") }
    }
}
