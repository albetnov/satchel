pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

Item {
    id: action
    required property var theme
    required property var selectedMod
    required property var overlayParent
    property bool editing: false
    visible: !action.editing

    signal deletionComplete(string message)
    signal deletionFailed(string message)

    implicitWidth: trigger.implicitWidth
    implicitHeight: trigger.implicitHeight

    ActionButton {
        id: trigger
        anchors.fill: parent
        enabled: !modController.scanning && !modController.importing && !modController.inspecting && !modController.deleting && !modFileController.iniDirty
        text: "Delete"
        quiet: true
        onClicked: deleteDialog.openForMod(action.selectedMod)
        Accessible.name: "Delete " + action.selectedMod.name
    }

    DeleteModDialog {
        id: deleteDialog
        parent: action.overlayParent
        anchors.fill: parent
        z: 1001
        theme: action.theme
        onDeletionComplete: message => action.deletionComplete(message)
        onDeletionFailed: message => action.deletionFailed(message)
    }
}
