pragma ComponentBehavior: Bound

import QtQuick

Item {
    id: deleteAction
    required property var theme
    required property var selectedMod
    required property var overlayParent
    property bool editing: false
    visible: !deleteAction.editing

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
        onClicked: deleteDialog.openForMod(deleteAction.selectedMod)
        Accessible.name: "Delete " + deleteAction.selectedMod.name
    }

    DeleteModDialog {
        id: deleteDialog
        parent: deleteAction.overlayParent
        anchors.fill: parent
        z: 1001
        theme: deleteAction.theme
        onDeletionComplete: message => deleteAction.deletionComplete(message)
        onDeletionFailed: message => deleteAction.deletionFailed(message)
    }
}
