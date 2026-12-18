pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: list
    required property var host
    required property var theme
    required property var presets
    required property var findings

    signal deleteRequested(string presetId)
    signal stateChangeRequested(string presetId, bool enable)

    property var expandedPresets: ({})
    readonly property int collapsedMemberLimit: 5

    function memberInfo(item) {
        const mod = list.host.mods.find(entry => entry.key === item.modKey);
        const component = mod ? (mod.components || []).find(entry => entry.key === item.componentKey) : null;
        if (component) {
            return {
                found: true,
                displayName: mod.name + " · " + component.type,
                state: component.state || (component.enabled ? "enabled" : "disabled")
            };
        }
        return {
            found: false,
            displayName: item.name || item.componentKey || "",
            state: "missing"
        };
    }

    function visibleMembers(preset) {
        return list.expandedPresets[preset.id] === true ? preset.items : preset.items.slice(0, list.collapsedMemberLimit);
    }

    function togglePresetExpanded(presetId) {
        const next = Object.assign({}, list.expandedPresets);
        next[presetId] = list.expandedPresets[presetId] !== true;
        list.expandedPresets = next;
    }

    function presetInfo(preset) {
        let enabled = 0;
        let found = 0;
        for (const item of preset.items) {
            const info = list.memberInfo(item);
            if (info.found) {
                found++;
                if (info.state === "enabled")
                    enabled++;
            }
        }

        let state = "Missing mods";
        if (found === preset.items.length)
            state = found === 0 || enabled === 0 ? "Disabled" : enabled === found ? "Enabled" : "Partial";

        const modNames = preset.items.map(item => item.name.split(" · ")[0]);
        const conflict = list.findings.some(finding => (finding.sourceModIds || []).filter(name => modNames.includes(name)).length > 1);
        return {
            state,
            enabled,
            found,
            conflict
        };
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 24
        Layout.rightMargin: 24
        Layout.topMargin: 18
        Layout.bottomMargin: 8

        Label {
            Layout.fillWidth: true
            text: "Your presets"
            font.pixelSize: 15
            font.weight: Font.DemiBold
            color: list.theme.text
        }
        Caption {
            text: list.presets.length + (list.presets.length === 1 ? " preset" : " presets")
        }
    }

    ScrollView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.leftMargin: 24
        Layout.rightMargin: 24
        Layout.bottomMargin: 20
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: parent.width
            spacing: 2

            Repeater {
                model: list.presets
                delegate: ColumnLayout {
                    id: presetRow
                    required property var modelData
                    readonly property var info: list.presetInfo(modelData)
                    Layout.fillWidth: true
                    spacing: 8
                    Layout.topMargin: 8
                    Layout.bottomMargin: 8

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            text: presetRow.modelData.name
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            color: list.theme.text
                            elide: Text.ElideRight
                        }
                        Tag {
                            text: presetRow.info.state
                            ink: presetRow.info.state === "Missing mods" ? list.theme.gold : list.theme.muted
                        }
                        ActionButton {
                            text: "Delete"
                            implicitHeight: 28
                            onClicked: list.deleteRequested(presetRow.modelData.id)
                            Accessible.name: "Delete " + presetRow.modelData.name + " preset"
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        text: presetRow.modelData.items.length + (presetRow.modelData.items.length === 1 ? " mod" : " mods") + (presetRow.info.conflict ? " · Conflict found" : "")
                        color: list.theme.muted
                        font.pixelSize: 12
                    }
                    Repeater {
                        model: list.visibleMembers(presetRow.modelData)
                        delegate: RowLayout {
                            id: memberRow
                            required property var modelData
                            readonly property var info: list.memberInfo(modelData)
                            Layout.fillWidth: true
                            spacing: 8
                            Label {
                                Layout.fillWidth: true
                                text: memberRow.info.displayName
                                textFormat: Text.PlainText
                                color: memberRow.info.found ? list.theme.text : list.theme.muted
                                font.pixelSize: 13
                                elide: Text.ElideRight
                            }
                            Tag {
                                text: memberRow.info.state === "enabled" ? "Enabled" : memberRow.info.state === "disabled" ? "Disabled" : memberRow.info.state === "unlisted" ? "Unlisted" : memberRow.info.state === "unknown" ? "Unknown" : "Missing"
                                ink: memberRow.info.state === "enabled" ? list.theme.green : memberRow.info.state === "disabled" ? list.theme.muted : list.theme.gold
                            }
                        }
                    }
                    RowLayout {
                        visible: presetRow.modelData.items.length > list.collapsedMemberLimit
                        Layout.fillWidth: true
                        Item {
                            Layout.fillWidth: true
                        }
                        ActionButton {
                            objectName: "presetMembersToggle_" + presetRow.modelData.id
                            text: list.expandedPresets[presetRow.modelData.id] === true ? "Show fewer" : "Show more (" + (presetRow.modelData.items.length - list.collapsedMemberLimit) + " more)"
                            quiet: true
                            implicitHeight: 28
                            Accessible.name: list.expandedPresets[presetRow.modelData.id] === true ? "Show fewer mods in " + presetRow.modelData.name + " preset" : "Show all " + presetRow.modelData.items.length + " mods in " + presetRow.modelData.name + " preset"
                            onClicked: list.togglePresetExpanded(presetRow.modelData.id)
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            text: presetRow.info.state === "Partial" ? "Some mods are enabled" : presetRow.info.state === "Enabled" ? "All preset mods enabled" : "All preset mods disabled"
                            color: list.theme.muted
                        }
                        Switch {
                            visible: presetRow.info.state !== "Partial" && presetRow.info.state !== "Missing mods"
                            checkable: false
                            checked: presetRow.info.state === "Enabled"
                            enabled: !presetRow.info.conflict || checked
                            onClicked: list.stateChangeRequested(presetRow.modelData.id, !checked)
                            Accessible.name: "Enable " + presetRow.modelData.name + " preset"
                            Accessible.description: checked ? "All mods in this preset are enabled" : "All mods in this preset are disabled"
                        }
                        ActionButton {
                            visible: presetRow.info.state === "Partial"
                            text: "Choose all on/off…"
                            implicitHeight: 30
                            onClicked: list.stateChangeRequested(presetRow.modelData.id, true)
                            Accessible.name: "Choose whether to enable or disable all mods in " + presetRow.modelData.name
                        }
                    }
                    Rule {
                        Layout.fillWidth: true
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: list.presets.length === 0
                Layout.fillHeight: true
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                text: "No presets yet\n\nEnter a name above and save the current mod states to create your first group."
                color: list.theme.muted
                wrapMode: Text.WordWrap
                font.pixelSize: 14
                lineHeight: 1.35
            }
        }
    }
}
