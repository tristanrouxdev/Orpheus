import QtQuick
import QtQuick.Layouts

// Bloc de contenu sur fond légèrement surélevé.
Rectangle {
    id: root
    default property alias content: column.data
    property string title
    property string subtitle

    color: OTheme.panel
    radius: OTheme.radius
    implicitHeight: column.implicitHeight + (OTheme.mobile ? 28 : 36)
    Layout.fillWidth: true

    ColumnLayout {
        id: column
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: OTheme.mobile ? 14 : 18 }
        spacing: 10
        Text {
            visible: root.title !== ""
            text: root.title
            color: OTheme.text
            font.pixelSize: 16
            font.weight: Font.DemiBold
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
        Text {
            visible: root.subtitle !== ""
            text: root.subtitle
            color: OTheme.muted
            font.pixelSize: 13
            wrapMode: Text.WordWrap
            textFormat: Text.StyledText
            linkColor: OTheme.accent
            Layout.fillWidth: true
            onLinkActivated: (link) => Qt.openUrlExternally(link)
        }
    }
}
