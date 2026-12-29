pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: tile
    required property var mod
    required property var theme
    property bool selected: false
    property bool shown: true
    signal activated(string modKey)

    width: parent ? parent.width : implicitWidth
    height: shown ? 88 : 0
    visible: shown
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    leftPadding: 22
    rightPadding: 22
    topPadding: 0
    bottomPadding: 0
    onClicked: tile.activated(tile.mod.key)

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
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            spacing: 7
            Text {
                text: tile.mod.name
                color: tile.mod.state === "disabled" ? tile.theme.muted : tile.theme.text
                font.pixelSize: 14
                font.weight: Font.DemiBold
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                elide: Text.ElideRight
            }
            Tag {
                visible: tile.mod.type === "Plugin" || (tile.mod.modifiedByPlugins || []).length > 0
                text: "PLUGIN"
                ink: tile.mod.type === "Plugin" ? tile.theme.gold : (tile.selected ? "#eea39a" : tile.theme.muted)
            }
            Text {
                visible: tile.mod.type !== "Plugin"
                text: tile.mod.type === "Mixed" ? tile.mod.bundleLabel || "ASI + LML" : tile.mod.type
                color: tile.selected ? "#eea39a" : tile.theme.muted
                font.pixelSize: 10
                font.weight: Font.Bold
                Layout.minimumWidth: implicitWidth
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
            }
        }
        Text {
            readonly property int pluginAppliedCount: Object.keys(tile.mod.pluginApplied || {}).length
            text: tile.mod.type === "Plugin" ? "Plugin · " + (pluginAppliedCount > 0 ? "applied to " + pluginAppliedCount + (pluginAppliedCount === 1 ? " mod" : " mods") : ((tile.mod.members || []).length + " source files")) : (tile.mod.type === "Mixed" ? (tile.mod.bundleLabel || "ASI + LML") + " bundle" + (tile.mod.imported ? " · imported" : " · detected") + (tile.mod.state === "mixed" ? " · mixed state" : "") : (tile.mod.type === "ASI" ? "ASI plugin" : tile.mod.type === "ROOT" ? "Game-root folder" : (tile.mod.type === "REPLACE" || tile.mod.type === "STREAM") ? "Direct LML file" : "LML folder") + (tile.mod.imported ? " · imported" : " · inferred")) + (!!nexusModsController.nexusUpdateForMod(tile.mod.key || "").availableVersion ? " · update available" : "")
            color: tile.theme.muted
            opacity: tile.mod.state === "disabled" ? 0.72 : 1
            font.pixelSize: 12
            Layout.fillWidth: true
            elide: Text.ElideRight
        }
    }

    Accessible.name: tile.mod.name + ", " + (tile.mod.type === "Mixed" ? tile.mod.bundleLabel || "ASI and LML mod" : tile.mod.type === "Plugin" ? "Plugin, " + (tile.mod.members || []).length + " source files" : tile.mod.type) + (tile.mod.state === "mixed" ? ", Mixed enabled state" : tile.mod.state === "disabled" ? ", Disabled" : "")
}
