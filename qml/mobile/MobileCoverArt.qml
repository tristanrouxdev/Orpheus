import QtQuick

// Pochette mobile : dégradé « Cache local », mosaïque 2x2 (4+ titres), image simple ou placeholder.
Item {
    id: root
    property var covers: []
    property string cover: ""
    property string kind: ""
    property int size: 56
    property int radius: 4

    implicitWidth: size
    implicitHeight: size
    width: size
    height: size

    readonly property var coverList: {
        if (covers && covers.length > 0)
            return covers
        if (cover !== "")
            return [cover]
        return []
    }
    readonly property bool isCache: kind === "cache"
    readonly property bool isMosaic: !isCache && coverList.length >= 4
    readonly property bool hasSingle: !isCache && !isMosaic && coverList.length > 0

    // Fond « Cache local » façon Titres likés.
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        visible: root.isCache
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: MobileTheme.cacheTileStart }
            GradientStop { position: 0.55; color: MobileTheme.cacheTileMid }
            GradientStop { position: 1.0; color: MobileTheme.cacheTileEnd }
        }
        Icon {
            anchors.centerIn: parent
            iconName: "heart-filled"
            size: Math.max(16, Math.round(root.size * 0.42))
            color: MobileTheme.text
        }
    }

    // Mosaïque 2x2 (sans shader / MultiEffect pour compatibilité Qt 6.8 Android).
    Item {
        anchors.fill: parent
        visible: root.isMosaic
        clip: true
        Grid {
            anchors.fill: parent
            columns: 2
            rows: 2
            spacing: 0
            Repeater {
                model: root.isMosaic ? root.coverList.slice(0, 4) : []
                delegate: Image {
                    required property string modelData
                    width: Math.ceil(root.width / 2)
                    height: Math.ceil(root.height / 2)
                    source: modelData
                    sourceSize: Qt.size(Math.max(48, Math.ceil(root.size)), Math.max(48, Math.ceil(root.size)))
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    cache: true
                }
            }
        }
        Rectangle {
            anchors.fill: parent
            color: "transparent"
            border.color: "#18FFFFFF"
            border.width: 1
        }
    }

    // Pochette unique.
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        color: MobileTheme.surface
        visible: root.hasSingle
        clip: true
        Image {
            id: singleImg
            anchors.fill: parent
            source: root.hasSingle ? root.coverList[0] : ""
            sourceSize: Qt.size(Math.max(64, root.size * 2), Math.max(64, root.size * 2))
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            visible: status === Image.Ready
        }
        Icon {
            anchors.centerIn: parent
            iconName: "music"
            size: Math.max(16, Math.round(root.size * 0.4))
            color: MobileTheme.textSecondary
            visible: singleImg.status !== Image.Ready
        }
    }

    // Placeholder si aucune pochette.
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        color: MobileTheme.surface
        visible: !root.isCache && !root.isMosaic && !root.hasSingle
        Icon {
            anchors.centerIn: parent
            iconName: ({ "youtube": "youtube", "spotify": "spotify" })[root.kind] || "music"
            size: Math.max(16, Math.round(root.size * 0.4))
            color: MobileTheme.textSecondary
        }
    }
}
