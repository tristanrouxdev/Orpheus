import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Feuille d'options pour une playlist (lecture, téléchargement, synchro, dossier, ordre, suppression).
MobileBottomSheet {
    id: root
    property var playlistObj: ({})
    property int playlistIndex: -1
    property int totalCount: 0

    readonly property bool isCache: (playlistObj.kind || "") === "cache"
    readonly property bool isLocal: (playlistObj.kind || "") === "local"
    readonly property bool isUser: (playlistObj.kind || "") === "user"
    readonly property bool isCollab: (playlistObj.kind || "") === "collab"
    readonly property bool canSync: ((playlistObj.kind === "youtube" || playlistObj.kind === "spotify")
                                    && !(playlistObj.sourceRef || "").startsWith("pasted:")) || isCollab

    signal chooseFolder(var playlistId, string playlistName, string currentFolder)
    signal openCollabManage(var pl)

    function openFor(pl, idx, total) {
        playlistObj = pl || ({})
        playlistIndex = idx === undefined ? -1 : idx
        totalCount = total === undefined ? 0 : total
        open = true
    }

    component OptionRow: ItemDelegate {
        id: opt
        property string iconName: ""
        property string label: ""
        property bool danger: false
        property bool accentIcon: false
        Layout.fillWidth: true
        implicitHeight: 50
        leftPadding: 20
        rightPadding: 20
        focusPolicy: Qt.NoFocus
        background: Rectangle { color: opt.down ? "#22FFFFFF" : "transparent" }
        contentItem: RowLayout {
            spacing: 16
            Icon {
                iconName: opt.iconName
                size: 20
                color: opt.danger ? MobileTheme.err : (opt.accentIcon ? MobileTheme.accent : MobileTheme.text)
            }
            Text {
                text: opt.label
                color: opt.danger ? MobileTheme.err : MobileTheme.text
                font.pixelSize: 15
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
        }
    }

    // En-tête
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 20
        Layout.rightMargin: 20
        Layout.bottomMargin: 8
        spacing: 12
        MobileCoverArt {
            size: 52
            radius: 4
            kind: root.playlistObj.kind || ""
            covers: root.playlistObj.covers || []
            cover: root.playlistObj.cover || ""
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Text {
                text: root.playlistObj.name || ""
                color: MobileTheme.text
                font.pixelSize: 16
                font.weight: Font.Bold
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Text {
                text: (root.playlistObj.trackCount || 0) + ((root.playlistObj.trackCount || 0) > 1 ? " titres • " : " titre • ")
                      + (root.playlistObj.readyCount || 0) + " en local • "
                      + (root.playlistObj.diskSizeText || "0 octet")
                color: MobileTheme.textSecondary
                font.pixelSize: 12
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

    OptionRow {
        iconName: "play"
        label: "Lire"
        accentIcon: true
        onClicked: { backend.playPlaylist(root.playlistObj.id, backend.shuffle); root.close() }
    }
    OptionRow {
        iconName: "shuffle"
        label: "Lecture aléatoire"
        onClicked: { backend.shufflePlaylist(root.playlistObj.id); root.close() }
    }
    OptionRow {
        visible: !root.isLocal && (root.playlistObj.readyCount || 0) < (root.playlistObj.trackCount || 0)
        iconName: "download-circle"
        label: "Tout télécharger en local"
        accentIcon: true
        onClicked: { backend.downloadPlaylist(root.playlistObj.id); root.close() }
    }
    OptionRow {
        visible: root.isLocal
        iconName: "sync"
        label: backend.localScanning ? "Analyse en cours…" : "Actualiser les fichiers locaux"
        accentIcon: true
        enabled: !backend.localScanning
        onClicked: { backend.scanLocalAudio(true); root.close() }
    }
    OptionRow {
        visible: root.isCollab
        iconName: "users"
        label: "Inviter / Partager la collaboration"
        accentIcon: true
        onClicked: {
            const pl = root.playlistObj
            root.close()
            root.openCollabManage(pl)
        }
    }
    OptionRow {
        visible: root.isUser
        iconName: "users"
        label: "Rendre collaborative"
        onClicked: {
            const id = root.playlistObj.id
            root.close()
            backend.collab.convertPlaylist(id)
        }
    }
    OptionRow {
        visible: root.canSync
        iconName: "sync"
        label: "Synchroniser"
        onClicked: { backend.syncPlaylist(root.playlistObj.id); root.close() }
    }
    OptionRow {
        visible: !root.isCache && !root.isLocal && !OTheme.ios
        iconName: "disk"
        label: root.playlistObj.folder ? "Changer le dossier…" : "Choisir un dossier dans Music…"
        onClicked: {
            const id = root.playlistObj.id
            const name = root.playlistObj.name || ""
            const folder = root.playlistObj.folder || ""
            root.close()
            root.chooseFolder(id, name, folder)
        }
    }
    OptionRow {
        visible: !root.isCache && !root.isLocal && !OTheme.ios && !!root.playlistObj.folder
        iconName: "close"
        label: "Revenir au dossier par défaut"
        onClicked: { backend.setPlaylistFolder(root.playlistObj.id, ""); root.close() }
    }
    OptionRow {
        visible: !root.isCache && !root.isLocal
        iconName: "edit"
        label: "Renommer"
        onClicked: {
            const id = root.playlistObj.id
            const name = root.playlistObj.name || ""
            root.close()
            ApplicationWindow.window.askRename(id, name)
        }
    }
    OptionRow {
        visible: root.playlistIndex > 0
        iconName: "arrow-up"
        label: "Monter dans la bibliothèque"
        onClicked: { backend.movePlaylist(root.playlistObj.id, root.playlistIndex - 1); root.close() }
    }
    OptionRow {
        visible: root.playlistIndex >= 0 && root.playlistIndex < root.totalCount - 1
        iconName: "arrow-down"
        label: "Descendre dans la bibliothèque"
        onClicked: { backend.movePlaylist(root.playlistObj.id, root.playlistIndex + 1); root.close() }
    }
    OptionRow {
        visible: !root.isCache && !root.isLocal
        iconName: "trash"
        label: "Supprimer la playlist"
        danger: true
        onClicked: {
            const id = root.playlistObj.id
            const name = root.playlistObj.name || ""
            root.close()
            ApplicationWindow.window.askDelete(id, name)
        }
    }
}
