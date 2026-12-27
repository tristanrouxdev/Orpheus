import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Tiroir latéral Profil / Paramètres calqué sur Spotify mobile (glissement depuis la gauche).
// Toujours piloter par show(), close() ou toggle() : ne jamais lier « open: » de façon déclarative.
Item {
    id: root
    property bool open: false
    property real dragX: 0
    property bool dragging: false
    property bool ready: false
    readonly property int drawerWidth: Math.min(340, Math.round(root.width * 0.86))

    signal closed()
    signal openView(string view)

    Component.onCompleted: Qt.callLater(() => { ready = true })

    function show() {
        dragX = 0
        open = true
    }

    function close() {
        if (open) {
            open = false
            dragX = 0
            closed()
        }
    }

    function toggle() {
        if (open)
            close()
        else
            show()
    }

    anchors.fill: parent
    visible: open || scrim.opacity > 0.01

    component DrawerRow: ItemDelegate {
        id: item
        property string iconName: ""
        property string label: ""
        property string badge: ""
        property bool accentBadge: false
        property bool dot: false

        Layout.fillWidth: true
        implicitHeight: 54
        leftPadding: 20
        rightPadding: 18
        focusPolicy: Qt.NoFocus
        background: Rectangle { color: item.down ? "#22FFFFFF" : "transparent" }
        contentItem: RowLayout {
            spacing: 16
            Icon {
                iconName: item.iconName
                size: 22
                color: MobileTheme.text
            }
            Text {
                text: item.label
                color: MobileTheme.text
                font.pixelSize: 16
                font.weight: Font.Medium
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Rectangle {
                visible: item.badge !== ""
                color: item.accentBadge ? MobileTheme.accent : "#383838"
                radius: 10
                implicitWidth: badgeText.implicitWidth + 14
                implicitHeight: 22
                Text {
                    id: badgeText
                    anchors.centerIn: parent
                    text: item.badge
                    color: item.accentBadge ? MobileTheme.accentText : MobileTheme.textSecondary
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }
            }
            Rectangle {
                visible: item.dot
                Layout.preferredWidth: 8
                Layout.preferredHeight: 8
                radius: 4
                color: MobileTheme.accent
            }
        }
    }

    // Fond assombri : un appui à droite du tiroir le ferme.
    Rectangle {
        id: scrim
        anchors.fill: parent
        color: "#A8000000"
        opacity: root.open ? Math.max(0.0, 1.0 + root.dragX / Math.max(1, root.drawerWidth)) : 0.0
        Behavior on opacity {
            enabled: root.ready && !root.dragging
            NumberAnimation { duration: 220 }
        }
        MouseArea {
            anchors.fill: parent
            onClicked: root.close()
        }
    }

    // Panneau latéral gauche.
    Rectangle {
        id: drawer
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        width: root.drawerWidth
        color: MobileTheme.sheetBg

        transform: Translate {
            id: slideT
            x: root.open ? Math.min(0, root.dragX) : -root.drawerWidth
            Behavior on x {
                enabled: root.ready && !root.dragging
                NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
            }
        }

        // Bloque les clics pour ne pas fermer le tiroir en touchant son fond.
        MouseArea { anchors.fill: parent }

        // Glissement horizontal vers la gauche pour fermer.
        DragHandler {
            target: null
            xAxis.enabled: true
            yAxis.enabled: false
            onActiveChanged: {
                root.dragging = active
                if (!active) {
                    if (root.dragX < -72)
                        root.close()
                    else
                        root.dragX = 0
                }
            }
            onTranslationChanged: {
                if (active)
                    root.dragX = Math.min(0, translation.x)
            }
        }

        // Filet de séparation droit.
        Rectangle {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: 1
            color: "#1AFFFFFF"
            z: 2
        }

        Flickable {
            anchors.fill: parent
            contentWidth: width
            contentHeight: drawerCol.implicitHeight + 28 + backend.safeBottom
            flickableDirection: Flickable.VerticalFlick
            boundsBehavior: Flickable.StopAtBounds
            clip: true

            ColumnLayout {
                id: drawerCol
                width: parent.width
                spacing: 4

                // 1. Carte Profil & Compte en haut.
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 12
                    Layout.rightMargin: 12
                    Layout.topMargin: 16 + backend.safeTop
                    Layout.bottomMargin: 10
                    radius: 14
                    color: MobileTheme.surface
                    implicitHeight: cardCol.implicitHeight
                    clip: true

                    ColumnLayout {
                        id: cardCol
                        width: parent.width
                        spacing: 0

                        // Ligne profil principale.
                        ItemDelegate {
                            id: profileRow
                            Layout.fillWidth: true
                            implicitHeight: 74
                            leftPadding: 14
                            rightPadding: 14
                            focusPolicy: Qt.NoFocus
                            onClicked: {
                                root.close()
                                root.openView("settings")
                            }
                            background: Rectangle {
                                color: profileRow.down ? "#22FFFFFF" : "transparent"
                            }
                            contentItem: RowLayout {
                                spacing: 14
                                Rectangle {
                                    Layout.preferredWidth: 48
                                    Layout.preferredHeight: 48
                                    radius: 24
                                    color: "#1A1A1A"
                                    border.color: "#26FFFFFF"
                                    border.width: 1
                                    Image {
                                        anchors.centerIn: parent
                                        width: 30
                                        height: 30
                                        source: OTheme.icon("orpheus")
                                        sourceSize: Qt.size(60, 60)
                                        fillMode: Image.PreserveAspectFit
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text {
                                        text: (backend.spotifyConnected && backend.spotifyUser !== "")
                                              ? backend.spotifyUser
                                              : "Orpheus"
                                        color: MobileTheme.text
                                        font.pixelSize: 18
                                        font.weight: Font.Bold
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Text {
                                        text: (backend.spotifySession || backend.spotifyConnected)
                                              ? "Spotify connecté"
                                              : "Voir les paramètres"
                                        color: MobileTheme.textSecondary
                                        font.pixelSize: 13
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }
                                Rectangle {
                                    color: "#383838"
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
                        }

                        // Séparateur fin.
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 1
                            color: "#383838"
                        }

                        // Ligne compte / import.
                        ItemDelegate {
                            id: accountRow
                            Layout.fillWidth: true
                            implicitHeight: 62
                            leftPadding: 14
                            rightPadding: 14
                            focusPolicy: Qt.NoFocus
                            onClicked: {
                                root.close()
                                root.openView("import")
                            }
                            background: Rectangle {
                                color: accountRow.down ? "#22FFFFFF" : "transparent"
                            }
                            contentItem: RowLayout {
                                spacing: 14
                                Rectangle {
                                    Layout.preferredWidth: 36
                                    Layout.preferredHeight: 36
                                    radius: 18
                                    color: "#3A3A3A"
                                    Icon {
                                        anchors.centerIn: parent
                                        iconName: "plus"
                                        size: 18
                                        color: MobileTheme.text
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1
                                    Text {
                                        text: (backend.spotifySession || backend.spotifyConnected)
                                              ? "Importer des playlists"
                                              : "Compte Spotify & Importer"
                                        color: MobileTheme.text
                                        font.pixelSize: 15
                                        font.weight: Font.Medium
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Text {
                                        text: "Importer depuis Spotify ou YouTube"
                                        color: MobileTheme.textSecondary
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }
                            }
                        }
                    }
                }

                // 2. Entrées de menu.
                DrawerRow {
                    iconName: "stats"
                    label: "Stats d'écoute"
                    badge: (backend.stats && backend.stats.time) ? backend.stats.time : ""
                    onClicked: {
                        backend.loadStats(30)
                        root.close()
                        root.openView("stats")
                    }
                }
                DrawerRow {
                    iconName: "queue"
                    label: "File d'attente"
                    badge: backend.queueModel.count > 0 ? String(backend.queueModel.count) : ""
                    onClicked: {
                        root.close()
                        root.openView("queue")
                    }
                }
                DrawerRow {
                    iconName: "jam"
                    label: "Jam"
                    badge: backend.jam.active ? "En cours" : ""
                    accentBadge: backend.jam.active
                    onClicked: {
                        root.close()
                        root.openView("jam")
                    }
                }
                DrawerRow {
                    iconName: "update"
                    label: "Mises à jour"
                    badge: backend.updates.updateAvailable ? backend.updates.latestVersion : ""
                    accentBadge: backend.updates.updateAvailable
                    dot: backend.updates.updateAvailable
                    onClicked: {
                        root.close()
                        root.openView("updates")
                    }
                }
                DrawerRow {
                    iconName: "settings"
                    label: "Préférences et paramètres"
                    onClicked: {
                        root.close()
                        root.openView("settings")
                    }
                }

                // 3. Séparateur + pied Stockage local.
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 20
                    Layout.rightMargin: 20
                    Layout.topMargin: 8
                    Layout.bottomMargin: 4
                    implicitHeight: 1
                    color: "#2A2A2A"
                }

                ItemDelegate {
                    id: storageRow
                    Layout.fillWidth: true
                    implicitHeight: 58
                    leftPadding: 20
                    rightPadding: 18
                    focusPolicy: Qt.NoFocus
                    onClicked: {
                        root.close()
                        root.openView("settings")
                    }
                    background: Rectangle {
                        color: storageRow.down ? "#22FFFFFF" : "transparent"
                    }
                    contentItem: RowLayout {
                        spacing: 16
                        Icon {
                            iconName: "disk"
                            size: 20
                            color: MobileTheme.textSecondary
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Text {
                                text: "Stockage local"
                                color: MobileTheme.text
                                font.pixelSize: 14
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Text {
                                text: backend.cacheInfo
                                color: MobileTheme.textSecondary
                                font.pixelSize: 12
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }
                    }
                }
            }
        }
    }
}
