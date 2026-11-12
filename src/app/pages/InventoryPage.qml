pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    required property var host
    required property var theme
    readonly property bool compact: page.host.compact
    property string searchQuery: ""
    property int typeFilter: 0
    property int stateFilter: 0
    property bool compactDetail: false
    property int activeTab: 1

    function matches(mod) {
        const textMatches = (mod.name + " " + mod.stem).toLowerCase().indexOf(searchQuery.toLowerCase()) >= 0;
        const typeMatches = typeFilter === 0 || mod.type === (typeFilter === 1 ? "ASI" : "LML");
        const stateMatches = stateFilter === 0 || (stateFilter === 1 && mod.state === "enabled") || (stateFilter === 2 && mod.state === "disabled");
        return textMatches && typeMatches && stateMatches;
    }

    function resetConfigurationMode() {
        configurationView.rawMode = false;
        configurationView.rawFindText = "";
    }

    function loadSelectedFiles() {
        const mod = page.host.selectedMod;
        modFileController.loadIni(page.host.gamePath, mod.key ? (mod.iniPath || "") : "");
        modFileController.loadLog(page.host.gamePath, mod.key ? (mod.logPath || "") : "");
    }

    function toggleSelectedMod() {
        const mod = page.host.selectedMod;
        if (!mod.key)
            return;
        const enabled = !mod.enabled;
        if (modController.setModEnabled(mod.key, enabled))
            page.host.flash(mod.name + (enabled ? " enabled" : " disabled") + " · applies next launch");
        else
            page.host.flash(modController.error || "Could not change this mod's state.");
    }
    SplitView {
        id: inventorySplit
        objectName: "inventorySplit"
        anchors.fill: parent
        orientation: Qt.Horizontal
        handle: Rectangle {
            objectName: "inventoryDivider"
            implicitWidth: 5
            color: SplitHandle.pressed || SplitHandle.hovered ? page.theme.red : page.theme.line
            visible: !page.host.compact
        }
        Rectangle {
            id: inventoryPane
            objectName: "inventoryPane"
            SplitView.minimumWidth: page.host.compact ? 0 : 240
            SplitView.maximumWidth: page.host.compact ? Infinity : 440
            SplitView.preferredWidth: 306
            SplitView.fillWidth: page.host.compact
            visible: !page.host.compact || !page.compactDetail
            color: page.theme.panel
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
                            text: page.host.mods.length + " mods"
                        }
                    }
                    Field {
                        Layout.fillWidth: true
                        placeholderText: "Search mods…"
                        text: page.searchQuery
                        onTextEdited: page.searchQuery = text
                        Accessible.name: "Search detected mods"
                    }
                    RowLayout {
                        spacing: 6
                        Repeater {
                            model: ["All", "ASI", "LML"]
                            ActionButton {
                                required property int index
                                required property string modelData
                                text: modelData
                                implicitHeight: 30
                                leftPadding: 14
                                rightPadding: 14
                                primary: page.typeFilter === index
                                onClicked: page.typeFilter = index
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
                                primary: page.stateFilter === index
                                onClicked: page.stateFilter = index
                                Accessible.name: modelData + " mods filter"
                            }
                        }
                    }
                    Caption {
                        text: modController.error || (modController.scannedAt ? "Scanned " + modController.scannedAt + " · changes apply next launch" : "Mods have not been scanned yet.")
                        color: modController.error ? page.theme.gold : page.theme.muted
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
                            model: page.host.mods
                            delegate: ModItemTile {
                                required property var modelData
                                mod: modelData
                                theme: page.theme
                                selected: page.host.selectedMod.key === modelData.key
                                shown: page.matches(modelData)
                                onActivated: modKey => {
                                    const modIndex = page.host.mods.findIndex(mod => mod.key === modKey);
                                    if (modIndex >= 0)
                                        page.host.selectMod(modIndex);
                                }
                            }
                        }
                        Label {
                            width: parent.width - 44
                            x: 22
                            topPadding: 30
                            visible: page.host.mods.filter(mod => page.matches(mod)).length === 0
                            text: page.host.mods.length === 0 ? "No mods detected yet.\nUse Rescan to check this game folder." : "No mods match these filters.\nClear the search or choose All."
                            color: page.theme.muted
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
                color: page.theme.line
            }
        }
        ColumnLayout {
            SplitView.fillWidth: true
            SplitView.minimumWidth: page.host.compact ? 0 : 460
            spacing: 0
            visible: page.host.mods.length > 0 && (!page.host.compact || page.compactDetail)
            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: page.host.compact ? 24 : 32
                spacing: 12
                ActionButton {
                    text: "Back to inventory"
                    visible: page.host.compact
                    quiet: true
                    onClicked: page.compactDetail = false
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    Heading {
                        text: page.host.selectedMod.name
                        font.pixelSize: 36
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }
                    Tag {
                        text: page.host.selectedMod.type
                        ink: page.theme.text
                    }
                    Tag {
                        visible: page.host.selectedMod.state === "disabled"
                        text: "Disabled"
                        ink: page.theme.muted
                    }
                    Tag {
                        visible: page.host.selectedMod.state === "unlisted" || page.host.selectedMod.state === "unknown"
                        text: page.host.selectedMod.state === "unlisted" ? "Unlisted in LML" : "State unknown"
                        ink: page.theme.gold
                        tooltipText: page.host.selectedMod.toggleHint || "LML's enabled state could not be read."
                    }
                    ActionButton {
                        visible: page.host.selectedMod.canToggle
                        enabled: !modController.scanning && !dependencyController.scanning && !modFileController.iniDirty
                        text: page.host.selectedMod.enabled ? "Disable mod" : "Enable mod"
                        primary: !page.host.selectedMod.enabled
                        quiet: page.host.selectedMod.enabled
                        onClicked: page.toggleSelectedMod()
                        Accessible.name: (page.host.selectedMod.enabled ? "Disable " : "Enable ") + page.host.selectedMod.name
                    }
                }
                Caption {
                    text: page.host.selectedMod.path
                    Layout.fillWidth: true
                    font.pixelSize: 13
                }
                Caption {
                    visible: page.host.selectedMod.type === "LML" && !page.host.selectedMod.canToggle
                    text: page.host.selectedMod.toggleHint || "This LML entry needs a readable state in mods.xml before it can be toggled."
                    color: page.theme.gold
                    Layout.fillWidth: true
                }
                RowLayout {
                    Layout.topMargin: 4
                    spacing: 8
                    Tag {
                        text: "Detected entry"
                    }
                    Tag {
                        text: "Associations inferred"
                        ink: page.theme.gold
                    }
                }
            }
            TabBar {
                id: workspaceTabs
                Layout.fillWidth: true
                Layout.leftMargin: page.host.compact ? 24 : 32
                Layout.rightMargin: page.host.compact ? 24 : 32
                currentIndex: page.activeTab
                onCurrentIndexChanged: page.activeTab = currentIndex
                background: Rectangle {
                    color: "transparent"
                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 1
                        color: page.theme.line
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
                            color: tabButton.checked ? page.theme.text : page.theme.muted
                            font.pixelSize: 13
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            color: tabButton.hovered ? page.theme.field : "transparent"
                            border.width: tabButton.visualFocus ? 1 : 0
                            border.color: page.theme.gold
                            Rectangle {
                                anchors.bottom: parent.bottom
                                width: parent.width
                                height: 2
                                color: tabButton.checked ? page.theme.redHover : "transparent"
                            }
                        }
                    }
                }
            }
            StackLayout {
                currentIndex: page.activeTab
                Layout.fillWidth: true
                Layout.fillHeight: true
                Overview {
                    host: page.host
                    theme: page.theme
                }
                Configuration {
                    id: configurationView
                    host: page.host
                    theme: page.theme
                }
                Logs {
                    host: page.host
                    theme: page.theme
                }
            }
        }
        ColumnLayout {
            SplitView.fillWidth: true
            visible: page.host.mods.length === 0 && (!page.host.compact || page.compactDetail)
            Layout.alignment: Qt.AlignCenter
            Layout.leftMargin: 32
            Layout.rightMargin: 32
            Heading {
                text: "No mods detected"
                font.pixelSize: 28
            }
            Caption {
                text: modController.scannedAt ? "No root ASI plugins or LML mod folders were found. Rescan after changing the game folder." : "Rescan the selected game folder to look for ASI plugins and LML mod folders."
                Layout.fillWidth: true
                Layout.maximumWidth: 420
            }
        }
    }
}
