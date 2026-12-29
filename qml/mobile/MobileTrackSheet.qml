import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Feuille d'actions tactiles d'un morceau (+ sélecteur de playlist intégré).
MobileBottomSheet {
    id: root
    property string listName: ""
    property int rowIndex: -1
    property bool editable: false
    property var trackInfo: ({})
    property bool playlistPicker: false
    property var marks: ({})

    readonly property var userPlaylists: backend.playlists.filter(p => p.kind !== "cache" && p.kind !== "local")
    readonly property bool inQueue: listName === "queue" || listName === "jam"
    readonly property string trackState: trackInfo.trackState || ""
    readonly property int trackIdNum: Number(trackInfo.trackId || 0)
    readonly property bool isDeviceLocal: (trackInfo.ytId || "").startsWith("local_")

    function openFor(list, row, info, isEditable) {
        listName = list
        rowIndex = row
        trackInfo = info || ({})
        editable = !!isEditable
        playlistPicker = false
        marks = backend.playlistMarks(list, row)
        open = true
    }

    onClosed: playlistPicker = false

    component ActionRow: ItemDelegate {
        id: ar
        property string iconName: ""
        property string label: ""
        property string hint: ""
        property bool danger: false
        property bool accentIcon: false
        Layout.fillWidth: true
        implicitHeight: 50
        leftPadding: 20
        rightPadding: 20
        focusPolicy: Qt.NoFocus
        background: Rectangle { color: ar.down ? "#22FFFFFF" : "transparent" }
        contentItem: RowLayout {
            spacing: 16
            Icon {
                iconName: ar.iconName
                size: 20
                color: ar.danger ? MobileTheme.err : (ar.accentIcon ? MobileTheme.accent : MobileTheme.text)
            }
            Text {
                text: ar.label
                color: ar.danger ? MobileTheme.err : (ar.enabled ? MobileTheme.text : MobileTheme.textMuted)
                font.pixelSize: 15
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Text {
                visible: ar.hint !== ""
                text: ar.hint
                color: MobileTheme.accent
                font.pixelSize: 12
            }
        }
    }

    // En-tête du morceau
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 20
        Layout.rightMargin: 20
        Layout.bottomMargin: 8
        spacing: 12
        IconButton {
            visible: root.playlistPicker
            iconName: "back"
            iconSize: 20
            color: MobileTheme.text
            onClicked: root.playlistPicker = false
        }
        MobileCoverArt {
            size: 48
            radius: 4
            cover: root.trackInfo.cover || ""
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Text {
                text: root.playlistPicker ? "Ajouter à une playlist" : (root.trackInfo.title || "")
                color: MobileTheme.text
                font.pixelSize: 15
                font.weight: Font.Bold
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Text {
                text: root.playlistPicker ? (root.trackInfo.title || "") : (root.trackInfo.artist || "")
                color: MobileTheme.textSecondary
                font.pixelSize: 13
                elide: Text.ElideRight
                Layout.fillWidth: true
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

    // ---- Page 1 : Actions du morceau ----
    ColumnLayout {
        visible: !root.playlistPicker
        Layout.fillWidth: true
        spacing: 0

        ActionRow {
            iconName: "play"
            label: backend.jam.active && !root.inQueue ? "Lire (ajouter au Jam)" : "Lire"
            onClicked: {
                backend.play(root.listName, root.rowIndex)
                root.close()
            }
        }
        ActionRow {
            visible: !root.inQueue && !backend.jam.active
            iconName: "play-next"
            label: "Lire ensuite"
            onClicked: {
                backend.trackAction(root.listName, root.rowIndex, "next")
                root.close()
            }
        }
        ActionRow {
            visible: !root.inQueue
            iconName: backend.jam.active ? "jam" : "queue"
            label: backend.jam.active ? "Ajouter au Jam" : "Ajouter à la file d'attente"
            onClicked: {
                backend.trackAction(root.listName, root.rowIndex, "enqueue")
                root.close()
            }
        }
        ActionRow {
            iconName: "plus-circle"
            label: "Ajouter à une playlist"
            onClicked: root.playlistPicker = true
        }
        ActionRow {
            visible: (root.trackInfo.artist || "") !== ""
            iconName: "users"
            label: "Aller à l'artiste"
            onClicked: {
                const a = root.trackInfo.artist || ""
                root.close()
                backend.openArtist("", a, "")
            }
        }
        ActionRow {
            visible: !root.isDeviceLocal
            iconName: root.trackState === "ready" ? "trash" : "download-circle"
            label: root.trackState === "ready" ? "Supprimer le fichier local" : "Télécharger en local"
            enabled: root.trackState !== "downloading" && root.trackState !== "queued"
            accentIcon: root.trackState !== "ready"
            onClicked: {
                backend.trackAction(root.listName, root.rowIndex, root.trackState === "ready" ? "deleteFile" : "download")
                root.close()
            }
        }
        ActionRow {
            visible: root.trackIdNum > 0
            iconName: "edit"
            label: "Styles / Tags…"
            onClicked: {
                const tid = root.trackIdNum
                const t = root.trackInfo.title || ""
                const a = root.trackInfo.artist || ""
                const st = root.trackInfo.styles || []
                root.close()
                ApplicationWindow.window.askEditStyles(tid, t, a, st)
            }
        }
        ActionRow {
            visible: !root.isDeviceLocal
            iconName: "link"
            label: "Copier le lien YouTube"
            onClicked: {
                backend.trackAction(root.listName, root.rowIndex, "copyLink")
                root.close()
            }
        }
        ActionRow {
            visible: root.editable
            iconName: "arrow-up"
            label: "Monter dans la liste"
            onClicked: {
                backend.trackAction(root.listName, root.rowIndex, "moveUp")
                root.close()
            }
        }
        ActionRow {
            visible: root.editable
            iconName: "arrow-down"
            label: "Descendre dans la liste"
            onClicked: {
                backend.trackAction(root.listName, root.rowIndex, "moveDown")
                root.close()
            }
        }
        ActionRow {
            visible: root.listName === "queue" || root.listName === "playlist" || root.listName === "jam"
            iconName: "close"
            danger: true
            label: ({ "queue": "Retirer de la file", "jam": "Retirer du Jam" })[root.listName] || "Retirer de la playlist"
            onClicked: {
                backend.trackAction(root.listName, root.rowIndex,
                                    ({ "queue": "removeFromQueue", "jam": "removeFromJam" })[root.listName] || "removeFromPlaylist")
                root.close()
            }
        }
    }

    // ---- Page 2 : Sélection de playlist ----
    ColumnLayout {
        visible: root.playlistPicker
        Layout.fillWidth: true
        spacing: 0

        ActionRow {
            iconName: "plus"
            label: "Nouvelle playlist…"
            accentIcon: true
            onClicked: {
                const l = root.listName
                const r = root.rowIndex
                root.close()
                ApplicationWindow.window.askNewPlaylist(l, r)
            }
        }
        Repeater {
            model: root.userPlaylists
            delegate: ActionRow {
                required property var modelData
                readonly property string mark: root.marks[String(modelData.id)] || ""
                iconName: ({ "youtube": "youtube", "spotify": "spotify" })[modelData.kind] || "music"
                label: modelData.name
                enabled: mark === ""
                hint: mark === "same" ? "Déjà dedans" : (mark === "similar" ? "Version présente" : "")
                onClicked: {
                    backend.trackAction(root.listName, root.rowIndex, "addTo", modelData.id)
                    root.close()
                }
            }
        }
    }
}
