pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: manager
    objectName: "presetManager"
    required property var host
    required property var theme
    readonly property var presets: modController.presets
    property string presetName: ""
    property string pendingPresetId: ""
    property bool pendingEnable: true
    property bool pendingWasPartial: false
    property string componentSearch: ""
    property var selectedComponents: ({})
    property bool hideIncludedMods: true
    property int presetCount: presets.length
    readonly property bool compact: width < 560

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Overlay.overlay ? Math.max(0, Math.min(1080, Overlay.overlay.width * 0.88)) : 1080
    height: Math.min(590, Overlay.overlay ? Overlay.overlay.height - 48 : 590)
    padding: 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    background: Rectangle {
        color: manager.theme.panel
        border.color: manager.theme.line
        radius: 8
    }

    function presetState(preset) {
        let enabled = 0;
        let found = 0;
        for (const item of preset.items) {
            const mod = manager.host.mods.find(entry => entry.key === item.modKey);
            const component = mod ? (mod.components || []).find(entry => entry.key === item.componentKey) : null;
            if (component) {
                found++;
                if (component.state === "enabled") enabled++;
            }
        }
        if (found < preset.items.length) return "Missing mods";
        return found === 0 || enabled === 0 ? "Disabled" : enabled === found ? "Enabled" : "Partial";
    }

    function enabledCount(preset) {
        let enabled = 0;
        for (const item of preset.items) {
            const mod = manager.host.mods.find(entry => entry.key === item.modKey);
            const component = mod ? (mod.components || []).find(entry => entry.key === item.componentKey) : null;
            if (component && component.state === "enabled") enabled++;
        }
        return enabled;
    }

    function componentItems() {
        const items = [];
        for (const mod of manager.host.mods) {
            for (const component of (mod.components || [])) {
                if (component.canToggle && (component.state === "enabled" || component.state === "disabled"))
                    items.push({modKey: mod.key, componentKey: component.key, name: mod.name + " · " + component.type, path: component.path, enabled: component.state === "enabled"});
            }
        }
        return items;
    }

    function selectionKey(item) {
        return item.modKey + "\u001f" + item.componentKey;
    }

    function includedPresetNames(item) {
        return manager.presets
            .filter(preset => preset.items.some(saved => saved.modKey === item.modKey && saved.componentKey === item.componentKey))
            .map(preset => preset.name);
    }

    function availableComponentItems() {
        return componentItems().filter(item => !manager.hideIncludedMods || includedPresetNames(item).length === 0);
    }

    function matchingComponentItems() {
        return availableComponentItems().filter(item => (item.name + " " + item.path).toLowerCase().includes(manager.componentSearch.toLowerCase()));
    }

    function setHideIncludedMods(hide) {
        if (hide) {
            const selection = Object.assign({}, manager.selectedComponents);
            for (const item of componentItems()) {
                if (includedPresetNames(item).length > 0)
                    selection[selectionKey(item)] = false;
            }
            manager.selectedComponents = selection;
        }
        manager.hideIncludedMods = hide;
    }

    function beginSelection() {
        const selection = {};
        for (const item of componentItems())
            selection[selectionKey(item)] = item.enabled && includedPresetNames(item).length === 0;
        selectedComponents = selection;
        componentSearch = "";
        selectionPopup.open();
    }

    function savePreset() {
        const name = presetName.trim();
        if (!name || !manager.host.mods.length) return;
        const items = componentItems().filter(item => manager.selectedComponents[selectionKey(item)]);
        if (!items.length) return;
        if (!modController.savePresets(manager.presets.concat([{id: Date.now().toString(), name, items}])))
            return;
        manager.presetName = "";
        manager.selectedComponents = ({});
        selectionPopup.close();
    }

    function conflictingPreset(preset) {
        const findings = conflictController.result.findings || [];
        const names = preset.items.map(item => item.name.split(" · ")[0]);
        return findings.some(finding => (finding.sourceModIds || []).filter(name => names.includes(name)).length > 1);
    }

    function requestPresetState(preset, enable) {
        pendingPresetId = preset.id;
        pendingEnable = enable;
        pendingWasPartial = presetState(preset) === "Partial";
        presetConfirm.open();
    }

    function applyPreset(enable) {
        const preset = manager.presets.find(entry => entry.id === manager.pendingPresetId);
        if (!preset) return;
        for (const item of preset.items) {
            const mod = manager.host.mods.find(entry => entry.key === item.modKey);
            const component = mod ? (mod.components || []).find(entry => entry.key === item.componentKey) : null;
            if (component && component.canToggle && (component.state === "enabled") !== enable)
                modController.setModComponentEnabled(item.modKey, item.componentKey, enable);
        }
    }

    ColumnLayout {
            anchors.fill: parent
            spacing: 0
            ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: 24
            spacing: 8
            RowLayout {
                Layout.fillWidth: true
                Heading {
                    Layout.fillWidth: true
                    text: "Mod presets"
                    font.pixelSize: 27
                }
                ActionButton {
                    text: "Close"
                    quiet: true
                    implicitHeight: 32
                    onClicked: manager.close()
                }
            }
            Label {
                Layout.fillWidth: true
                text: "Group mods into loadouts. Each preset remembers its mods and their current states."
                wrapMode: Text.WordWrap
                color: manager.theme.muted
            }
            }
            Rule { Layout.fillWidth: true }
            ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: 24
            spacing: 10
            Label {
                text: "Create preset"
                font.pixelSize: 15
                font.weight: Font.DemiBold
                color: manager.theme.text
            }
            Flow {
                Layout.fillWidth: true
                spacing: 10
                Field {
                    width: manager.compact ? manager.width - 64 : 390
                    placeholderText: "Preset name, e.g. Essentials"
                    text: manager.presetName
                    onTextEdited: manager.presetName = text
                    Accessible.name: "New mod preset name"
                }
                ActionButton {
                    text: "Choose mods"
                    primary: true
                    enabled: manager.host.mods.length > 0 && manager.presetName.trim().length > 0
                    onClicked: manager.beginSelection()
                }
            }
            }
            Rule { Layout.fillWidth: true }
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
                color: manager.theme.text
            }
            Caption {
                text: manager.presetCount + (manager.presetCount === 1 ? " preset" : " presets")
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
                    model: manager.presets
                    delegate: ColumnLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 8
                        Layout.topMargin: 8
                        Layout.bottomMargin: 8
                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                Layout.fillWidth: true
                                text: modelData.name
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                                color: manager.theme.text
                                elide: Text.ElideRight
                            }
                            Tag {
                                text: manager.presetState(modelData)
                                ink: manager.presetState(modelData) === "Missing mods" ? manager.theme.gold : manager.theme.muted
                            }
                            ActionButton {
                                text: "Delete"
                                implicitHeight: 28
                                onClicked: modController.savePresets(manager.presets.filter(entry => entry.id !== modelData.id))
                                Accessible.name: "Delete " + modelData.name + " preset"
                            }
                        }
                        Label {
                            Layout.fillWidth: true
                            text: modelData.items.length + (modelData.items.length === 1 ? " mod" : " mods") + (manager.conflictingPreset(modelData) ? " · Conflict found" : "")
                            color: manager.theme.muted
                            font.pixelSize: 12
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                Layout.fillWidth: true
                                text: manager.presetState(modelData) === "Partial" ? "Some mods are enabled" : manager.presetState(modelData) === "Enabled" ? "All preset mods enabled" : "All preset mods disabled"
                                color: manager.theme.muted
                            }
                            Switch {
                                visible: manager.presetState(modelData) !== "Partial" && manager.presetState(modelData) !== "Missing mods"
                                checkable: false
                                checked: manager.presetState(modelData) === "Enabled"
                                enabled: !manager.conflictingPreset(modelData) || checked
                                onClicked: manager.requestPresetState(modelData, !checked)
                                Accessible.name: "Enable " + modelData.name + " preset"
                                Accessible.description: checked ? "All mods in this preset are enabled" : "All mods in this preset are disabled"
                            }
                            ActionButton {
                                visible: manager.presetState(modelData) === "Partial"
                                text: "Choose all on/off…"
                                implicitHeight: 30
                                onClicked: manager.requestPresetState(modelData, true)
                                Accessible.name: "Choose whether to enable or disable all mods in " + modelData.name
                            }
                        }
                        Rule { Layout.fillWidth: true }
                    }
                }
                Label {
                    Layout.fillWidth: true
                    visible: manager.presets.length === 0
                    Layout.fillHeight: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    text: "No presets yet\n\nEnter a name above and save the current mod states to create your first group."
                    color: manager.theme.muted
                    wrapMode: Text.WordWrap
                    font.pixelSize: 14
                    lineHeight: 1.35
                }
            }
        }
    }

    Popup {
        id: selectionPopup
        objectName: "presetMemberSelection"
        parent: Overlay.overlay
        anchors.centerIn: Overlay.overlay
        modal: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        width: Math.min(900, Overlay.overlay ? Overlay.overlay.width * 0.84 : 900)
        height: Math.min(620, Overlay.overlay ? Overlay.overlay.height * 0.82 : 620)
        padding: 24
        background: Rectangle {
            color: manager.theme.panel
            border.color: manager.theme.line
            radius: 8
        }
        ColumnLayout {
            anchors.fill: parent
            spacing: 14
            RowLayout {
                Layout.fillWidth: true
                Heading {
                    Layout.fillWidth: true
                    text: "Choose preset mods"
                    font.pixelSize: 24
                }
                Caption {
                    text: Object.values(manager.selectedComponents).filter(selected => selected).length + " selected"
                }
            }
            Label {
                Layout.fillWidth: true
                text: "Enabled mods are selected by default. Add disabled mods if this preset should turn them on."
                color: manager.theme.muted
                wrapMode: Text.WordWrap
            }
            RowLayout {
                Layout.fillWidth: true
                CheckBox {
                    text: "Hide mods already in a preset"
                    checked: manager.hideIncludedMods
                    onToggled: manager.setHideIncludedMods(checked)
                    Accessible.name: "Hide mods already included in another preset"
                }
                Item { Layout.fillWidth: true }
            }
            RowLayout {
                Layout.fillWidth: true
                ActionButton {
                    text: "Select enabled"
                    quiet: true
                    onClicked: {
                        const selection = {};
                        for (const item of manager.availableComponentItems()) selection[manager.selectionKey(item)] = item.enabled;
                        manager.selectedComponents = selection;
                    }
                }
                ActionButton {
                    text: "Clear"
                    quiet: true
                    onClicked: {
                        const selection = {};
                        for (const item of manager.componentItems()) selection[manager.selectionKey(item)] = false;
                        manager.selectedComponents = selection;
                    }
                }
                Item { Layout.fillWidth: true }
                Field {
                    Layout.preferredWidth: manager.compact ? 150 : 260
                    placeholderText: "Filter mods"
                    text: manager.componentSearch
                    onTextEdited: manager.componentSearch = text
                    Accessible.name: "Filter preset mod choices"
                }
            }
            Rule { Layout.fillWidth: true }
            Caption {
                Layout.fillWidth: true
                text: manager.hideIncludedMods
                    ? "Already included mods are hidden. Turn off the filter to allow overlap."
                    : "Mods may appear in more than one preset."
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                ColumnLayout {
                    width: parent.width
                    Repeater {
                        model: manager.matchingComponentItems()
                        delegate: RowLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            CheckBox {
                                checked: manager.selectedComponents[manager.selectionKey(modelData)] === true
                                onToggled: {
                                    const selection = Object.assign({}, manager.selectedComponents);
                                    selection[manager.selectionKey(modelData)] = checked;
                                    manager.selectedComponents = selection;
                                }
                                Accessible.name: modelData.name + (modelData.enabled ? ", currently enabled" : ", currently disabled")
                            }
                            Label {
                                Layout.fillWidth: true
                                text: modelData.name
                                color: manager.theme.text
                                elide: Text.ElideRight
                            }
                            Tag {
                                text: modelData.enabled ? "Enabled" : "Disabled"
                            }
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: manager.matchingComponentItems().length === 0
                        text: manager.hideIncludedMods && manager.availableComponentItems().length === 0
                            ? "Every toggleable mod is already in a preset. Turn off the filter to include one here."
                            : "No toggleable mods match this filter."
                        color: manager.theme.muted
                    }
                }
            }
            Rule { Layout.fillWidth: true }
            RowLayout {
                Layout.fillWidth: true
                Caption {
                    Layout.fillWidth: true
                    text: manager.presetName
                }
                ActionButton {
                    text: "Cancel"
                    quiet: true
                    onClicked: selectionPopup.close()
                }
                ActionButton {
                    text: "Save preset"
                    primary: true
                    enabled: Object.values(manager.selectedComponents).some(selected => selected)
                    onClicked: manager.savePreset()
                }
            }
        }
    }

    Dialog {
        id: presetConfirm
        modal: true
        anchors.centerIn: Overlay.overlay
        title: "Set preset state"
        width: Math.min(480, Overlay.overlay ? Overlay.overlay.width - 40 : 480)
        padding: 20
        background: Rectangle {
            color: manager.theme.panel
            border.color: manager.theme.line
            radius: 8
        }
        contentItem: ColumnLayout {
            Label {
                Layout.fillWidth: true
                text: {
                    const preset = manager.presets.find(entry => entry.id === manager.pendingPresetId);
                    if (!preset) return "Choose a preset state.";
                    return manager.pendingWasPartial
                        ? enabledCount(preset) + " of " + preset.items.length + " mods in “" + preset.name + "” are enabled. Choose whether to enable or disable all " + preset.items.length + " mods."
                        : "This will " + (manager.pendingEnable ? "enable" : "disable") + " all " + preset.items.length + " mods in “" + preset.name + "”.";
                }
                wrapMode: Text.WordWrap
                color: manager.theme.text
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                ActionButton {
                    Layout.preferredWidth: 124
                    text: "Enable all"
                    primary: true
                    onClicked: {
                        manager.applyPreset(true);
                        presetConfirm.close();
                    }
                    visible: manager.pendingWasPartial || manager.pendingEnable
                }
                ActionButton {
                    Layout.preferredWidth: 124
                    text: "Disable all"
                    visible: manager.pendingWasPartial || !manager.pendingEnable
                    onClicked: {
                        manager.applyPreset(false);
                        presetConfirm.close();
                    }
                }
                ActionButton {
                    Layout.preferredWidth: 92
                    text: "Cancel"
                    quiet: true
                    onClicked: presetConfirm.close()
                }
            }
        }
    }
}
