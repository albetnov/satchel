import QtQuick
import QtQuick.Controls

TextField {
    Theme {
        id: theme
    }
    color: theme.text
    placeholderTextColor: theme.muted
    selectByMouse: true
    font.pixelSize: 13
    leftPadding: 12
    implicitHeight: 38
    background: Rectangle {
        radius: 3
        color: theme.field
        border.color: parent.activeFocus ? theme.gold : theme.line
    }
}
