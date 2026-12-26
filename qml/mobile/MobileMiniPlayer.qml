import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Mini-lecteur flottant Spotify mobile (56 dp, teinté dynamiquement par la pochette, swipe piste, barre 2 px).
Rectangle {
    id: root
    signal openPlayer()
    signal openJam()
    signal openTrackActions()

    height: MobileTheme.miniPlayerHeight
    radius: 8
    color: backend.hasTrack ? backend.coverAccentColor : MobileTheme.defaultAccent
    Behavior on color { ColorAnimation { duration: 300 } }

    clip: true

    // Léger dégradé sombre pour garder un contraste impeccable même sur pochettes claires.
    Rectangle {
        anchors.fill: parent
        radius: 8
        color: "#22000000"
    }

    // Tap ouvre le lecteur plein écran ; glissement gauche/droite change de piste.
    MouseArea {
        id: gesture
        anchors.fill: parent
        property real startX: 0
        property bool swiped: false
        onPressed: (mouse) => {
            startX = mouse.x
            swiped = false
        }
        onReleased: (mouse) => {
            const dx = mouse.x - startX
            if (Math.abs(dx) >= 48) {
                swiped = true
                if (dx < 0)
                    backend.next()
                else
                    backend.prev()
            } else {
                root.openPlayer()
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 7
        anchors.rightMargin: 4
        anchors.bottomMargin: 2
        spacing: 10

        MobileCoverArt {
            size: 42
            radius: 4
            cover: backend.cover
            Layout.alignment: Qt.AlignVCenter
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: 1

            Text {
                text: backend.hasTrack ? backend.title : ""
                color: MobileTheme.text
                font.pixelSize: 13
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 4
                Text {
                    text: backend.artist
                    color: "#D8D8D8"
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                    Layout.maximumWidth: implicitWidth
                }
                Text {
                    readonly property string badge: {
                        if (backend.jam.active)
                            return "• Jam"
                        if (backend.status !== "")
                            return "• " + backend.status + (backend.cacheProgress > 0 ? " " + Math.round(backend.cacheProgress) + "%" : "")
                        if (backend.source === "local")
                            return "• Local"
                        if (backend.source === "stream")
                            return "• Stream"
                        return ""
                    }
                    visible: badge !== ""
                    text: badge
                    color: backend.jam.active || backend.source === "local" ? MobileTheme.accent
                         : backend.status !== "" ? "#D0D0D0" : MobileTheme.warn
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }
            }
        }

        // Bouton Jam / Appareils
        AbstractButton {
            Layout.preferredWidth: 36
            Layout.preferredHeight: 40
            Layout.alignment: Qt.AlignVCenter
            focusPolicy: Qt.NoFocus
            onClicked: root.openJam()
            background: Rectangle {
                radius: 18
                color: parent.down ? "#2AFFFFFF" : "transparent"
            }
            contentItem: Item {
                Icon {
                    anchors.centerIn: parent
                    iconName: "devices"
                    size: 19
                    color: backend.jam.active ? MobileTheme.accent : MobileTheme.text
                }
            }
        }

        // Bouton + (actions / ajout à une playlist)
        AbstractButton {
            Layout.preferredWidth: 36
            Layout.preferredHeight: 40
            Layout.alignment: Qt.AlignVCenter
            focusPolicy: Qt.NoFocus
            onClicked: root.openTrackActions()
            background: Rectangle {
                radius: 18
                color: parent.down ? "#2AFFFFFF" : "transparent"
            }
            contentItem: Item {
                Icon {
                    anchors.centerIn: parent
                    iconName: "plus-circle"
                    size: 20
                    color: MobileTheme.text
                }
            }
        }

        // Bouton Lecture / Pause / Chargement
        AbstractButton {
            Layout.preferredWidth: 40
            Layout.preferredHeight: 40
            Layout.alignment: Qt.AlignVCenter
            focusPolicy: Qt.NoFocus
            onClicked: backend.togglePlay()
            background: Rectangle {
                radius: 20
                color: parent.down ? "#2AFFFFFF" : "transparent"
            }
            contentItem: Item {
                Icon {
                    anchors.centerIn: parent
                    visible: !backend.loading
                    iconName: backend.paused ? "play" : "pause"
                    size: 21
                    color: MobileTheme.text
                }
                Icon {
                    id: spin
                    anchors.centerIn: parent
                    visible: backend.loading
                    iconName: "loader"
                    size: 20
                    color: MobileTheme.text
                    RotationAnimator on rotation {
                        running: spin.visible
                        from: 0; to: 360; duration: 900; loops: Animation.Infinite
                    }
                }
            }
        }
    }

    // Barre de progression fine (2 px) collée en bas.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        height: 2
        radius: 1
        color: "#44FFFFFF"

        Rectangle {
            readonly property real ratio: backend.duration > 0 ? Math.max(0, Math.min(1, backend.position / backend.duration)) : 0
            width: parent.width * ratio
            height: parent.height
            radius: 1
            color: MobileTheme.text
        }
    }
}
