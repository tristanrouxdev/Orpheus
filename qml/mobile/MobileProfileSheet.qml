import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Feuille Profil / Paramètres ouverte depuis l'avatar en haut à gauche.
MobileBottomSheet {
    id: root
    signal openView(string view)

    component SheetRow: ItemDelegate {
        id: item
        property string iconName: ""
        property string label: ""
        property string subtitle: ""
        property bool dot: false
        property bool highlight: false
        Layout.fillWidth: true
        implicitHeight: 54
        leftPadding: 20
        rightPadding: 20
        focusPolicy: Qt.NoFocus
        background: Rectangle { color: item.down ? "#22FFFFFF" : "transparent" }
        contentItem: RowLayout {
            spacing: 16
            Icon {
                iconName: item.iconName
                size: 20
                color: item.highlight ? MobileTheme.accent : MobileTheme.text
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                Text {
                    text: item.label
                    color: item.highlight ? MobileTheme.accent : MobileTheme.text
                    font.pixelSize: 15
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Text {
                    visible: item.subtitle !== ""
                    text: item.subtitle
                    color: MobileTheme.textSecondary
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
            Rectangle {
                visible: item.dot
                Layout.preferredWidth: 9
                Layout.preferredHeight: 9
                radius: 4.5
                color: MobileTheme.accent
            }
        }
    }

    // En-tête Orpheus
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 20
        Layout.rightMargin: 20
        Layout.topMargin: 4
        Layout.bottomMargin: 8
        spacing: 14
        Image {
            source: OTheme.icon("orpheus")
            sourceSize: Qt.size(88, 88)
            Layout.preferredWidth: 44
            Layout.preferredHeight: 44
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Text {
                text: "Orpheus"
                color: MobileTheme.text
                font.pixelSize: 19
                font.weight: Font.Bold
            }
            Text {
                text: "Cache : " + backend.cacheInfo
                color: MobileTheme.textSecondary
                font.pixelSize: 12
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
        }
        Rectangle {
            color: MobileTheme.pill
            radius: 10
            implicitWidth: verText.implicitWidth + 14
            implicitHeight: 22
            Text {
                id: verText
                anchors.centerIn: parent
                text: "v" + Qt.application.version
                color: MobileTheme.textSecondary
                font.pixelSize: 11
                font.weight: Font.Medium
            }
        }
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.leftMargin: 20
        Layout.rightMargin: 20
        Layout.bottomMargin: 4
        implicitHeight: 1
        color: MobileTheme.divider
    }

    SheetRow {
        iconName: "settings"
        label: "Paramètres"
        subtitle: "Audio, cache, YouTube, Spotify"
        onClicked: { root.close(); root.openView("settings") }
    }
    SheetRow {
        iconName: "download"
        label: "Compte Spotify & Importer"
        subtitle: backend.spotifySession || backend.spotifyConnected
                  ? "Spotify connecté"
                  : "Importer vos playlists Spotify ou YouTube"
        highlight: backend.spotifySession || backend.spotifyConnected
        onClicked: { root.close(); root.openView("import") }
    }
    SheetRow {
        iconName: "jam"
        label: "Jam"
        subtitle: backend.jam.active
                  ? (backend.jam.name + " · " + backend.jam.statusText)
                  : "Écoute synchronisée sur le Wi-Fi"
        highlight: backend.jam.active
        onClicked: { root.close(); root.openView("jam") }
    }
    SheetRow {
        iconName: "stats"
        label: "Statistiques"
        subtitle: (backend.stats.time || "0 min") + " d'écoute"
        onClicked: { root.close(); root.openView("stats") }
    }
    SheetRow {
        iconName: "queue"
        label: "File d'attente"
        subtitle: backend.queueModel.count + " morceau(x)"
        onClicked: { root.close(); root.openView("queue") }
    }
    SheetRow {
        iconName: "update"
        label: "Mises à jour"
        subtitle: backend.updates.updateAvailable
                  ? ("Nouvelle version " + backend.updates.latestVersion + " disponible")
                  : "Vérifier les mises à jour"
        dot: backend.updates.updateAvailable
        onClicked: { root.close(); root.openView("updates") }
    }
}
