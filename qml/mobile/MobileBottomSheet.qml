import QtQuick
import QtQuick.Layouts

// Feuille modale coulissante du bas (scrim sombre, poignée tactile, fermeture par glissement).
// Toujours piloter par show(), close(), toggle() ou openFor(...) : ne jamais lier « open: » de façon déclarative.
Item {
    id: root
    property bool open: false
    property bool ready: false
    property bool showHandle: true
    property string title: ""
    property int bottomOffset: 0
    property int sideMargin: 0
    property int cardRadius: 20
    property bool fillBottom: true
    default property alias content: bodyCol.data

    signal closed()

    Component.onCompleted: Qt.callLater(() => { ready = true })

    function show() {
        dragY = 0
        open = true
    }

    function toggle() {
        if (open)
            close()
        else
            show()
    }

    function close() {
        if (open) {
            open = false
            closed()
        }
    }

    anchors.fill: parent
    visible: open || card.opacity > 0.01

    property real dragY: 0

    // Fond assombri : un appui en dehors ferme la feuille.
    Rectangle {
        anchors.fill: parent
        color: "#A8000000"
        opacity: root.open ? Math.max(0.0, 1.0 - root.dragY / Math.max(1, card.height)) : 0.0
        Behavior on opacity { enabled: root.ready; NumberAnimation { duration: 180 } }
        MouseArea {
            anchors.fill: parent
            onClicked: root.close()
        }
    }

    Rectangle {
        id: card
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.sideMargin
        anchors.rightMargin: root.sideMargin
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.bottomOffset
        implicitHeight: Math.min(root.height - root.bottomOffset - backend.safeTop - 24,
                                 sheetContent.implicitHeight + (root.fillBottom ? 24 : 18) + (root.bottomOffset === 0 ? backend.safeBottom : 0))
        height: implicitHeight
        radius: root.cardRadius
        color: MobileTheme.sheetBg
        opacity: root.open ? 1.0 : 0.0
        transform: Translate {
            y: root.open ? root.dragY : Math.max(240, card.height + 24)
            Behavior on y {
                enabled: root.ready && !dragArea.dragging
                NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
            }
        }
        Behavior on opacity { enabled: root.ready; NumberAnimation { duration: 160 } }

        // Bloque les clics pour ne pas fermer la feuille en touchant son fond de la carte.
        MouseArea { anchors.fill: parent }

        ColumnLayout {
            id: sheetContent
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.topMargin: root.showHandle ? 10 : 14
            anchors.bottomMargin: (root.fillBottom ? 16 : 10) + (root.bottomOffset === 0 ? backend.safeBottom : 0)
            spacing: 8

            // Poignée de glissement vers le bas.
            Item {
                visible: root.showHandle
                Layout.fillWidth: true
                Layout.preferredHeight: 16
                Rectangle {
                    anchors.centerIn: parent
                    width: 36
                    height: 4
                    radius: 2
                    color: "#5A5A5A"
                }
                MouseArea {
                    id: dragArea
                    anchors.fill: parent
                    property real startY: 0
                    property bool dragging: false
                    onPressed: (mouse) => { startY = mouse.y; dragging = true }
                    onPositionChanged: (mouse) => {
                        const dy = mouse.y - startY
                        root.dragY = dy > 0 ? dy : 0
                    }
                    onReleased: {
                        dragging = false
                        if (root.dragY > 72)
                            root.close()
                        root.dragY = 0
                    }
                    onCanceled: { dragging = false; root.dragY = 0 }
                }
            }

            Text {
                visible: root.title !== ""
                text: root.title
                color: MobileTheme.text
                font.pixelSize: 17
                font.weight: Font.Bold
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                Layout.fillWidth: true
                Layout.leftMargin: 20
                Layout.rightMargin: 20
            }

            Flickable {
                id: flick
                Layout.fillWidth: true
                Layout.fillHeight: true
                implicitHeight: bodyCol.implicitHeight
                contentWidth: width
                contentHeight: bodyCol.implicitHeight
                flickableDirection: Flickable.VerticalFlick
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                interactive: contentHeight > height

                ColumnLayout {
                    id: bodyCol
                    width: flick.width
                    spacing: 2
                }
            }
        }
    }

    onOpenChanged: if (!open) dragY = 0
}
