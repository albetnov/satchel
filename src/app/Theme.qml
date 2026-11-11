import QtQuick

QtObject {
    readonly property color background: "#171716"
    readonly property color rail: "#121211"
    readonly property color panel: "#1d1d1b"
    readonly property color field: "#242421"
    readonly property color hover: "#30302b"
    readonly property color line: "#393933"
    readonly property color text: "#eee9df"
    readonly property color muted: "#b8b3a8"
    readonly property color red: "#bd3935"
    readonly property color redHover: "#d34741"
    readonly property color selected: "#3b2522"
    readonly property color gold: "#d6b477"
    readonly property color green: "#a9c59d"
    readonly property string heading: "Fira Sans Condensed"
    readonly property string mono: Qt.platform.os === "windows" ? "Consolas" : "monospace"
}
