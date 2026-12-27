import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Feuille Playlist collaborative : créer / rejoindre (mode "create") ou inviter / synchroniser (mode "manage").
MobileBottomSheet {
    id: root
    showHandle: true
    bottomOffset: MobileTheme.bottomInset(backend.hasTrack, backend.safeBottom)
    sideMargin: 10
    cardRadius: 22
    fillBottom: false

    property string mode: "create"     // "create" | "manage"
    property string createTab: "new"   // "new" | "join"
    property var playlistObj: ({})

    signal openSettings()

    function openCreate(initialTab) {
        mode = "create"
        createTab = initialTab || "new"
        nameField.text = ""
        inviteField.text = ""
        pseudoField.text = backend.collab.displayName
        show()
    }

    function openManage(pl) {
        mode = "manage"
        playlistObj = pl || ({})
        show()
    }

    ColumnLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 18
        Layout.rightMargin: 18
        Layout.bottomMargin: 8
        spacing: 12

        // En-tête
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Rectangle {
                Layout.preferredWidth: 40
                Layout.preferredHeight: 40
                radius: 20
                color: "#1E3A28"
                Icon { anchors.centerIn: parent; iconName: "users"; size: 20; color: MobileTheme.accent }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                Text {
                    text: root.mode === "manage" ? (root.playlistObj.name || "Playlist collaborative") : "Playlist collaborative"
                    color: MobileTheme.text
                    font.pixelSize: 17
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Text {
                    text: root.mode === "manage"
                          ? ("Synchronisée · v" + (root.playlistObj.collabVersion || 1))
                          : "Créez ou rejoignez une playlist avec vos proches"
                    color: MobileTheme.textSecondary
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }
        }

        // ---------- MODE CRÉER / REJOINDRE ----------
        ColumnLayout {
            visible: root.mode === "create"
            Layout.fillWidth: true
            spacing: 12

            // Sélecteur Créer | Rejoindre
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Repeater {
                    model: [{ key: "new", label: "Créer" }, { key: "join", label: "Rejoindre" }]
                    delegate: AbstractButton {
                        id: segBtn
                        required property var modelData
                        readonly property bool active: root.createTab === modelData.key
                        Layout.fillWidth: true
                        Layout.preferredHeight: 36
                        focusPolicy: Qt.NoFocus
                        onClicked: root.createTab = modelData.key
                        background: Rectangle {
                            radius: 18
                            color: segBtn.active ? MobileTheme.accent : (segBtn.down ? MobileTheme.surfacePressed : MobileTheme.pill)
                        }
                        contentItem: Text {
                            text: segBtn.modelData.label
                            color: segBtn.active ? MobileTheme.accentText : MobileTheme.text
                            font.pixelSize: 13
                            font.weight: segBtn.active ? Font.Bold : Font.Medium
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }

            // Avertissement relais non configuré (masqué en mode Rejoindre si l'URL contient le relais)
            Rectangle {
                visible: backend.collab.relayUrl === "" && root.createTab === "new"
                Layout.fillWidth: true
                implicitHeight: warnCol.implicitHeight + 20
                radius: 10
                color: "#2E2514"
                border.color: "#80F5A524"
                border.width: 1
                ColumnLayout {
                    id: warnCol
                    anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 12 }
                    spacing: 8
                    Text {
                        text: "Relais non configuré : déployez le Worker Cloudflare gratuit (dossier server/collab-worker) puis renseignez son URL dans Paramètres."
                        color: "#F5C97B"
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    PillButton {
                        text: "Configurer le relais"
                        iconName: "settings"
                        implicitHeight: 32
                        Layout.fillWidth: true
                        onClicked: { root.close(); root.openSettings() }
                    }
                }
            }

            // Pseudo affiché ("Ajouté par ...")
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { text: "Votre pseudo"; color: MobileTheme.textSecondary; font.pixelSize: 12 }
                TextField {
                    id: pseudoField
                    Layout.fillWidth: true
                    implicitHeight: 40
                    color: MobileTheme.text
                    placeholderText: "Ex. Tristan"
                    placeholderTextColor: MobileTheme.textMuted
                    selectByMouse: true
                    leftPadding: 14
                    rightPadding: 14
                    onEditingFinished: backend.collab.displayName = text
                    background: Rectangle {
                        radius: 8
                        color: MobileTheme.surface
                        border.color: pseudoField.activeFocus ? MobileTheme.accent : "#2FFFFFFF"
                    }
                }
            }

            // Onglet Créer
            ColumnLayout {
                visible: root.createTab === "new"
                Layout.fillWidth: true
                spacing: 10
                TextField {
                    id: nameField
                    Layout.fillWidth: true
                    implicitHeight: 42
                    placeholderText: "Nom de la playlist (ex. Roadtrip été)"
                    placeholderTextColor: MobileTheme.textMuted
                    color: MobileTheme.text
                    selectByMouse: true
                    leftPadding: 14
                    rightPadding: 14
                    onAccepted: createBtn.clicked()
                    background: Rectangle {
                        radius: 8
                        color: MobileTheme.surface
                        border.color: nameField.activeFocus ? MobileTheme.accent : "#2FFFFFFF"
                    }
                }
                PillButton {
                    id: createBtn
                    Layout.fillWidth: true
                    implicitHeight: 42
                    primary: true
                    iconName: "users"
                    text: backend.collab.busy ? "Création…" : "Créer la playlist collaborative"
                    enabled: !backend.collab.busy && nameField.text.trim() !== ""
                    onClicked: {
                        if (pseudoField.text.trim() !== "")
                            backend.collab.displayName = pseudoField.text.trim()
                        backend.collab.createCollaborative(nameField.text)
                        root.close()
                    }
                }
            }

            // Onglet Rejoindre
            ColumnLayout {
                visible: root.createTab === "join"
                Layout.fillWidth: true
                spacing: 10
                TextField {
                    id: inviteField
                    Layout.fillWidth: true
                    implicitHeight: 42
                    placeholderText: "Lien d'invitation ou code orpheus://collab…"
                    placeholderTextColor: MobileTheme.textMuted
                    color: MobileTheme.text
                    selectByMouse: true
                    leftPadding: 14
                    rightPadding: 14
                    onAccepted: joinBtn.clicked()
                    background: Rectangle {
                        radius: 8
                        color: MobileTheme.surface
                        border.color: inviteField.activeFocus ? MobileTheme.accent : "#2FFFFFFF"
                    }
                }
                PillButton {
                    id: joinBtn
                    Layout.fillWidth: true
                    implicitHeight: 42
                    primary: true
                    iconName: "link"
                    text: backend.collab.busy ? "Connexion…" : "Rejoindre"
                    enabled: !backend.collab.busy && inviteField.text.trim() !== ""
                    onClicked: {
                        if (pseudoField.text.trim() !== "")
                            backend.collab.displayName = pseudoField.text.trim()
                        backend.collab.joinByInvite(inviteField.text)
                        root.close()
                    }
                }
            }
        }

        // ---------- MODE GÉRER / INVITER ----------
        ColumnLayout {
            visible: root.mode === "manage"
            Layout.fillWidth: true
            spacing: 12

            // Participants
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                Text {
                    readonly property int mc: (root.playlistObj.collabMembers || []).length
                    text: "Participants (" + mc + ")"
                    color: MobileTheme.textSecondary
                    font.pixelSize: 12
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 6
                    Repeater {
                        model: root.playlistObj.collabMembers || []
                        delegate: Rectangle {
                            required property string modelData
                            implicitHeight: 28
                            implicitWidth: mRow.implicitWidth + 16
                            radius: 14
                            color: MobileTheme.pill
                            RowLayout {
                                id: mRow
                                anchors.centerIn: parent
                                spacing: 6
                                Rectangle {
                                    width: 18
                                    height: 18
                                    radius: 9
                                    color: MobileTheme.accent
                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.charAt(0).toUpperCase()
                                        color: MobileTheme.accentText
                                        font.pixelSize: 10
                                        font.weight: Font.Bold
                                    }
                                }
                                Text {
                                    text: modelData
                                    color: MobileTheme.text
                                    font.pixelSize: 12
                                    font.weight: Font.Medium
                                }
                            }
                        }
                    }
                }
            }

            // Aperçu du lien
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: linkText.implicitHeight + 16
                radius: 8
                color: MobileTheme.surface
                border.color: "#22FFFFFF"
                border.width: 1
                Text {
                    id: linkText
                    anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 10 }
                    text: (root.playlistObj.id > 0) ? backend.collab.inviteUrl(root.playlistObj.id) : ""
                    color: MobileTheme.textSecondary
                    font.pixelSize: 12
                    elide: Text.ElideMiddle
                }
            }

            PillButton {
                Layout.fillWidth: true
                implicitHeight: 42
                primary: true
                iconName: "share"
                text: "Partager le lien d'invitation"
                onClicked: backend.collab.shareInvite(root.playlistObj.id)
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                PillButton {
                    Layout.fillWidth: true
                    implicitHeight: 38
                    iconName: "link"
                    text: "Copier le lien"
                    onClicked: backend.collab.copyInvite(root.playlistObj.id)
                }
                PillButton {
                    Layout.fillWidth: true
                    implicitHeight: 38
                    iconName: "sync"
                    text: "Synchroniser"
                    onClicked: backend.collab.syncPlaylist(root.playlistObj.id, true)
                }
            }
        }
    }
}
