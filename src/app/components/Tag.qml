import QtQuick
import QtQuick.Controls

Rectangle {
    id: tag
    property string text
    property string tooltipText: ""
    property color ink: theme.muted
    Theme {
        id: theme
    }
    implicitWidth: tagLabel.implicitWidth + 14
    implicitHeight: 24
    radius: 3
    color: "transparent"
    border.color: theme.line
    Text {
        id: tagLabel
        anchors.centerIn: parent
        text: tag.text
        color: tag.ink
        font.pixelSize: 11
        font.weight: Font.DemiBold
    }
    MouseArea {
        id: tagHover
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.NoButton
    }
    ToolTip {
        visible: tagHover.containsMouse && tag.tooltipText.length > 0
        text: tag.tooltipText
        delay: 350
        padding: 9
        contentItem: Label {
            text: tag.tooltipText
            color: theme.text
            font.pixelSize: 12
            wrapMode: Text.Wrap
            maximumLineCount: 8
        }
        background: Rectangle {
            color: theme.panel
            border.color: theme.line
            radius: 3
        }
    }
}
