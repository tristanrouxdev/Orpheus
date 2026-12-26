import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Ligne de morceau style Spotify mobile (60 px, titre vert si en lecture, badge vert téléchargé).
ItemDelegate {
    id: row
    property string listName: ""
    property int rowIndex: 0
    property var trackId: 0
    property string title: ""
    property string artist: ""
    property string cover: ""
    property string trackState: ""
    property string quality: ""
    property string inPlaylist: ""
    property string extra: ""
    property var styles: []
    property bool isCurrent: false
    property bool showMarks: listName === "search" || listName === "local"
    readonly property bool marked: showMarks && inPlaylist !== "" && !isCurrent

    signal openMenu(int index)

    implicitHeight: 60
    height: 60
    hoverEnabled: false
    padding: 0
    leftPadding: 16
    rightPadding: 4
    focusPolicy: Qt.NoFocus

    onClicked: if (listName !== "") backend.play(listName, rowIndex)
    onPressAndHold: row.openMenu(row.rowIndex)

    background: Rectangle {
        color: row.down ? "#22FFFFFF" : "transparent"
    }

    contentItem: RowLayout {
        spacing: 12
        opacity: row.marked ? 0.48 : 1.0

        MobileCoverArt {
            size: 48
            radius: 4
            cover: row.cover
            Layout.alignment: Qt.AlignVCenter
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: 3

            Text {
                text: row.title
                color: row.isCurrent ? MobileTheme.accent : MobileTheme.text
                font.pixelSize: 15
                font.weight: row.isCurrent ? Font.DemiBold : Font.Medium
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 5

                Icon {
                    visible: row.trackState === "ready"
                    iconName: "download-circle"
                    size: 14
                    color: MobileTheme.accent
                    Layout.alignment: Qt.AlignVCenter
                }

                Icon {
                    id: dlSpin
                    visible: row.trackState === "downloading" || row.trackState === "queued"
                    iconName: "loader"
                    size: 13
                    color: row.trackState === "downloading" ? MobileTheme.accent : MobileTheme.textMuted
                    Layout.alignment: Qt.AlignVCenter
                    RotationAnimator on rotation {
                        running: dlSpin.visible
                        from: 0; to: 360; duration: 900; loops: Animation.Infinite
                    }
                }

                Icon {
                    visible: row.trackState === "failed"
                    iconName: "close"
                    size: 12
                    color: MobileTheme.err
                    Layout.alignment: Qt.AlignVCenter
                }

                Text {
                    readonly property string sub: {
                        let parts = []
                        if (row.artist !== "")
                            parts.push(row.artist)
                        if (row.extra !== "")
                            parts.push(row.extra)
                        else if (row.marked)
                            parts.push(row.inPlaylist === "same" ? "Déjà dedans" : "Version similaire")
                        return parts.join(" • ")
                    }
                    text: sub
                    color: row.trackState === "failed" ? MobileTheme.err : MobileTheme.textSecondary
                    font.pixelSize: 13
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }

        AbstractButton {
            Layout.preferredWidth: 42
            Layout.preferredHeight: 48
            Layout.alignment: Qt.AlignVCenter
            focusPolicy: Qt.NoFocus
            onClicked: row.openMenu(row.rowIndex)
            background: Rectangle {
                radius: 21
                color: parent.down ? "#22FFFFFF" : "transparent"
            }
            contentItem: Item {
                Icon {
                    anchors.centerIn: parent
                    iconName: "more-vert"
                    size: 18
                    color: MobileTheme.textSecondary
                }
            }
        }
    }
}
