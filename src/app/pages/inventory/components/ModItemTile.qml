pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: tile
    required property var mod
    required property int index
    required property var theme
    property bool selected: false
    property bool shown: true
    signal activated(int index)
    width: parent ? parent.width : implicitWidth
    height: shown ? 88 : 0
    visible: shown
    hoverEnabled: true
    onClicked: tile.activated(index)
    background: Rectangle {
        color: tile.selected ? tile.theme.selected : tile.hovered ? tile.theme.field : "transparent"
        border.width: tile.visualFocus ? 1 : 0
        border.color: tile.theme.gold
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: tile.theme.line
            opacity: 0.45
        }
    }
    contentItem: ColumnLayout {
        anchors.fill: parent
        anchors.margins: 22
        spacing: 6
        RowLayout {
            Layout.fillWidth: true
            Text {
                text: tile.mod.name
                color: tile.theme.text
                font.pixelSize: 14
                font.weight: Font.DemiBold
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
            Text {
                text: tile.mod.type
                color: tile.selected ? "#eea39a" : tile.theme.muted
                font.pixelSize: 10
                font.weight: Font.Bold
            }
        }
        Caption {
            text: tile.mod.type === "ASI" ? "ASI plugin · inferred" : "LML folder · inferred"
            Layout.fillWidth: true
            maximumLineCount: 1
            elide: Text.ElideRight
        }
    }
    Accessible.name: tile.mod.name + ", " + tile.mod.type
}
