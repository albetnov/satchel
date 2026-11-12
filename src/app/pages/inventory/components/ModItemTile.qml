pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: tile
    required property var mod
    required property var theme
    property bool selected: false
    property bool shown: true
    property bool toggleEnabled: true
    readonly property string statusLabel: {
        if (tile.mod.state === "enabled")
            return "Enabled";
        if (tile.mod.state === "disabled")
            return "Disabled";
        if (tile.mod.state === "unlisted")
            return "Unlisted";
        return "Unknown";
    }
    readonly property color statusInk: tile.mod.state === "enabled" ? tile.theme.green : tile.mod.state === "unlisted" || tile.mod.state === "unknown" ? tile.theme.gold : tile.theme.muted
    signal activated(string modKey)
    signal toggleRequested(string modKey, bool enabled)

    width: parent ? parent.width : implicitWidth
    height: shown ? 88 : 0
    visible: shown

    Rectangle {
        anchors.fill: parent
        color: tile.selected ? tile.theme.selected : (selectButton.hovered || toggleButton.hovered) ? tile.theme.field : "transparent"
        border.width: selectButton.visualFocus ? 1 : 0
        border.color: tile.theme.gold

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: tile.theme.line
            opacity: 0.45
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 8

        Button {
            id: selectButton
            Layout.fillWidth: true
            Layout.fillHeight: true
            hoverEnabled: true
            focusPolicy: Qt.StrongFocus
            onClicked: tile.activated(tile.mod.key)
            background: Item {}
            contentItem: ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 22
                anchors.rightMargin: 2
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: tile.mod.name
                        color: tile.mod.state === "disabled" ? tile.theme.muted : tile.theme.text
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
                Text {
                    text: tile.mod.type === "ASI" ? "ASI plugin · inferred" : "LML folder · inferred"
                    color: tile.theme.muted
                    font.pixelSize: 12
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }
            }
            Accessible.name: tile.mod.name + ", " + tile.mod.type + ", " + tile.statusLabel
        }

        ColumnLayout {
            Layout.preferredWidth: 76
            Layout.rightMargin: 14
            spacing: 4

            Text {
                text: tile.statusLabel
                color: tile.statusInk
                font.pixelSize: 11
                font.weight: Font.DemiBold
                horizontalAlignment: Text.AlignHCenter
                Layout.fillWidth: true
            }

            ActionButton {
                id: toggleButton
                visible: tile.mod.canToggle
                enabled: tile.toggleEnabled && visible
                text: tile.mod.enabled ? "Disable" : "Enable"
                quiet: true
                implicitHeight: 28
                leftPadding: 8
                rightPadding: 8
                onClicked: tile.toggleRequested(tile.mod.key, !tile.mod.enabled)
                Accessible.name: (tile.mod.enabled ? "Disable " : "Enable ") + tile.mod.name
            }

            Text {
                visible: !tile.mod.canToggle
                text: "Fix list"
                color: tile.theme.muted
                font.pixelSize: 10
                horizontalAlignment: Text.AlignHCenter
                Layout.fillWidth: true
                Accessible.name: tile.mod.toggleHint || "This LML entry needs attention before it can be toggled."
            }
        }
    }
}
