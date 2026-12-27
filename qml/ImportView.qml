import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

ScrollView {
    id: scroll
    contentWidth: availableWidth
    clip: true
    signal openSettings()
    // Relu quand les réglages changent (accountsChanged met à jour ytdlpInfo).
    readonly property string ytBrowser: { backend.ytdlpInfo; return backend.setting("yt_cookies_browser") }
    signal openPlaylist(var id)

    // Playlists d'un compte : on coche celles à importer, puis on choisit si leurs
    // morceaux sont téléchargés et dans quel dossier.
    component RemoteList: ColumnLayout {
        id: rl
        property var items: []
        property var selected: ({})   // url → true
        readonly property var chosen: items.filter(p => selected[p.url] === true)
        property bool download: backend.settingBool("import_download", true)
        property string folder: backend.setting("import_folder")
        function setChecked(url, on) {
            const s = Object.assign({}, selected)
            if (on) s[url] = true; else delete s[url]
            selected = s
        }
        function selectAll(onlyNew) {
            const s = {}
            for (const p of items) if (!onlyNew || !p.imported) s[p.url] = true
            selected = s
        }
        visible: items.length > 0
        spacing: 6
        Layout.fillWidth: true

        GridLayout {
            columns: OTheme.mobile ? 1 : 2
            Layout.fillWidth: true
            columnSpacing: 10
            rowSpacing: 6
            OCheckBox {
                Layout.fillWidth: true
                text: rl.chosen.length + " / " + rl.items.length + " sélectionnée" + (rl.chosen.length > 1 ? "s" : "")
                checkState: rl.chosen.length === 0 ? Qt.Unchecked
                          : rl.chosen.length === rl.items.length ? Qt.Checked : Qt.PartiallyChecked
                nextCheckState: () => rl.chosen.length === rl.items.length ? Qt.Unchecked : Qt.Checked
                onClicked: rl.chosen.length === rl.items.length ? rl.selected = ({}) : rl.selectAll(false)
            }
            PillButton {
                text: "Seulement les nouvelles"; implicitHeight: 28
                visible: rl.items.some(p => p.imported)
                Layout.alignment: OTheme.mobile ? Qt.AlignLeft : Qt.AlignRight
                onClicked: rl.selectAll(true)
            }
        }

        Repeater {
            model: rl.items
            delegate: ItemDelegate {
                id: rd
                required property var modelData
                readonly property bool isChecked: rl.selected[modelData.url] === true
                Layout.fillWidth: true
                implicitHeight: OTheme.mobile ? Math.max(54, mobileRowContent.implicitHeight + 14) : 42
                leftPadding: OTheme.mobile ? 6 : 12
                rightPadding: OTheme.mobile ? 6 : 12
                hoverEnabled: true
                onClicked: rl.setChecked(modelData.url, !isChecked)
                background: Rectangle { radius: 6; color: rd.isChecked ? OTheme.current : rd.hovered ? OTheme.panel2 : "transparent" }
                contentItem: Item {
                    implicitHeight: OTheme.mobile ? mobileRowContent.implicitHeight : desktopRowContent.implicitHeight

                    RowLayout {
                        id: desktopRowContent
                        visible: !OTheme.mobile
                        anchors.fill: parent
                        spacing: 10
                        OCheckBox { checked: rd.isChecked; onToggled: rl.setChecked(rd.modelData.url, checked) }
                        Text { text: rd.modelData.title; color: OTheme.text; font.pixelSize: 14; elide: Text.ElideRight; Layout.fillWidth: true }
                        Text {
                            visible: rd.modelData.imported === true
                            text: "Déjà importée"
                            color: OTheme.ok; font.pixelSize: 12
                        }
                        PillButton {
                            visible: rd.modelData.imported === true && rd.modelData.playlistId > 0
                            text: "Ouvrir"; implicitHeight: 26
                            onClicked: scroll.openPlaylist(rd.modelData.playlistId)
                        }
                        Text { visible: rd.modelData.count >= 0; text: rd.modelData.count + " titres"; color: OTheme.muted; font.pixelSize: 12 }
                    }

                    RowLayout {
                        id: mobileRowContent
                        visible: OTheme.mobile
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8
                        OCheckBox {
                            checked: rd.isChecked
                            Layout.alignment: Qt.AlignVCenter
                            onToggled: rl.setChecked(rd.modelData.url, checked)
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 2
                            Text {
                                text: rd.modelData.title
                                color: OTheme.text
                                font.pixelSize: 14
                                wrapMode: Text.WordWrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Text {
                                readonly property string cnt: rd.modelData.count >= 0 ? (rd.modelData.count + " titres") : ""
                                readonly property string imp: rd.modelData.imported === true ? "Déjà importée" : ""
                                visible: cnt !== "" || imp !== ""
                                text: (cnt !== "" && imp !== "") ? (cnt + " · " + imp) : (cnt + imp)
                                color: rd.modelData.imported === true ? OTheme.ok : OTheme.muted
                                font.pixelSize: 12
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }
                        PillButton {
                            visible: rd.modelData.imported === true && rd.modelData.playlistId > 0
                            text: "Ouvrir"
                            implicitHeight: 28
                            Layout.alignment: Qt.AlignVCenter
                            onClicked: scroll.openPlaylist(rd.modelData.playlistId)
                        }
                    }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.topMargin: 6; implicitHeight: 1; color: OTheme.border }

        OCheckBox {
            Layout.fillWidth: true
            Layout.topMargin: 4
            text: "Télécharger les morceaux en local (écoute hors ligne)"
            checked: rl.download
            onToggled: rl.download = checked
        }

        GridLayout {
            visible: !OTheme.mobile
            columns: 4
            Layout.fillWidth: true
            columnSpacing: 8
            Icon { iconName: "disk"; size: 14; color: OTheme.muted }
            Text {
                text: rl.folder === "" ? "Dossier : bibliothèque d'Orpheus (par défaut)"
                                       : "Dossier : " + backend.localPath(rl.folder) + " (un sous-dossier par playlist)"
                color: OTheme.muted; font.pixelSize: 13
                elide: Text.ElideMiddle
                Layout.fillWidth: true
            }
            PillButton { text: "Choisir un dossier…"; implicitHeight: 28; onClicked: folderDialog.open() }
            PillButton { text: "Par défaut"; implicitHeight: 28; visible: rl.folder !== ""; onClicked: rl.folder = "" }
        }

        ColumnLayout {
            visible: OTheme.mobile && !OTheme.ios
            Layout.fillWidth: true
            spacing: 8
            Text {
                text: rl.folder === "" ? "Dossier : bibliothèque d'Orpheus (par défaut)"
                                       : "Dossier : " + backend.localPath(rl.folder) + " (un sous-dossier par playlist)"
                color: OTheme.muted
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideMiddle
                Layout.fillWidth: true
            }
            Flow {
                Layout.fillWidth: true
                spacing: 8
                PillButton { text: "Choisir un dossier dans Music…"; implicitHeight: 32; onClicked: folderDialog.open() }
                PillButton { text: "Par défaut"; implicitHeight: 32; visible: rl.folder !== ""; onClicked: rl.folder = "" }
            }
        }

        FolderDialog {
            id: folderDialog
            title: "Dossier où ranger les playlists importées"
            currentFolder: backend.folderUrl(rl.folder === "" ? "" : backend.localPath(rl.folder))
            onAccepted: rl.folder = selectedFolder.toString()
        }

        GridLayout {
            columns: OTheme.mobile ? 1 : 2
            Layout.fillWidth: true
            Layout.topMargin: 4
            columnSpacing: 12
            rowSpacing: 8
            PillButton {
                Layout.fillWidth: OTheme.mobile
                text: rl.chosen.length > 1 ? "Importer les " + rl.chosen.length + " playlists"
                    : rl.chosen.length === 1 ? "Importer la playlist" : "Importer la sélection"
                primary: true
                enabled: rl.chosen.length > 0
                onClicked: {
                    backend.importSelection(rl.chosen.map(p => ({ url: p.url, title: p.title })), rl.download, rl.folder)
                    rl.selected = ({})
                }
            }
            Text {
                text: "Importées l'une après l'autre. Une playlist déjà importée est synchronisée (nouveaux morceaux, sans doublon)."
                color: OTheme.muted; font.pixelSize: 12; wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }
    }

    ColumnLayout {
        width: scroll.availableWidth
        spacing: 14
        WheelScroll { flickable: scroll.contentItem }

        ColumnLayout {
            spacing: 2
            Layout.fillWidth: true
            Text { visible: !OTheme.mobile; text: "Importer"; color: OTheme.text; font.pixelSize: 28; font.weight: Font.Bold }
            Text {
                text: "Les morceaux sont retrouvés sur YouTube, ajoutés au cache local et téléchargés."
                color: OTheme.muted; font.pixelSize: 14
                wrapMode: Text.WordWrap; Layout.fillWidth: true
            }
        }

        Card {
            title: "Fichiers locaux (Download & Music)"
            subtitle: "Détecte automatiquement vos fichiers audio (.mp3, .m4a, .flac, .opus…) dans Download et Music, sans déplacer ni supprimer vos fichiers."
            OCheckBox {
                Layout.fillWidth: true
                text: "Détecter automatiquement au démarrage"
                checked: backend.settingBool("local_auto_scan", true)
                onToggled: backend.setSetting("local_auto_scan", checked ? "true" : "false")
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                PillButton {
                    Layout.fillWidth: OTheme.mobile
                    text: backend.localScanning ? "Analyse…" : "Actualiser les fichiers locaux"
                    iconName: "sync"
                    primary: true
                    enabled: !backend.localScanning
                    onClicked: backend.scanLocalAudio(true)
                }
                Spinner { visible: backend.localScanning }
            }
        }

        Card {
            title: "Depuis un lien"
            subtitle: "Playlist YouTube / YouTube Music, ou playlist / album Spotify (les playlists publiques fonctionnent en entier, même sans compte)."
            GridLayout {
                columns: OTheme.mobile ? 1 : 2
                Layout.fillWidth: true
                columnSpacing: 10
                rowSpacing: 8
                TextField {
                    id: url
                    Layout.fillWidth: true
                    implicitHeight: 38
                    placeholderText: OTheme.mobile
                                     ? "Lien playlist Spotify ou YouTube…"
                                     : "https://open.spotify.com/playlist/…  ou  https://www.youtube.com/playlist?list=…"
                    placeholderTextColor: OTheme.muted
                    color: OTheme.text
                    selectByMouse: true
                    leftPadding: 14
                    rightPadding: 14
                    background: Rectangle { radius: 8; color: OTheme.panel2; border.color: url.activeFocus ? OTheme.accent : OTheme.border }
                    onAccepted: go()
                    function go() { if (text.trim() !== "") { backend.importUrl(text); text = "" } }
                }
                PillButton {
                    Layout.fillWidth: OTheme.mobile
                    text: "Importer"
                    primary: true
                    onClicked: url.go()
                }
            }
        }

        Card {
            title: "Playlist Spotify privée : coller les morceaux"
            subtitle: "Sans compte ni jeton : dans l'application Spotify pour ordinateur, ouvrez la playlist, cliquez sur un morceau, "
                      + "faites <b>Ctrl+A</b> puis <b>Ctrl+C</b>, et collez ici (<b>Ctrl+V</b>). Les liens de morceaux restent publics "
                      + "même quand la playlist est privée. Recoller avec le même nom met la playlist à jour."
            TextField {
                id: pastedName
                Layout.fillWidth: true
                implicitHeight: 38
                placeholderText: "Nom de la playlist (ex. Ma playlist Spotify)"
                placeholderTextColor: OTheme.muted
                color: OTheme.text
                selectByMouse: true
                leftPadding: 14
                rightPadding: 14
                background: Rectangle { radius: 8; color: OTheme.panel2; border.color: pastedName.activeFocus ? OTheme.accent : OTheme.border }
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: 110
                TextArea {
                    id: pasted
                    placeholderText: "https://open.spotify.com/track/…\nhttps://open.spotify.com/track/…"
                    placeholderTextColor: OTheme.muted
                    color: OTheme.text
                    selectByMouse: true
                    wrapMode: TextArea.WrapAnywhere
                    font.family: "monospace"
                    font.pixelSize: 12
                    background: Rectangle { radius: 8; color: OTheme.panel2; border.color: pasted.activeFocus ? OTheme.accent : OTheme.border }
                }
            }
            GridLayout {
                columns: OTheme.mobile ? 1 : 2
                Layout.fillWidth: true
                columnSpacing: 10
                rowSpacing: 8
                // Même motif que spotifyTrackIds() côté C++ (compte indicatif, doublons inclus).
                readonly property int found: (pasted.text.match(/track[:\/][A-Za-z0-9]{22}/g) || []).length
                Text {
                    text: parent.found > 0 ? parent.found + " lien(s) de morceau détecté(s)" : "Aucun lien détecté pour le moment"
                    color: OTheme.muted
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                PillButton {
                    Layout.fillWidth: OTheme.mobile
                    text: "Importer ces morceaux"; primary: true
                    enabled: parent.found > 0
                    onClicked: {
                        backend.importTrackLinks(pasted.text, pastedName.text)
                        pasted.text = ""
                    }
                }
            }
        }

        Card {
            visible: !OTheme.mobile  // cookies d'un navigateur d'ordinateur
            title: "Mon compte YouTube"
            subtitle: scroll.ytBrowser === ""
                      ? "Choisissez dans les paramètres le navigateur dans lequel vous êtes connecté à YouTube."
                      : "Vos playlists et titres « J'aime », lus via les cookies de " + scroll.ytBrowser + "."
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                PillButton {
                    text: scroll.ytBrowser === "" ? "Ouvrir les paramètres" : "Afficher mes playlists"
                    onClicked: scroll.ytBrowser === "" ? scroll.openSettings() : backend.loadRemote("youtube")
                }
                Spinner { visible: backend.remoteLoading }
            }
            RemoteList { items: backend.remoteYoutube }
        }

        Card {
            id: spotifyCard
            title: "Mon compte Spotify"
            readonly property bool connected: backend.spotifySession || backend.spotifyConnected
            subtitle: backend.spotifySession
                      ? "Connecté par " + (OTheme.mobile ? "votre session Spotify" : "la session de votre navigateur")
                        + " (compte gratuit accepté) : playlists privées et titres likés compris."
                      : backend.spotifyConnected
                        ? "Connecté" + (backend.spotifyUser ? " en tant que " + backend.spotifyUser : "") + " (application développeur)."
                        : "Connectez votre compte Spotify, <b>gratuit ou Premium</b>, dans les paramètres pour choisir parmi vos playlists, privées comprises, et vos titres likés."
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                PillButton {
                    Layout.fillWidth: OTheme.mobile
                    text: spotifyCard.connected ? "Afficher mes playlists" : "Ouvrir les paramètres"
                    onClicked: spotifyCard.connected ? backend.loadRemote("spotify") : scroll.openSettings()
                }
                Spinner { visible: backend.remoteLoading }
            }
            RemoteList { items: backend.remoteSpotify }
        }
        Text {
            visible: backend.remoteError !== ""
            text: backend.remoteError
            color: OTheme.err
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 8
            Text { text: "Imports"; color: OTheme.text; font.pixelSize: 17; font.weight: Font.DemiBold; Layout.fillWidth: true }
            PillButton { text: "Effacer l'historique"; implicitHeight: 30; visible: backend.jobs.length > 0; onClicked: backend.clearJobs() }
        }
        Text { visible: backend.jobs.length === 0; text: "Aucun import pour le moment."; color: OTheme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }

        Repeater {
            model: backend.jobs
            delegate: Rectangle {
                id: job
                required property var modelData
                readonly property real frac: modelData.status === "done" ? 1
                                             : modelData.total > 0 ? (modelData.done + modelData.failed) / modelData.total : 0
                readonly property string statusLine: ({ "pending": "En attente", "running": "En cours", "done": "Terminé", "error": "Erreur",
                                                        "interrupted": "Interrompu" })[modelData.status] + " · " + modelData.done + "/"
                                                     + modelData.total + " importés"
                                                     + (modelData.failed > 0 ? " · " + modelData.failed + " introuvables" : "")
                Layout.fillWidth: true
                implicitHeight: (OTheme.mobile ? jobMobileCol.implicitHeight : jobCol.implicitHeight) + 24
                radius: 8
                color: OTheme.panel

                RowLayout {
                    visible: !OTheme.mobile
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 16
                    ColumnLayout {
                        id: jobCol
                        Layout.fillWidth: true
                        spacing: 3
                        RowLayout {
                            spacing: 8
                            Icon { iconName: job.modelData.source === "spotify" ? "spotify" : "youtube"; size: 15; color: OTheme.muted }
                            Text { text: job.modelData.name; color: OTheme.text; font.pixelSize: 14; elide: Text.ElideRight; Layout.fillWidth: true }
                        }
                        Text {
                            text: job.statusLine
                            color: OTheme.muted
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Text {
                            visible: job.modelData.message !== ""
                            text: job.modelData.message
                            color: job.modelData.status === "error" ? OTheme.err : OTheme.muted
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                            maximumLineCount: 4
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                    Rectangle {
                        Layout.preferredWidth: 180
                        implicitHeight: 6
                        radius: 3
                        color: OTheme.panel2
                        Rectangle {
                            width: parent.width * job.frac
                            height: parent.height
                            radius: 3
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0; color: OTheme.accent }
                                GradientStop { position: 1; color: OTheme.accent2 }
                            }
                            Behavior on width { NumberAnimation { duration: 300 } }
                        }
                    }
                    PillButton {
                        visible: job.modelData.playlistId > 0
                        text: "Ouvrir"
                        implicitHeight: 30
                        onClicked: scroll.openPlaylist(job.modelData.playlistId)
                    }
                }

                ColumnLayout {
                    id: jobMobileCol
                    visible: OTheme.mobile
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 8
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Icon {
                            iconName: job.modelData.source === "spotify" ? "spotify" : "youtube"
                            size: 16
                            color: OTheme.muted
                            Layout.alignment: Qt.AlignVCenter
                        }
                        Text {
                            text: job.modelData.name
                            color: OTheme.text
                            font.pixelSize: 14
                            font.weight: Font.Medium
                            wrapMode: Text.WordWrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        PillButton {
                            visible: job.modelData.playlistId > 0
                            text: "Ouvrir"
                            implicitHeight: 28
                            Layout.alignment: Qt.AlignVCenter
                            onClicked: scroll.openPlaylist(job.modelData.playlistId)
                        }
                    }
                    Text {
                        text: job.statusLine
                        color: OTheme.muted
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    Text {
                        visible: job.modelData.message !== ""
                        text: job.modelData.message
                        color: job.modelData.status === "error" ? OTheme.err : OTheme.muted
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        maximumLineCount: 4
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 6
                        radius: 3
                        color: OTheme.panel2
                        Rectangle {
                            width: parent.width * job.frac
                            height: parent.height
                            radius: 3
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0; color: OTheme.accent }
                                GradientStop { position: 1; color: OTheme.accent2 }
                            }
                            Behavior on width { NumberAnimation { duration: 300 } }
                        }
                    }
                }
            }
        }
        Item { implicitHeight: 20 }
    }
}
