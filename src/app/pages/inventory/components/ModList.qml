pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: pane
    required property var host
    required property var theme
    property string searchQuery: ""
    property int typeFilter: 0
    property int stateFilter: 0

    signal modActivated(int index)
    signal archiveImportRequested

    color: pane.theme.panel

    function matches(mod) {
        const components = mod.components || [];
        const searchable = [mod.name, mod.stem, mod.path].concat(components.map(component => component.path)).concat(mod.members || []).join(" ");
        const textMatches = searchable.toLowerCase().indexOf(searchQuery.toLowerCase()) >= 0;
        const typeMatches = typeFilter === 0 || (typeFilter === 3 ? mod.type === "Plugin" : components.some(component => typeFilter === 1 ? component.type === "ASI" : (component.type === "LML" || component.type === "REPLACE" || component.type === "STREAM")));
        const stateMatches = stateFilter === 0 || (stateFilter === 1 && components.some(component => component.state === "enabled")) || (stateFilter === 2 && components.some(component => component.state === "disabled"));
        return textMatches && typeMatches && stateMatches;
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: 22
            spacing: 16
            RowLayout {
                Layout.fillWidth: true
                Heading {
                    text: "Inventory"
                    font.pixelSize: 28
                }
                Item {
                    Layout.fillWidth: true
                }
                Caption {
                    text: pane.host.mods.length + " mods"
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                ActionButton {
                    text: "Presets" + (presetManager.presetCount ? " · " + presetManager.presetCount : "")
                    implicitHeight: 30
                    leftPadding: 10
                    rightPadding: 10
                    onClicked: presetManager.open()
                    Accessible.name: "Manage mod presets"
                }
                ActionButton {
                    text: "Add mod"
                    implicitHeight: 30
                    leftPadding: 10
                    rightPadding: 10
                    enabled: pane.host.gameFolderSelected && !modController.importing && !modController.inspecting && !modController.scanning && !modController.deleting && !dependencyInstaller.busy && !modFileController.iniDirty
                    onClicked: pane.archiveImportRequested()
                }
                Item {
                    Layout.fillWidth: true
                }
            }
            Field {
                Layout.fillWidth: true
                placeholderText: "Search mods…"
                text: pane.searchQuery
                onTextEdited: pane.searchQuery = text
                Accessible.name: "Search detected mods"
            }
            RowLayout {
                spacing: 6
                Repeater {
                    model: ["All", "ASI", "LML", "Plugin"]
                    ActionButton {
                        required property int index
                        required property string modelData
                        text: modelData
                        implicitHeight: 30
                        leftPadding: 14
                        rightPadding: 14
                        primary: pane.typeFilter === index
                        onClicked: pane.typeFilter = index
                        Accessible.name: "Show " + (index === 0 ? "all mod types" : modelData + " mods")
                    }
                }
            }
            RowLayout {
                spacing: 6
                Repeater {
                    model: ["All", "Enabled", "Disabled"]
                    ActionButton {
                        required property int index
                        required property string modelData
                        text: modelData
                        font.pixelSize: 11
                        implicitHeight: 30
                        leftPadding: 8
                        rightPadding: 8
                        primary: pane.stateFilter === index
                        onClicked: pane.stateFilter = index
                        Accessible.name: modelData + " mods filter"
                    }
                }
            }
            Caption {
                text: modController.error || (modController.scannedAt ? "Scanned " + modController.scannedAt + " · changes apply next launch" : "Mods have not been scanned yet.")
                color: modController.error ? pane.theme.gold : pane.theme.muted
                Layout.fillWidth: true
            }
        }
        Rule {}
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            Column {
                width: parent.width
                Repeater {
                    model: pane.host.mods
                    delegate: ModItemTile {
                        required property var modelData
                        mod: modelData
                        theme: pane.theme
                        selected: pane.host.selectedMod.key === modelData.key
                        shown: pane.matches(modelData)
                        onActivated: modKey => {
                            const modIndex = pane.host.mods.findIndex(mod => mod.key === modKey);
                            if (modIndex >= 0)
                                pane.modActivated(modIndex);
                        }
                    }
                }
                Label {
                    width: parent.width - 44
                    x: 22
                    topPadding: 30
                    visible: pane.host.mods.filter(mod => pane.matches(mod)).length === 0
                    text: pane.host.mods.length === 0 ? "No mods detected yet.\nUse Rescan to check this game folder." : "No mods match these filters.\nClear the search or choose All."
                    color: pane.theme.muted
                    wrapMode: Text.WordWrap
                    lineHeight: 1.5
                }
            }
        }
        Caption {
            text: "Enable changes take effect when you next launch the game."
            Layout.margins: 22
            Layout.fillWidth: true
        }
    }
    Rectangle {
        anchors.right: parent.right
        height: parent.height
        width: 1
        color: pane.theme.line
    }
    PresetManager {
        id: presetManager
        host: pane.host
        theme: pane.theme
    }
}
