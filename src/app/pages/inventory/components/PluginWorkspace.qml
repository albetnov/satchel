pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    required property var host
    required property var theme
    readonly property string pluginKey: page.host.selectedMod.key || ""
    readonly property var mappingList: page.host.selectedMod.pluginMappings || []
    readonly property var targetList: page.host.selectedMod.pluginTargets || []
    readonly property var appliedMap: page.host.selectedMod.pluginApplied || ({})
    property var targetFileCache: ({})
    property bool targetSelectionExpanded: false

    function availableTargets() {
        const mods = page.host.mods || [];
        return mods.filter(mod => mod.type !== "Plugin" && !!mod.pluginTargetRoot);
    }

    function refreshTargetFileCache() {
        const cache = {};
        for (const key of (page.host.selectedMod.pluginTargets || []))
            cache[key] = modController.pluginTargetFiles(key);
        page.targetFileCache = cache;
    }

    function selectedTargetFileSets() {
        return (page.targetList || []).map(key => ({
                    key: key,
                    name: page.targetName(key),
                    files: page.targetFileCache[key] || []
                }));
    }

    function selectedTargetFiles() {
        const seen = [];
        const result = [];
        for (const key of (page.host.selectedMod.pluginTargets || [])) {
            for (const file of page.targetFileCache[key] || []) {
                if (seen.indexOf(file) < 0) {
                    seen.push(file);
                    result.push(file);
                }
            }
        }
        return result;
    }

    function targetName(key) {
        const mod = (page.host.mods || []).find(candidate => candidate.key === key);
        return mod ? mod.name : key;
    }

    function statusMap() {
        const map = {};
        const applied = page.appliedMap || {};
        for (const key of Object.keys(applied)) {
            const record = applied[key] || ({});
            map[key] = {
                text: record.status === "outdated" ? "Out of date" : "Applied",
                tone: record.status === "outdated" ? "gold" : "green"
            };
        }
        for (const key of (page.targetList || [])) {
            if (!map[key]) {
                map[key] = {
                    text: "Not applied",
                    tone: "muted"
                };
            }
        }
        return map;
    }

    function toggleTarget(key, checked) {
        const next = (page.targetList || []).slice();
        const index = next.indexOf(key);
        if (checked && index < 0)
            next.push(key);
        else if (!checked && index >= 0)
            next.splice(index, 1);
        if (modController.setPluginTargets(page.pluginKey, next)) {
            page.refreshTargetFileCache();
            page.host.flash(checked ? "Target mod added." : "Target mod removed.");
        } else {
            page.host.flash(modController.error || "Could not update plugin targets.");
        }
    }

    function addMapping(source, destination) {
        if (modController.addPluginMapping(page.pluginKey, source, destination)) {
            page.refreshTargetFileCache();
            page.host.flash("Mapping added.");
        } else {
            page.host.flash(modController.error || "Could not add this mapping.");
        }
    }

    function updateMapping(rowIndex, destination) {
        if (modController.updatePluginMapping(page.pluginKey, rowIndex, destination))
            page.host.flash("Mapping updated · re-apply to update the target mods.");
        else
            page.host.flash(modController.error || "Could not update this mapping.");
    }

    function removeMapping(rowIndex) {
        if (modController.removePluginMapping(page.pluginKey, rowIndex))
            page.host.flash("Mapping removed · re-apply to update the target mods.");
        else
            page.host.flash(modController.error || "Could not remove this mapping.");
    }

    function applyMappings() {
        if (modController.applyPluginMappings(page.pluginKey)) {
            page.refreshTargetFileCache();
            page.host.flash("Plugin mappings applied.");
        } else {
            page.host.flash(modController.error || "Could not apply plugin mappings.");
        }
    }

    function revertTarget(key) {
        if (modController.revertPluginTarget(page.pluginKey, key)) {
            page.refreshTargetFileCache();
            page.host.flash("Plugin changes reverted from " + page.targetName(key) + ".");
        } else {
            page.host.flash(modController.error || "Could not revert plugin changes.");
        }
    }

    function appliedTargets() {
        return Object.keys(page.appliedMap || {}).map(key => {
            const record = page.appliedMap[key] || ({});
            return {
                key: key,
                name: page.targetName(key),
                status: record.status === "outdated" ? "Out of date" : "Applied",
                entries: record.entries || []
            };
        });
    }

    function hasAppliedMappings() {
        return Object.keys(page.appliedMap || {}).length > 0;
    }

    function hasOutdatedMappings() {
        const applied = page.appliedMap || ({});
        return Object.keys(applied).some(key => (applied[key] || ({})).status === "outdated");
    }

    function showApplyBar() {
        return page.targetList.length > 0 && page.mappingList.length > 0 && (!page.hasAppliedMappings() || page.hasOutdatedMappings());
    }

    function canApplyMappings() {
        return page.targetList.length > 0 && page.mappingList.length > 0 && !modController.scanning && !modController.importing && !modController.inspecting && !modController.deleting;
    }

    function applyButtonText() {
        if (page.hasAppliedMappings() && page.hasOutdatedMappings())
            return "Apply changes";
        if (page.hasAppliedMappings())
            return "Re-apply";
        return "Apply mappings";
    }

    function applyStatusText() {
        if (modController.error)
            return modController.error;
        if (page.hasOutdatedMappings())
            return "Unsaved mapping changes";
        if (page.hasAppliedMappings())
            return "Mappings applied";
        return "Not applied yet";
    }

    function applyStatusDetail() {
        if (modController.error)
            return "Fix this issue, then apply again.";
        if (page.targetList.length === 0)
            return "Select at least one target mod first.";
        if (page.mappingList.length === 0)
            return "Drag plugin files or folders onto the target tree to create mappings.";
        if (modController.scanning || modController.importing || modController.inspecting || modController.deleting)
            return "Wait for the current mod operation to finish.";
        if (page.hasOutdatedMappings())
            return "Targets or mappings changed since the last apply.";
        if (page.hasAppliedMappings())
            return "Changes are in " + page.targetList.length + (page.targetList.length === 1 ? " target mod." : " target mods.");
        return "Ready to apply " + page.mappingList.length + (page.mappingList.length === 1 ? " mapping" : " mappings") + " to " + page.targetList.length + (page.targetList.length === 1 ? " target." : " targets.");
    }

    function applyStatusColor() {
        if (modController.error || page.hasOutdatedMappings())
            return page.theme.gold;
        if (page.hasAppliedMappings())
            return page.theme.green;
        return page.theme.text;
    }

    Component.onCompleted: page.refreshTargetFileCache()
    onPluginKeyChanged: page.refreshTargetFileCache()

    Connections {
        target: modController
        function onScanResultChanged() {
            if (page.visible)
                page.refreshTargetFileCache();
        }
    }

    ScrollView {
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth
        ScrollBar.vertical.policy: ScrollBar.AsNeeded

        ColumnLayout {
            width: parent.width
            spacing: 16

            Item {
                implicitHeight: 4
            }

            Heading {
                Layout.leftMargin: page.host.compact ? 24 : 32
                Layout.rightMargin: page.host.compact ? 24 : 32
                Layout.fillWidth: true
                text: "Plugin mappings"
                font.pixelSize: 23
            }
            Caption {
                Layout.leftMargin: page.host.compact ? 24 : 32
                Layout.rightMargin: page.host.compact ? 24 : 32
                Layout.fillWidth: true
                text: "Plugin files stay in Satchel's library until you map them into target mods and apply. Mapping is manual; Satchel does not guess targets or paths."
                wrapMode: Text.WordWrap
            }

            RowLayout {
                Layout.leftMargin: page.host.compact ? 24 : 32
                Layout.rightMargin: page.host.compact ? 24 : 32
                Layout.fillWidth: true
                spacing: 10
                Tag {
                    text: page.targetList.length + (page.targetList.length === 1 ? " target" : " targets")
                    ink: page.targetList.length > 0 ? page.theme.text : page.theme.muted
                }
                Tag {
                    text: page.mappingList.length + (page.mappingList.length === 1 ? " mapping" : " mappings")
                    ink: page.mappingList.length > 0 ? page.theme.text : page.theme.muted
                }
                Item {
                    Layout.fillWidth: true
                }
            }

            Caption {
                Layout.leftMargin: page.host.compact ? 24 : 32
                Layout.rightMargin: page.host.compact ? 24 : 32
                Layout.fillWidth: true
                text: modController.error || "Mappings are applied on top of the target mod. Existing destination files are backed up before replacement; missing destinations are added."
                color: modController.error ? page.theme.gold : page.theme.muted
                wrapMode: Text.WordWrap
            }

            Rule {}

            Heading {
                Layout.leftMargin: page.host.compact ? 24 : 32
                Layout.rightMargin: page.host.compact ? 24 : 32
                Layout.fillWidth: true
                text: "Target mods"
                font.pixelSize: 23
            }
            Caption {
                Layout.leftMargin: page.host.compact ? 24 : 32
                Layout.rightMargin: page.host.compact ? 24 : 32
                Layout.fillWidth: true
                text: "Select one or more installed mods. Mappings apply at the same relative destination in each selected target."
                wrapMode: Text.WordWrap
            }

            ModTargetSelector {
                Layout.leftMargin: page.host.compact ? 24 : 32
                Layout.rightMargin: page.host.compact ? 24 : 32
                Layout.fillWidth: true
                theme: page.theme
                mods: page.availableTargets()
                selectedKeys: page.targetList
                statusMap: page.statusMap()
                onSelectionToggled: (key, checked) => page.toggleTarget(key, checked)
            }

            Rule {}

            Heading {
                Layout.leftMargin: page.host.compact ? 24 : 32
                Layout.rightMargin: page.host.compact ? 24 : 32
                Layout.fillWidth: true
                text: "Destination mapping"
                font.pixelSize: 23
            }

            PluginMappingEditor {
                Layout.leftMargin: page.host.compact ? 24 : 32
                Layout.rightMargin: page.host.compact ? 24 : 32
                Layout.fillWidth: true
                theme: page.theme
                sourceFiles: page.host.selectedMod.members || []
                targetFiles: page.selectedTargetFiles()
                targetFileSets: page.selectedTargetFileSets()
                mappings: page.mappingList
                editable: !modController.scanning && !modController.importing && !modController.inspecting && !modController.deleting
                onMappingAdded: (source, destination) => page.addMapping(source, destination)
                onMappingUpdated: (index, destination) => page.updateMapping(index, destination)
                onMappingRemoved: index => page.removeMapping(index)
                onMessage: text => page.host.flash(text)
            }

            Rule {
                visible: page.appliedTargets().length > 0
            }
            Heading {
                visible: page.appliedTargets().length > 0
                Layout.leftMargin: page.host.compact ? 24 : 32
                Layout.rightMargin: page.host.compact ? 24 : 32
                Layout.fillWidth: true
                text: "Applied targets"
                font.pixelSize: 23
            }
            Caption {
                visible: page.appliedTargets().length > 0
                Layout.leftMargin: page.host.compact ? 24 : 32
                Layout.rightMargin: page.host.compact ? 24 : 32
                Layout.fillWidth: true
                text: "Revert removes added files and restores replaced files from the plugin backup."
                wrapMode: Text.WordWrap
            }
            ColumnLayout {
                visible: page.appliedTargets().length > 0
                Layout.leftMargin: page.host.compact ? 24 : 32
                Layout.rightMargin: page.host.compact ? 24 : 32
                Layout.fillWidth: true
                spacing: 10
                Repeater {
                    model: page.appliedTargets()
                    delegate: RowLayout {
                        id: appliedRow
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 10
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Label {
                                    Layout.fillWidth: true
                                    text: appliedRow.modelData.name
                                    color: page.theme.text
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                }
                                Tag {
                                    text: appliedRow.modelData.status
                                    ink: appliedRow.modelData.status === "Out of date" ? page.theme.gold : page.theme.green
                                }
                            }
                            Caption {
                                Layout.fillWidth: true
                                text: appliedRow.modelData.entries.length + (appliedRow.modelData.entries.length === 1 ? " file changed" : " files changed")
                            }
                        }
                        ActionButton {
                            text: "Revert target"
                            enabled: !modController.scanning && !modController.importing && !modController.inspecting && !modController.deleting
                            onClicked: page.revertTarget(appliedRow.modelData.key)
                            Accessible.name: "Revert plugin changes from " + appliedRow.modelData.name
                        }
                    }
                }
            }

            Item {
                implicitHeight: page.showApplyBar() ? 104 : 24
            }
        }
    }

    Rectangle {
        id: applyBar
        visible: page.showApplyBar()
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: page.host.compact ? 24 : 32
        anchors.rightMargin: page.host.compact ? 24 : 32
        anchors.bottomMargin: 16
        height: 62
        color: page.theme.panel
        border.width: 1
        border.color: page.theme.line
        radius: 6
        z: 100

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 12
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Label {
                    Layout.fillWidth: true
                    text: page.applyStatusText()
                    color: page.applyStatusColor()
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                Caption {
                    Layout.fillWidth: true
                    text: page.applyStatusDetail()
                    elide: Text.ElideRight
                }
            }

            ActionButton {
                objectName: "applyPluginMappingsButton"
                text: page.applyButtonText()
                primary: true
                enabled: page.canApplyMappings()
                onClicked: page.applyMappings()
                Accessible.name: "Apply plugin mappings to selected target mods"
            }
        }
    }
}
