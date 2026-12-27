pragma Singleton
import QtQuick

// Tokens Spotify mobile fidèles aux captures de référence (Xiaomi 1220x2712 @ 520 dpi ≈ 375x834 dp).
QtObject {
    // Palette
    readonly property color bg: "#121212"
    readonly property color bgDeep: "#000000"
    readonly property color surface: "#282828"
    readonly property color surfaceElevated: "#1E1E1E"
    readonly property color surfacePressed: "#333333"
    readonly property color pill: "#2A2A2A"
    readonly property color sheetBg: "#1F1F1F"
    readonly property color sheetIconBg: "#3F3F3F"
    readonly property color accent: "#1ED760"
    readonly property color accentPressed: "#19B24F"
    readonly property color accentText: "#000000"
    readonly property color text: "#FFFFFF"
    readonly property color textSecondary: "#B3B3B3"
    readonly property color textMuted: "#7A7A7A"
    readonly property color divider: "#2A2A2A"
    readonly property color warn: "#FBBF24"
    readonly property color err: "#F87171"

    // Dégradé « Cache local » inspiré de « Titres likés ».
    readonly property color cacheTileStart: "#450AF5"
    readonly property color cacheTileMid: "#8E8EE5"
    readonly property color cacheTileEnd: "#C4EFD9"
    readonly property color cacheHeaderTop: "#273C99"
    readonly property color cacheHeaderMid: "#1B234A"
    readonly property color defaultAccent: "#28303A"

    // Dimensions (dp/px logiques)
    readonly property int navBarHeight: 56
    readonly property int miniPlayerHeight: 56
    readonly property int miniPlayerGap: 6
    readonly property int screenPad: 16
    readonly property int chipHeight: 32

    function bottomInset(hasTrack, safeBottom) {
        const sb = safeBottom || 0
        return navBarHeight + sb + (hasTrack ? miniPlayerHeight + miniPlayerGap + 12 : 12)
    }

    function fmtTime(seconds) {
        if (!(seconds > 0)) return "0:00"
        const s = Math.floor(seconds)
        const m = Math.floor(s / 60)
        const sec = s % 60
        return m + ":" + (sec < 10 ? "0" : "") + sec
    }
}
