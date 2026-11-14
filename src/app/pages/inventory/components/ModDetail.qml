pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: detail
    required property var host
    required property var theme
    required property var overlayParent
    property int activeTab: 1
    property bool renameEditing: false
    property string renameDraft: ""
    property string renameError: ""
    property string renameKey: ""
    readonly property string selectedModKey: detail.host.selectedMod.key || ""

    signal backRequested

    spacing: 0

    onSelectedModKeyChanged: {
        if (detail.renameEditing && detail.renameKey !== detail.selectedModKey)
            detail.cancelRename();
    }

    function resetConfigurationMode() {
        configurationView.rawMode = false;
        configurationView.rawFindText = "";
    }

    function loadSelectedFiles() {
        const mod = detail.host.selectedMod;
        modFileController.loadIni(detail.host.gamePath, mod.key ? (mod.iniPath || "") : "");
        modFileController.loadLog(detail.host.gamePath, mod.key ? (mod.logPath || "") : "");
    }

    function beginRename() {
        detail.renameKey = detail.host.selectedMod.key;
        detail.renameDraft = detail.host.selectedMod.name;
        detail.renameError = "";
        detail.renameEditing = true;
        renameField.forceActiveFocus();
        renameField.selectAll();
    }

    function cancelRename() {
        detail.renameEditing = false;
        detail.renameDraft = "";
        detail.renameError = "";
        detail.renameKey = "";
    }

    function saveRename() {
        if (modController.renameMod(detail.renameKey, detail.renameDraft)) {
            detail.renameEditing = false;
            detail.renameError = "";
            detail.renameKey = "";
            detail.host.flash("Mod name updated.");
        } else {
            detail.renameError = modController.error;
        }
    }

    function resetRename() {
        if (modController.resetModName(detail.renameKey)) {
            detail.cancelRename();
            detail.host.flash("Detected mod name restored.");
        } else {
            detail.renameError = modController.error;
        }
    }

    function toggleSelectedMod() {
        const mod = detail.host.selectedMod;
        if (!mod.key)
            return;
        const enabled = !mod.enabled;
        if (modController.setModEnabled(mod.key, enabled))
            detail.host.flash(mod.name + (enabled ? " enabled" : " disabled") + " · applies next launch");
        else
            detail.host.flash(modController.error || "Could not change this mod's state.");
    }

    ColumnLayout {
        Layout.fillWidth: true
        Layout.margins: detail.host.compact ? 24 : 32
        spacing: 12
        ActionButton {
            text: "Back to inventory"
            visible: detail.host.compact
            quiet: true
            onClicked: detail.backRequested()
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            Heading {
                visible: !detail.renameEditing
                text: detail.host.selectedMod.name
                font.pixelSize: 36
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
            Field {
                id: renameField
                visible: detail.renameEditing
                Layout.fillWidth: true
                text: detail.renameDraft
                placeholderText: "Mod name"
                Accessible.name: "Rename mod"
                onTextEdited: detail.renameDraft = text
                onAccepted: detail.saveRename()
                Keys.onEscapePressed: detail.cancelRename()
            }
            Tag {
                visible: !detail.renameEditing
                text: detail.host.selectedMod.type
                ink: detail.theme.text
            }
            Tag {
                visible: !detail.renameEditing && detail.host.selectedMod.state === "disabled"
                text: "Disabled"
                ink: detail.theme.muted
            }
            Tag {
                visible: !detail.renameEditing && (detail.host.selectedMod.state === "unlisted" || detail.host.selectedMod.state === "unknown")
                text: detail.host.selectedMod.state === "unlisted" ? "Unlisted in LML" : "State unknown"
                ink: detail.theme.gold
                tooltipText: detail.host.selectedMod.toggleHint || "LML's enabled state could not be read."
            }
            ActionButton {
                visible: !detail.renameEditing
                enabled: !modController.scanning && !modController.importing && !modController.inspecting
                text: "Rename"
                quiet: true
                onClicked: detail.beginRename()
                Accessible.name: "Rename " + detail.host.selectedMod.name
            }
            DeleteModAction {
                theme: detail.theme
                selectedMod: detail.host.selectedMod
                overlayParent: detail.overlayParent
                editing: detail.renameEditing
                onDeletionComplete: message => detail.host.flash(message)
                onDeletionFailed: message => detail.host.flash(message)
            }
            ActionButton {
                visible: detail.renameEditing
                text: "Save"
                primary: true
                onClicked: detail.saveRename()
            }
            ActionButton {
                visible: detail.renameEditing
                text: "Cancel"
                quiet: true
                onClicked: detail.cancelRename()
            }
            ActionButton {
                visible: !detail.renameEditing && detail.host.selectedMod.canToggle
                enabled: !modController.scanning && !dependencyController.scanning && !modFileController.iniDirty
                text: detail.host.selectedMod.enabled ? "Disable mod" : "Enable mod"
                primary: !detail.host.selectedMod.enabled
                quiet: detail.host.selectedMod.enabled
                onClicked: detail.toggleSelectedMod()
                Accessible.name: (detail.host.selectedMod.enabled ? "Disable " : "Enable ") + detail.host.selectedMod.name
            }
        }
        RowLayout {
            visible: detail.renameEditing
            Layout.fillWidth: true
            Caption {
                text: detail.renameError.length > 0 ? detail.renameError : "Changes the name shown in Satchel only."
                color: detail.renameError.length > 0 ? detail.theme.gold : detail.theme.muted
                Layout.fillWidth: true
            }
            ActionButton {
                visible: detail.host.selectedMod.customName
                text: "Use detected name"
                quiet: true
                onClicked: detail.resetRename()
            }
        }
        Caption {
            text: detail.host.selectedMod.path
            Layout.fillWidth: true
            font.pixelSize: 13
        }
        Caption {
            visible: detail.host.selectedMod.type === "LML" && !detail.host.selectedMod.canToggle
            text: detail.host.selectedMod.toggleHint || "This LML entry needs a readable state in mods.xml before it can be toggled."
            color: detail.theme.gold
            Layout.fillWidth: true
        }
        RowLayout {
            Layout.topMargin: 4
            spacing: 8
            Tag {
                text: detail.host.selectedMod.imported ? "Imported entry" : "Detected entry"
            }
            Tag {
                text: "Associations inferred"
                visible: detail.host.selectedMod.iniSource === "inferred" || detail.host.selectedMod.logSource === "inferred"
                ink: detail.theme.gold
            }
        }
    }
    TabBar {
        id: workspaceTabs
        Layout.fillWidth: true
        Layout.leftMargin: detail.host.compact ? 24 : 32
        Layout.rightMargin: detail.host.compact ? 24 : 32
        currentIndex: detail.activeTab
        onCurrentIndexChanged: detail.activeTab = currentIndex
        background: Rectangle {
            color: "transparent"
            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: detail.theme.line
            }
        }
        Repeater {
            model: ["Overview", "Configuration", "Logs"]
            TabButton {
                id: tabButton

                required property string modelData
                text: modelData
                width: implicitWidth + 24
                implicitHeight: 44
                contentItem: Text {
                    text: tabButton.text
                    color: tabButton.checked ? detail.theme.text : detail.theme.muted
                    font.pixelSize: 13
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    color: tabButton.hovered ? detail.theme.field : "transparent"
                    border.width: tabButton.visualFocus ? 1 : 0
                    border.color: detail.theme.gold
                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 2
                        color: tabButton.checked ? detail.theme.redHover : "transparent"
                    }
                }
            }
        }
    }
    StackLayout {
        currentIndex: detail.activeTab
        Layout.fillWidth: true
        Layout.fillHeight: true
        Overview {
            host: detail.host
            theme: detail.theme
        }
        Configuration {
            id: configurationView
            host: detail.host
            theme: detail.theme
        }
        Logs {
            host: detail.host
            theme: detail.theme
        }
    }
}
