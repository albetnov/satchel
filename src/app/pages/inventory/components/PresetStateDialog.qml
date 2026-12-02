pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: confirmation
    required property var theme
    required property string presetName
    required property int totalCount
    required property int enabledCount
    required property bool pendingEnable
    required property bool partial

    signal stateSelected(bool enable)

    modal: true
    anchors.centerIn: Overlay.overlay
    title: "Set preset state"
    width: Math.min(480, Overlay.overlay ? Overlay.overlay.width - 40 : 480)
    padding: 20

    background: Rectangle {
        color: confirmation.theme.panel
        border.color: confirmation.theme.line
        radius: 8
    }

    contentItem: ColumnLayout {
        Label {
            Layout.fillWidth: true
            text: confirmation.partial
                ? confirmation.enabledCount + " of " + confirmation.totalCount + " mods in “" + confirmation.presetName + "” are enabled. Choose whether to enable or disable all " + confirmation.totalCount + " mods."
                : "This will " + (confirmation.pendingEnable ? "enable" : "disable") + " all " + confirmation.totalCount + " mods in “" + confirmation.presetName + "”."
            wrapMode: Text.WordWrap
            color: confirmation.theme.text
        }
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            ActionButton {
                Layout.preferredWidth: 124
                text: "Enable all"
                primary: true
                onClicked: confirmation.stateSelected(true)
                visible: confirmation.partial || confirmation.pendingEnable
            }
            ActionButton {
                Layout.preferredWidth: 124
                text: "Disable all"
                onClicked: confirmation.stateSelected(false)
                visible: confirmation.partial || !confirmation.pendingEnable
            }
            ActionButton {
                Layout.preferredWidth: 92
                text: "Cancel"
                quiet: true
                onClicked: confirmation.close()
            }
        }
    }
}
