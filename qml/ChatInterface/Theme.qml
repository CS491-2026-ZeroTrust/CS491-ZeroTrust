import QtQuick

QtObject {
    property bool dark: true

    readonly property color bg: dark ? "#1b1e23" : "#f3f4f6"
    readonly property color fg: dark ? "#dfe3e8" : "#1b1e23"
    readonly property color mute: dark ? "#8f98a0" : "#5e6773"
    readonly property color line: dark ? "#31363f" : "#cfd5dd"
    readonly property color side: dark ? "#23272e" : "#e7eaef"
    readonly property color surface: dark ? "#2a2f38" : "#ffffff"
    readonly property color acc: dark ? "#1a9fff" : "#1976d2"
    readonly property color accHover: dark ? "#3db0ff" : "#1565c0"
    readonly property color onAccent: "#ffffff"
    readonly property color sel: dark ? "#2d3542" : "#dce6f2"
    readonly property color hover: dark ? "#2b303a" : "#dde2e9"
    readonly property color live: "#4caf50"
    readonly property color off: "#7c858f"
    readonly property color warn: dark ? "#e0a030" : "#c77c00"
    readonly property color danger: dark ? "#ef5350" : "#d32f2f"
    readonly property color veil: "#80000000"

    readonly property string monoFamily: "monospace"

    function shortHash(uid) {
        if (!uid)
            return ""
        const s = String(uid)
        return s.length > 8 ? s.slice(0, 8) + "…" : s
    }
}
