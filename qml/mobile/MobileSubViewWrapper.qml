import QtQuick
import QtQuick.Layouts

// Encapsule une vue secondaire existante (Paroles, File, Jam, Importer, Paramètres, Stats, Mises à jour)
// dans une barre retour mobile cohérente avec #121212 et la marge basse du mini-lecteur.
Rectangle {
    id: root
    property string title: ""
    default property alias content: host.data
    signal back()

    color: MobileTheme.bg

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 54 + backend.safeTop
            color: MobileTheme.bg

            RowLayout {
                anchors.fill: parent
                anchors.topMargin: backend.safeTop
                anchors.leftMargin: 6
                anchors.rightMargin: 16
                spacing: 6

                IconButton {
                    iconName: "back"
                    iconSize: 22
                    color: MobileTheme.text
                    implicitWidth: 42
                    implicitHeight: 42
                    onClicked: root.back()
                }
                Text {
                    text: root.title
                    color: MobileTheme.text
                    font.pixelSize: 19
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: MobileTheme.divider
            }
        }

        Item {
            id: host
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.topMargin: 10
            Layout.bottomMargin: MobileTheme.bottomInset(backend.hasTrack, backend.safeBottom)
        }
    }
}
