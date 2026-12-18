pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: dialog
    required property var theme
    signal deletionComplete(string message)
    signal deletionFailed(string message)

    visible: false
    property string modKey: ""
    property string modName: ""
    property string modType: ""
    property string modPath: ""
    property string modState: ""
    property var modComponents: []
    property var associatedOptions: []
    property var selectedAssociatedFiles: []
    property bool confirming: false
    property string errorMessage: ""

    function openForMod(mod) {
        if (!mod || !mod.key)
            return;
        dialog.modKey = mod.key;
        dialog.modName = mod.name;
        dialog.modType = mod.type;
        dialog.modPath = mod.path;
        dialog.modState = mod.state;
        dialog.modComponents = mod.components || [];
        const options = [];
        const addOption = (kind, path) => {
            if (!path || path === mod.path || options.some(item => item.path === path))
                return;
            if ((mod.components || []).some(component => (component.type === "LML" || component.type === "ROOT") && (path === component.path || path.startsWith(component.path + "/"))) || (mod.type === "LML" && path.startsWith(mod.path + "/")))
                return;
            options.push({
                kind: kind,
                path: path
            });
        };
        addOption("INI", mod.iniPath || "");
        addOption("Log", mod.logPath || "");
        dialog.associatedOptions = options;
        dialog.selectedAssociatedFiles = [];
        dialog.confirming = false;
        dialog.errorMessage = "";
        dialog.visible = true;
    }

    function toggleAssociated(path, checked) {
        const selected = dialog.selectedAssociatedFiles.slice();
        const index = selected.indexOf(path);
        if (checked && index < 0)
            selected.push(path);
        else if (!checked && index >= 0)
            selected.splice(index, 1);
        dialog.selectedAssociatedFiles = selected;
    }

    function confirmationItems() {
        if (dialog.modType === "Plugin")
            return ["Plugin library · " + dialog.modName + " source files"];
        const items = dialog.modComponents.length > 0 ? dialog.modComponents.map(component => component.type + " · " + component.path) : [dialog.modType + " · " + dialog.modPath];
        if (dialog.modComponents.some(component => component.type === "LML" && component.state !== "unlisted") || (dialog.modType === "LML" && dialog.modState !== "unlisted"))
            items.push("LML registration · lml/mods.xml");
        for (const path of dialog.selectedAssociatedFiles)
            items.push(path);
        return items;
    }

    function confirmDeletion() {
        dialog.errorMessage = "";
        if (!modController.deleteMod(dialog.modKey, dialog.selectedAssociatedFiles))
            dialog.errorMessage = modController.error;
    }

    Rectangle {
        anchors.fill: parent
        color: "#b8000000"
        MouseArea {
            anchors.fill: parent
        }
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(560, dialog.width - 40)
        implicitHeight: dialogContent.implicitHeight + 40
        color: dialog.theme.panel
        border.color: dialog.theme.line
        border.width: 1
        radius: 8

        ColumnLayout {
            id: dialogContent
            anchors.fill: parent
            anchors.margins: 20
            spacing: 14

            Label {
                Layout.fillWidth: true
                text: dialog.confirming ? "Confirm deletion" : "Delete mod"
                color: dialog.theme.text
                font.pixelSize: 20
                font.weight: Font.DemiBold
                wrapMode: Text.WordWrap
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: warningContent.implicitHeight + 24
                color: dialog.theme.selected
                border.width: 1
                border.color: dialog.theme.red

                ColumnLayout {
                    id: warningContent
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 4

                    Label {
                        Layout.fillWidth: true
                        text: "Permanent deletion"
                        color: dialog.theme.text
                        font.weight: Font.DemiBold
                    }
                    Label {
                        Layout.fillWidth: true
                        text: "Selected files will be removed without a backup. This action cannot be undone."
                        color: dialog.theme.muted
                        wrapMode: Text.WordWrap
                    }
                }
            }

            ColumnLayout {
                visible: !dialog.confirming
                Layout.fillWidth: true
                spacing: 12

                Label {
                    Layout.fillWidth: true
                    text: dialog.modType === "Plugin" ? "Delete “" + dialog.modName + "” from Satchel's plugin library?" : "Delete “" + dialog.modName + "” from the selected game folder?"
                    color: dialog.theme.text
                    wrapMode: Text.WordWrap
                }
                Label {
                    Layout.fillWidth: true
                    text: dialog.modType === "Plugin" ? "Plugin source files are removed from Satchel's library. Applied changes in target mods must be reverted before deleting the plugin." : dialog.modType === "Mixed" ? "Selected components are removed. Any matching LML registration is removed too." : dialog.modType === "ASI" ? "Mod target selected · ASI file: " + dialog.modPath : "Mod target selected · LML folder: " + dialog.modPath + (dialog.modState === "unlisted" ? " (no registration entry)" : " + matching registration in lml/mods.xml")
                    color: dialog.theme.muted
                    wrapMode: Text.WrapAnywhere
                }
                Label {
                    visible: dialog.modType !== "Plugin"
                    Layout.fillWidth: true
                    text: "Also delete associated files"
                    color: dialog.theme.text
                    font.weight: Font.DemiBold
                }
                Repeater {
                    model: dialog.associatedOptions
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true

                        CheckBox {
                            checked: dialog.selectedAssociatedFiles.indexOf(modelData.path) >= 0
                            Accessible.name: "Delete associated " + modelData.kind + " file"
                            onToggled: dialog.toggleAssociated(modelData.path, checked)
                        }
                        Label {
                            Layout.fillWidth: true
                            text: modelData.kind + " · " + modelData.path
                            color: dialog.theme.text
                            wrapMode: Text.WrapAnywhere
                        }
                    }
                }
                Label {
                    visible: dialog.modType !== "Plugin" && dialog.associatedOptions.length === 0
                    Layout.fillWidth: true
                    text: "No associated INI or log files are available to include."
                    color: dialog.theme.muted
                    wrapMode: Text.WordWrap
                }
            }

            ColumnLayout {
                visible: dialog.confirming
                Layout.fillWidth: true
                spacing: 12

                Label {
                    Layout.fillWidth: true
                    text: "Permanently delete “" + dialog.modName + "” and these selected items?"
                    color: dialog.theme.text
                    wrapMode: Text.WordWrap
                }
                Repeater {
                    model: dialog.confirmationItems()
                    delegate: Label {
                        required property string modelData
                        Layout.fillWidth: true
                        text: modelData
                        color: dialog.theme.muted
                        wrapMode: Text.WrapAnywhere
                    }
                }
            }

            Label {
                visible: dialog.errorMessage.length > 0
                Layout.fillWidth: true
                text: dialog.errorMessage
                color: dialog.theme.redHover
                wrapMode: Text.WordWrap
            }
            ProgressBar {
                visible: modController.deleting
                Layout.fillWidth: true
                indeterminate: true
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight

                ActionButton {
                    text: dialog.confirming ? "Back" : "Cancel"
                    quiet: true
                    enabled: !modController.deleting
                    onClicked: {
                        if (dialog.confirming) {
                            dialog.confirming = false;
                            dialog.errorMessage = "";
                        } else {
                            dialog.visible = false;
                        }
                    }
                }
                ActionButton {
                    text: dialog.confirming ? (modController.deleting ? "Deleting…" : "Delete permanently") : "Review deletion"
                    primary: true
                    enabled: !modController.deleting
                    onClicked: {
                        if (dialog.confirming)
                            dialog.confirmDeletion();
                        else {
                            dialog.errorMessage = "";
                            dialog.confirming = true;
                        }
                    }
                }
            }
        }
    }

    Connections {
        target: modController
        function onDeleteFinished(success, message) {
            if (success) {
                dialog.visible = false;
                dialog.deletionComplete(message);
            } else {
                dialog.errorMessage = message;
                dialog.deletionFailed(message);
            }
        }
    }
}
