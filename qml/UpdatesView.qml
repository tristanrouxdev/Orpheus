import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Mises à jour : version installée comparée à la dernière release publiée sur GitHub.
ScrollView {
    id: scroll
    readonly property var up: backend.updates
    contentWidth: availableWidth
    clip: true

    ColumnLayout {
        width: scroll.availableWidth
        spacing: 14
        WheelScroll { flickable: scroll.contentItem }

        ColumnLayout {
            spacing: 2
            Layout.fillWidth: true
            Text { text: "Mises à jour"; color: OTheme.text; font.pixelSize: 28; font.weight: Font.Bold }
            Text {
                text: "Orpheus vérifie une fois au lancement s'il existe une version plus récente parmi les releases GitHub."
                color: OTheme.muted; font.pixelSize: 14; wrapMode: Text.WordWrap; Layout.fillWidth: true
            }
        }

        Card {
            title: "Version"
            GridLayout {
                columns: 2
                columnSpacing: 24
                rowSpacing: 6
                Text { text: "Installée"; color: OTheme.muted; font.pixelSize: 14 }
                Text {
                    text: scroll.up.currentVersion
                          + (scroll.up.currentCommit !== "" ? " (" + scroll.up.currentCommit + ")" : "")
                    color: OTheme.text; font.pixelSize: 14; font.weight: Font.DemiBold
                }
                Text { text: "Dernière sur GitHub"; color: OTheme.muted; font.pixelSize: 14 }
                Text {
                    text: scroll.up.latestVersion === "" ? "—"
                          : scroll.up.latestVersion
                            + (scroll.up.latestCommit !== "" ? " (" + scroll.up.latestCommit + ")" : "")
                            + (scroll.up.publishedText !== "" ? "  (publiée le " + scroll.up.publishedText + ")" : "")
                    color: OTheme.text; font.pixelSize: 14; font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }

            // État de la dernière vérification.
            RowLayout {
                Layout.topMargin: 4
                spacing: 10
                Spinner { visible: scroll.up.status === "checking"; size: 16 }
                Rectangle {
                    visible: scroll.up.status !== "checking" && scroll.up.status !== ""
                    width: 10; height: 10; radius: 5
                    color: scroll.up.status === "available" ? OTheme.accent
                         : scroll.up.status === "uptodate" ? OTheme.ok : OTheme.err
                }
                Text {
                    text: ({
                        "": "Pas encore vérifié.",
                        "checking": "Recherche de mises à jour…",
                        "uptodate": "Orpheus est à jour.",
                        "available": "Nouvelle version disponible : " + scroll.up.latestVersion,
                        "error": scroll.up.error
                    })[scroll.up.status] || ""
                    color: scroll.up.status === "error" ? OTheme.err : OTheme.text
                    font.pixelSize: 14
                    font.weight: scroll.up.status === "available" ? Font.DemiBold : Font.Normal
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }
            RowLayout {
                spacing: 12
                PillButton {
                    text: "Rechercher les mises à jour"; iconName: "sync"
                    enabled: scroll.up.status !== "checking"
                    onClicked: scroll.up.check()
                }
                Text {
                    visible: scroll.up.lastCheckText !== ""
                    text: "Dernière vérification à " + scroll.up.lastCheckText
                    color: OTheme.muted; font.pixelSize: 12
                }
            }

            RowLayout {
                Layout.topMargin: 6
                spacing: 12
                Switch {
                    id: auto
                    checked: backend.settingBool("update_check", true)
                    onToggled: backend.setSetting("update_check", checked ? "true" : "false")
                    indicator: Rectangle {
                        implicitWidth: 40; implicitHeight: 22; radius: 11
                        y: auto.topPadding + (auto.availableHeight - height) / 2
                        color: auto.checked ? OTheme.accentStrong : OTheme.hover
                        Rectangle {
                            x: auto.checked ? parent.width - width - 3 : 3
                            anchors.verticalCenter: parent.verticalCenter
                            width: 16; height: 16; radius: 8; color: "white"
                            Behavior on x { NumberAnimation { duration: 120 } }
                        }
                    }
                }
                Text { text: "Vérifier au lancement d'Orpheus"; color: OTheme.text; font.pixelSize: 14 }
            }

            ColumnLayout {
                Layout.topMargin: 6
                Layout.fillWidth: true
                spacing: 6
                Text { text: "Canal de mise à jour"; color: OTheme.muted; font.pixelSize: 12 }
                RowLayout {
                    spacing: 8
                    PillButton {
                        text: "Suivre master (auto)"
                        checked: scroll.up.channel === "master"
                        primary: scroll.up.channel === "master"
                        onClicked: {
                            scroll.up.channel = "master"
                            scroll.up.check()
                        }
                    }
                    PillButton {
                        text: "Releases stables (v*)"
                        checked: scroll.up.channel === "stable"
                        primary: scroll.up.channel === "stable"
                        onClicked: {
                            scroll.up.channel = "stable"
                            scroll.up.check()
                        }
                    }
                }
            }
        }

        // Nouvelle version : notes et marche à suivre.
        Card {
            visible: scroll.up.updateAvailable
            title: "Nouveautés de la " + scroll.up.latestVersion
                   + (scroll.up.latestCommit !== "" ? " (" + scroll.up.latestCommit + ")" : "")
            Text {
                visible: scroll.up.releaseNotes !== ""
                text: scroll.up.releaseNotes
                textFormat: Text.MarkdownText
                color: OTheme.text; font.pixelSize: 13
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                onLinkActivated: (link) => Qt.openUrlExternally(link)
            }
            PillButton {
                text: "Voir la release sur GitHub"; iconName: "link"
                onClicked: Qt.openUrlExternally(scroll.up.releaseUrl)
            }
        }

        // Android : téléchargement direct dans l'application + ouverture de l'installeur système.
        Card {
            visible: (scroll.up.updateAvailable || scroll.up.downloading || scroll.up.downloadStatus !== "")
                     && scroll.up.canSelfUpdate
            title: "Installer la mise à jour"
            subtitle: "Télécharge l'APK signé de la nouvelle version et ouvre la confirmation Android pour mettre à jour sans désinstaller ni perdre vos playlists."
            RowLayout {
                spacing: 10
                PillButton {
                    text: scroll.up.downloading ? "Téléchargement…" : "Télécharger et installer"
                    iconName: "download"
                    primary: true
                    enabled: !scroll.up.downloading && scroll.up.updateAvailable
                    onClicked: scroll.up.downloadAndInstall()
                }
                PillButton {
                    visible: scroll.up.downloading
                    text: "Annuler"
                    onClicked: scroll.up.cancelDownload()
                }
                PillButton {
                    visible: !scroll.up.downloading && scroll.up.releaseUrl !== ""
                    text: "Voir sur GitHub"
                    iconName: "link"
                    onClicked: Qt.openUrlExternally(scroll.up.releaseUrl)
                }
            }
            Rectangle {
                visible: scroll.up.downloading
                Layout.fillWidth: true
                implicitHeight: 6
                radius: 3
                color: OTheme.hover
                Rectangle {
                    width: Math.max(0, Math.min(parent.width, parent.width * scroll.up.downloadProgress))
                    height: parent.height
                    radius: 3
                    color: OTheme.accent
                }
            }
            Text {
                visible: scroll.up.downloadStatus !== ""
                text: scroll.up.downloadStatus
                color: scroll.up.downloadStatus.indexOf("Échec") === 0
                       || scroll.up.downloadStatus.indexOf("invalide") >= 0
                       ? OTheme.err : OTheme.muted
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }

        // Windows / macOS : pas de commande, on réinstalle avec l'installeur de la release.
        Card {
            visible: scroll.up.updateAvailable && !scroll.up.canSelfUpdate && scroll.up.updateCommand === ""
            title: "Installer la mise à jour"
            subtitle: "Téléchargez l'installeur de la nouvelle version dans la release (.exe pour Windows, .dmg pour macOS, .rpm pour Fedora, .apk pour Android, .ipa pour iPhone via AltStore / SideStore / Sideloadly), puis ouvrez-le : "
                      + "il remplace la version actuelle sans toucher à vos morceaux ni à vos playlists. Fermez Orpheus avant. "
                      + "Fedora : sudo dnf install ./orpheus-*.rpm"
            PillButton {
                text: "Télécharger l'installeur"; iconName: "download"
                onClicked: Qt.openUrlExternally(scroll.up.releaseUrl)
            }
        }

        Card {
            visible: scroll.up.updateAvailable && scroll.up.updateCommand !== ""
            title: "Installer la mise à jour"
            subtitle: "Dans un terminal, lancez la commande ci-dessous (elle récupère la nouvelle version, la compile et l'installe), puis relancez Orpheus."
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: cmd.implicitHeight + 16
                    radius: 6
                    color: OTheme.panel2
                    Text {
                        id: cmd
                        anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 10 }
                        text: scroll.up.updateCommand
                        color: OTheme.accent; font.family: "monospace"; font.pixelSize: 12
                        wrapMode: Text.WrapAnywhere
                    }
                }
                PillButton {
                    text: "Copier"
                    onClicked: backend.copyText(scroll.up.updateCommand)
                }
            }
        }
        Item { implicitHeight: 10 }
    }
}
