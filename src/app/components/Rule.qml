import QtQuick
import QtQuick.Layouts

Rectangle {
    Theme {
        id: theme
    }
    Layout.fillWidth: true
    implicitHeight: 1
    color: theme.line
}
