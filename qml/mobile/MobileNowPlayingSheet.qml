import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Lecteur plein écran Spotify mobile avec dégradé dynamique, swipe pochette et carte Paroles synchronisées.
Item {
    id: root
    property bool open: false
    property bool ready: false
    property real dragY: 0
    property bool dragging: false

    signal closed()
    signal openJam()
    signal openLyrics()
    signal openQueue()
    signal openTrackActions()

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
            dragY = 0
            closed()
        }
    }

    readonly property string contextLabel: {
        if (backend.jam.active)
            return backend.jam.name || "Jam"
        if (backend.playingPlaylistId > 0) {
            const hit = backend.playlists.find(p => p.id === backend.playingPlaylistId)
            if (hit)
                return hit.name
        }
        return "Orpheus"
    }

    anchors.fill: parent
    visible: open || slideT.y < height - 1

    transform: Translate {
        id: slideT
        y: root.open ? root.dragY : root.height
        Behavior on y {
            enabled: root.ready && !root.dragging
            NumberAnimation { duration: 240; easing.type: Easing.OutCubic }
        }
    }

    // Bloque les taps derrière le lecteur plein écran.
    MouseArea { anchors.fill: parent }

    // Fond dégradé dynamique teinté par la pochette.
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: backend.coverAccentColor }
            GradientStop { position: 0.55; color: Qt.darker(backend.coverAccentColor, 2.2) }
            GradientStop { position: 1.0; color: MobileTheme.bg }
        }
    }

    Flickable {
        id: scroll
        anchors.fill: parent
        contentWidth: width
        contentHeight: bodyCol.implicitHeight + 36 + backend.safeBottom
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        ColumnLayout {
            id: bodyCol
            width: scroll.width
            spacing: 18

            // Barre supérieure (glissement vertical pour fermer)
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 56
                Layout.topMargin: 8 + backend.safeTop

                MouseArea {
                    anchors.fill: parent
                    property real startY: 0
                    onPressed: (mouse) => { startY = mouse.y; root.dragging = true }
                    onPositionChanged: (mouse) => {
                        const dy = mouse.y - startY
                        root.dragY = dy > 0 ? dy : 0
                    }
                    onReleased: {
                        root.dragging = false
                        if (root.dragY > 90)
                            root.close()
                        else
                            root.dragY = 0
                    }
                    onCanceled: { root.dragging = false; root.dragY = 0 }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    spacing: 8

                    IconButton {
                        iconName: "chevron-down"
                        iconSize: 24
                        color: MobileTheme.text
                        implicitWidth: 44
                        implicitHeight: 44
                        onClicked: root.close()
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Text {
                            text: backend.jam.active ? "JAM EN COURS" : "EN LECTURE"
                            color: "#CCFFFFFF"
                            font.pixelSize: 10
                            font.letterSpacing: 1
                            font.weight: Font.Medium
                            horizontalAlignment: Text.AlignHCenter
                            Layout.fillWidth: true
                        }
                        Text {
                            text: root.contextLabel
                            color: MobileTheme.text
                            font.pixelSize: 13
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignHCenter
                            Layout.fillWidth: true
                        }
                    }

                    IconButton {
                        iconName: "more-vert"
                        iconSize: 22
                        color: MobileTheme.text
                        implicitWidth: 44
                        implicitHeight: 44
                        onClicked: root.openTrackActions()
                    }
                }
            }

            // Grande pochette carrée avec swipe piste suivante / précédente
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(scroll.width - 48, 340)
                Layout.topMargin: 12
                Layout.bottomMargin: 8

                MobileCoverArt {
                    id: bigCover
                    anchors.centerIn: parent
                    size: Math.min(scroll.width - 48, 340)
                    radius: 10
                    cover: backend.cover
                }

                MouseArea {
                    anchors.fill: bigCover
                    property real startX: 0
                    onPressed: (mouse) => { startX = mouse.x }
                    onReleased: (mouse) => {
                        const dx = mouse.x - startX
                        if (dx <= -56)
                            backend.next()
                        else if (dx >= 56)
                            backend.prev()
                    }
                }
            }

            // Titre, artiste, qualité et bouton +
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 24
                Layout.rightMargin: 20
                spacing: 12

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Text {
                        text: backend.hasTrack ? backend.title : "Rien en lecture"
                        color: MobileTheme.text
                        font.pixelSize: 21
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Icon {
                            visible: backend.source === "local"
                            iconName: "download-circle"
                            size: 15
                            color: MobileTheme.accent
                            Layout.alignment: Qt.AlignVCenter
                        }
                        Text {
                            text: backend.artist + (backend.album !== "" ? " • " + backend.album : "")
                            color: "#CCFFFFFF"
                            font.pixelSize: 15
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                            MouseArea {
                                anchors.fill: parent
                                enabled: backend.artist !== ""
                                onClicked: {
                                    const a = backend.artist
                                    root.close()
                                    backend.openArtist("", a, "")
                                }
                            }
                        }
                    }
                    Text {
                        visible: text !== ""
                        text: backend.jam.active ? "Jam · " + backend.jam.statusText
                              : backend.status !== "" ? backend.status + (backend.cacheProgress > 0 ? " " + Math.round(backend.cacheProgress) + " %" : "")
                              : ""
                        color: backend.jam.active ? MobileTheme.accent : "#D0D0D0"
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }

                IconButton {
                    iconName: "plus-circle"
                    iconSize: 26
                    color: MobileTheme.text
                    implicitWidth: 44
                    implicitHeight: 44
                    onClicked: root.openTrackActions()
                }
            }

            // Barre de progression interactive
            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 24
                Layout.rightMargin: 24
                spacing: 2

                Slider {
                    id: seek
                    Layout.fillWidth: true
                    from: 0
                    to: Math.max(1, backend.duration)
                    enabled: backend.source !== ""
                    leftPadding: 0
                    rightPadding: 0
                    Binding on value { value: backend.position; when: !seek.pressed }
                    onPressedChanged: if (!pressed) backend.seek(value)

                    background: Rectangle {
                        x: seek.leftPadding
                        y: seek.topPadding + seek.availableHeight / 2 - height / 2
                        width: seek.availableWidth
                        height: 4
                        radius: 2
                        color: "#44FFFFFF"
                        Rectangle {
                            width: seek.visualPosition * parent.width
                            height: parent.height
                            radius: 2
                            color: MobileTheme.text
                        }
                    }
                    handle: Rectangle {
                        x: seek.leftPadding + seek.visualPosition * (seek.availableWidth - width)
                        y: seek.topPadding + seek.availableHeight / 2 - height / 2
                        width: 12
                        height: 12
                        radius: 6
                        color: MobileTheme.text
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: MobileTheme.fmtTime(seek.pressed ? seek.value : backend.position)
                        color: "#CCFFFFFF"
                        font.pixelSize: 12
                    }
                    Item { Layout.fillWidth: true }
                    Text {
                        text: MobileTheme.fmtTime(backend.duration)
                        color: "#CCFFFFFF"
                        font.pixelSize: 12
                    }
                }
            }

            // Contrôles de lecture principaux (Aléatoire · Précédent · Play blanc 64 px · Suivant · Répéter)
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                spacing: 4

                // Aléatoire
                Item {
                    Layout.preferredWidth: 44
                    Layout.preferredHeight: 48
                    opacity: backend.jam.active ? 0.3 : 1.0
                    IconButton {
                        anchors.centerIn: parent
                        iconName: "shuffle"
                        iconSize: 22
                        color: backend.shuffle ? MobileTheme.accent : MobileTheme.text
                        enabled: !backend.jam.active
                        onClicked: backend.toggleShuffle()
                    }
                    Rectangle {
                        visible: backend.shuffle && !backend.jam.active
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 2
                        width: 4; height: 4; radius: 2
                        color: MobileTheme.accent
                    }
                }

                Item { Layout.fillWidth: true }

                IconButton {
                    iconName: "prev"
                    iconSize: 30
                    color: MobileTheme.text
                    implicitWidth: 52
                    implicitHeight: 52
                    onClicked: backend.prev()
                }

                Item { Layout.fillWidth: true }

                AbstractButton {
                    id: mainPlayBtn
                    Layout.preferredWidth: 64
                    Layout.preferredHeight: 64
                    focusPolicy: Qt.NoFocus
                    onClicked: backend.togglePlay()
                    background: Rectangle {
                        radius: 32
                        color: mainPlayBtn.down ? "#E0E0E0" : MobileTheme.text
                    }
                    contentItem: Item {
                        Icon {
                            anchors.centerIn: parent
                            visible: !backend.loading
                            iconName: backend.paused ? "play" : "pause"
                            size: 26
                            color: MobileTheme.accentText
                        }
                        Icon {
                            id: bigSpin
                            anchors.centerIn: parent
                            visible: backend.loading
                            iconName: "loader"
                            size: 26
                            color: MobileTheme.accentText
                            RotationAnimator on rotation {
                                running: bigSpin.visible
                                from: 0; to: 360; duration: 900; loops: Animation.Infinite
                            }
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                IconButton {
                    iconName: "next"
                    iconSize: 30
                    color: MobileTheme.text
                    implicitWidth: 52
                    implicitHeight: 52
                    onClicked: backend.next()
                }

                Item { Layout.fillWidth: true }

                // Répéter
                Item {
                    Layout.preferredWidth: 44
                    Layout.preferredHeight: 48
                    opacity: backend.jam.active ? 0.3 : 1.0
                    IconButton {
                        anchors.centerIn: parent
                        iconName: backend.repeat === 2 ? "repeat-one" : "repeat"
                        iconSize: 22
                        color: backend.repeat !== 0 ? MobileTheme.accent : MobileTheme.text
                        enabled: !backend.jam.active
                        onClicked: backend.cycleRepeat()
                    }
                    Rectangle {
                        visible: backend.repeat !== 0 && !backend.jam.active
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 2
                        width: 4; height: 4; radius: 2
                        color: MobileTheme.accent
                    }
                }
            }

            // Barre utilitaire (Sortie audio · Jam · Veille/Vitesse · Paroles · File d'attente)
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 20
                Layout.rightMargin: 20

                IconButton {
                    iconName: "headphones"
                    iconSize: 21
                    color: {
                        const name = (backend.currentAudioOutputName || "").toLowerCase()
                        return (name !== "" && name.indexOf("haut-parleur") < 0 && name.indexOf("speaker") < 0)
                               ? MobileTheme.accent : MobileTheme.text
                    }
                    implicitWidth: 44
                    implicitHeight: 44
                    onClicked: {
                        if (OTheme.ios) {
                            backend.openAudioOutputPicker()
                        } else {
                            backend.refreshAudioOutputs()
                            outputSheet.show()
                        }
                    }
                }
                Item { Layout.fillWidth: true }
                IconButton {
                    iconName: "devices"
                    iconSize: 21
                    color: backend.jam.active ? MobileTheme.accent : MobileTheme.text
                    implicitWidth: 44
                    implicitHeight: 44
                    onClicked: { root.close(); root.openJam() }
                }
                Item { Layout.fillWidth: true }
                IconButton {
                    iconName: "moon"
                    iconSize: 20
                    color: (backend.sleepTimerRemaining > 0 || backend.sleepAfterTrack || Math.abs(backend.playbackSpeed - 1.0) > 0.01)
                           ? MobileTheme.accent : MobileTheme.text
                    implicitWidth: 44
                    implicitHeight: 44
                    onClicked: timerSheet.show()
                }
                Item { Layout.fillWidth: true }
                IconButton {
                    iconName: "lyrics"
                    iconSize: 21
                    color: backend.lyricsStatus === "synced" || backend.lyricsStatus === "plain" ? MobileTheme.accent : MobileTheme.text
                    implicitWidth: 44
                    implicitHeight: 44
                    onClicked: { root.close(); root.openLyrics() }
                }
                Item { Layout.fillWidth: true }
                IconButton {
                    iconName: "queue"
                    iconSize: 21
                    color: MobileTheme.text
                    implicitWidth: 44
                    implicitHeight: 44
                    onClicked: { root.close(); root.openQueue() }
                }
            }

            // Indicateur compact de la sortie audio active / minuteur
            Text {
                visible: backend.currentAudioOutputName !== "" || backend.sleepTimerRemaining > 0 || backend.sleepAfterTrack
                Layout.fillWidth: true
                Layout.leftMargin: 24
                Layout.rightMargin: 24
                Layout.topMargin: -10
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                color: "#CCFFFFFF"
                font.pixelSize: 12
                text: {
                    const parts = []
                    if (backend.currentAudioOutputName !== "")
                        parts.push("Sortie : " + backend.currentAudioOutputName)
                    if (backend.sleepAfterTrack)
                        parts.push("Veille : fin du morceau")
                    else if (backend.sleepTimerRemaining > 0)
                        parts.push("Veille : " + Math.ceil(backend.sleepTimerRemaining / 60) + " min")
                    return parts.join(" · ")
                }
            }

            // Carte Paroles synchronisées (sous les contrôles, comme Spotify mobile)
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.topMargin: 8
                implicitHeight: lyricsCol.implicitHeight + 32
                radius: 14
                color: Qt.lighter(backend.coverAccentColor, 1.38)

                ColumnLayout {
                    id: lyricsCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            text: "Paroles"
                            color: MobileTheme.text
                            font.pixelSize: 16
                            font.weight: Font.Bold
                            Layout.fillWidth: true
                        }
                        Rectangle {
                            color: "#33000000"
                            radius: 14
                            implicitWidth: expandLbl.implicitWidth + 20
                            implicitHeight: 28
                            Text {
                                id: expandLbl
                                anchors.centerIn: parent
                                text: "Agrandir"
                                color: MobileTheme.text
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: { root.close(); root.openLyrics() }
                            }
                        }
                    }

                    // Paroles synchronisées (fenêtre autour de la ligne active)
                    ColumnLayout {
                        visible: backend.lyricsStatus === "synced"
                        Layout.fillWidth: true
                        spacing: 10
                        readonly property int curIdx: Math.max(0, backend.lyricsIndex)
                        readonly property int winStart: Math.max(0, curIdx - 1)
                        readonly property var visibleLines: {
                            const all = backend.lyricsLines || []
                            const out = []
                            for (let i = winStart; i < Math.min(all.length, winStart + 5); ++i)
                                out.push({ idx: i, text: all[i].text, time: all[i].time })
                            return out
                        }
                        Repeater {
                            model: parent.visibleLines
                            delegate: Text {
                                required property var modelData
                                readonly property bool active: modelData.idx === backend.lyricsIndex
                                text: modelData.text !== "" ? modelData.text : "♪"
                                color: active ? MobileTheme.text : "#AAFFFFFF"
                                font.pixelSize: active ? 19 : 16
                                font.weight: Font.Bold
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: backend.seek(modelData.time)
                                }
                            }
                        }
                    }

                    // Paroles non synchronisées (extrait)
                    Text {
                        visible: backend.lyricsStatus === "plain"
                        text: {
                            const lines = (backend.lyricsPlain || "").split("\n")
                            return lines.slice(0, 8).join("\n")
                        }
                        color: "#EEFFFFFF"
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        lineHeight: 1.3
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    RowLayout {
                        visible: backend.lyricsStatus === "loading"
                        spacing: 10
                        Spinner { size: 16 }
                        Text { text: "Chargement des paroles…"; color: "#CCFFFFFF"; font.pixelSize: 14 }
                    }

                    Text {
                        visible: backend.lyricsStatus !== "synced" && backend.lyricsStatus !== "plain" && backend.lyricsStatus !== "loading"
                        text: backend.lyricsStatus === "instrumental"
                              ? "Morceau instrumental."
                              : "Paroles indisponibles pour ce morceau."
                        color: "#BBFFFFFF"
                        font.pixelSize: 14
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }
            }
        }
    }

    // Feuille de sélection de sortie audio (Android)
    MobileBottomSheet {
        id: outputSheet
        z: 10
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8
            Text {
                text: "Sortie audio"
                color: MobileTheme.text
                font.pixelSize: 18
                font.weight: Font.Bold
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                Layout.bottomMargin: 4
            }
            Repeater {
                model: backend.audioDevices
                delegate: ItemDelegate {
                    required property var modelData
                    readonly property bool selected: backend.currentAudioDevice === modelData.id
                    Layout.fillWidth: true
                    implicitHeight: 52
                    onClicked: {
                        backend.selectAudioDevice(modelData.id)
                        outputSheet.close()
                    }
                    background: Rectangle { color: parent.down ? "#1AFFFFFF" : "transparent" }
                    contentItem: RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 20
                        anchors.rightMargin: 20
                        spacing: 12
                        Icon {
                            iconName: "headphones"
                            size: 20
                            color: selected ? MobileTheme.accent : MobileTheme.textSecondary
                        }
                        Text {
                            text: modelData.name
                            color: selected ? MobileTheme.accent : MobileTheme.text
                            font.pixelSize: 15
                            font.weight: selected ? Font.DemiBold : Font.Normal
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                }
            }
        }
    }

    // Feuille Minuteur de veille & Vitesse de lecture
    MobileBottomSheet {
        id: timerSheet
        z: 10
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8
            Text {
                text: "Minuteur de veille"
                color: MobileTheme.text
                font.pixelSize: 18
                font.weight: Font.Bold
                Layout.leftMargin: 20
                Layout.rightMargin: 20
            }
            Flow {
                Layout.fillWidth: true
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                spacing: 8
                Repeater {
                    model: [
                        { mins: 0, label: "Désactivé" },
                        { mins: -1, label: "Fin du morceau" },
                        { mins: 15, label: "15 min" },
                        { mins: 30, label: "30 min" },
                        { mins: 45, label: "45 min" },
                        { mins: 60, label: "60 min" }
                    ]
                    delegate: PillButton {
                        required property var modelData
                        text: modelData.label
                        implicitHeight: 34
                        checked: (modelData.mins === -1 && backend.sleepAfterTrack)
                                 || (modelData.mins === 0 && !backend.sleepAfterTrack && backend.sleepTimerRemaining === 0)
                                 || (modelData.mins > 0 && Math.abs(Math.ceil(backend.sleepTimerRemaining / 60) - modelData.mins) === 0 && backend.sleepTimerRemaining > 0)
                        onClicked: {
                            backend.setSleepTimer(modelData.mins)
                            timerSheet.close()
                        }
                    }
                }
            }
            Text {
                text: "Vitesse de lecture"
                color: MobileTheme.text
                font.pixelSize: 18
                font.weight: Font.Bold
                Layout.topMargin: 12
                Layout.leftMargin: 20
                Layout.rightMargin: 20
            }
            Flow {
                Layout.fillWidth: true
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                Layout.bottomMargin: 8
                spacing: 8
                Repeater {
                    model: [0.75, 1.0, 1.25, 1.5, 2.0]
                    delegate: PillButton {
                        required property real modelData
                        text: modelData.toFixed(modelData === Math.floor(modelData) ? 0 : 2) + "×"
                        implicitHeight: 34
                        checked: Math.abs(backend.playbackSpeed - modelData) < 0.02
                        onClicked: backend.setPlaybackSpeed(modelData)
                    }
                }
            }
        }
    }
}
