pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: tile
    required property var theme
    required property string title
    required property string subtitle
    property bool selected: false
    signal activated

    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    implicitHeight: face.implicitHeight + 20
    onClicked: tile.activated()

    background: Rectangle {
        radius: 3
        color: tile.selected ? tile.theme.selected : tile.hovered ? tile.theme.hover : tile.theme.field
        border.width: tile.visualFocus ? 2 : 1
        border.color: tile.visualFocus ? tile.theme.gold : tile.selected ? tile.theme.red : tile.theme.line

        Behavior on color {
            ColorAnimation {
                duration: 120
            }
        }
    }

    contentItem: RowLayout {
        id: face
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        anchors.topMargin: 10
        anchors.bottomMargin: 10
        spacing: 10

        Rectangle {
            Layout.alignment: Qt.AlignVCenter
            width: 16
            height: 16
            radius: 8
            color: "transparent"
            border.width: 1
            border.color: tile.selected ? tile.theme.redHover : tile.theme.muted

            Rectangle {
                anchors.centerIn: parent
                width: 8
                height: 8
                radius: 4
                color: tile.theme.redHover
                visible: tile.selected
            }
        }
        ColumnLayout {
            Layout.alignment: Qt.AlignVCenter
            Layout.fillWidth: true
            spacing: 2

            Text {
                Layout.fillWidth: true
                text: tile.title
                color: tile.theme.text
                font.pixelSize: 13
                font.weight: Font.DemiBold
                wrapMode: Text.WordWrap
            }
            Text {
                Layout.fillWidth: true
                text: tile.subtitle
                color: tile.theme.muted
                font.pixelSize: 11
                wrapMode: Text.WordWrap
            }
        }
    }

    Accessible.name: tile.title + ". " + tile.subtitle
    Accessible.description: tile.selected ? "Selected" : "Not selected"
}
