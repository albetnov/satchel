import QtQuick
import QtQuick.Controls

Button {
    id: control
    property bool primary: false
    property bool quiet: false
    Theme {
        id: theme
    }
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    font.pixelSize: 13
    leftPadding: 16
    rightPadding: 16
    implicitHeight: 36
    contentItem: Text {
        text: control.text
        font: control.font
        color: control.enabled ? theme.text : theme.muted
        opacity: control.enabled ? 1 : 0.5
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: 3
        color: control.primary ? (control.down ? "#982e2b" : control.hovered ? theme.redHover : theme.red) : control.hovered ? theme.hover : control.quiet ? "transparent" : theme.field
        opacity: control.enabled ? 1 : 0.45
        border.width: control.visualFocus ? 2 : control.quiet || control.primary ? 0 : 1
        border.color: control.visualFocus ? theme.gold : theme.line
        Behavior on color {
            ColorAnimation {
                duration: 120
            }
        }
    }
    Accessible.name: text
}
