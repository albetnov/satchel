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
    property int pendingEnabledCount: 0
    property int pendingTotalCount: 0
    property string pendingPresetName: ""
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

    function componentItems() {
        const items = [];
        for (const mod of manager.host.mods) {
            for (const component of (mod.components || [])) {
                if (component.canToggle && (component.state === "enabled" || component.state === "disabled"))
                    items.push({
                        modKey: mod.key,
                        componentKey: component.key,
                        name: mod.name + " · " + component.type,
                        path: component.path,
                        enabled: component.state === "enabled"
                    });
            }
        }
        return items;
    }

    function savePreset(items) {
        const name = presetName.trim();
        if (!name || !manager.host.mods.length || !items.length)
            return;
        if (!modController.savePresets(manager.presets.concat([
            {
                id: Date.now().toString(),
                name,
                items
            }
        ])))
            return;
        manager.presetName = "";
        memberSelection.close();
    }

    function requestPresetState(presetId, enable) {
        const preset = manager.presets.find(entry => entry.id === presetId);
        if (!preset)
            return;
        const info = presetList.presetInfo(preset);
        pendingPresetId = preset.id;
        pendingEnable = enable;
        pendingWasPartial = info.state === "Partial";
        pendingEnabledCount = info.enabled;
        pendingTotalCount = preset.items.length;
        pendingPresetName = preset.name;
        stateConfirmation.open();
    }

    function applyPreset(enable) {
        const preset = manager.presets.find(entry => entry.id === manager.pendingPresetId);
        if (!preset)
            return;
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

        Rule {
            Layout.fillWidth: true
        }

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
                    onClicked: memberSelection.openSelection()
                }
            }
        }

        Rule {
            Layout.fillWidth: true
        }

        PresetList {
            id: presetList
            Layout.fillWidth: true
            Layout.fillHeight: true
            host: manager.host
            theme: manager.theme
            presets: manager.presets
            findings: conflictController.result.findings || []
            onDeleteRequested: presetId => modController.savePresets(manager.presets.filter(entry => entry.id !== presetId))
            onStateChangeRequested: (presetId, enable) => manager.requestPresetState(presetId, enable)
        }
    }

    PresetMemberSelection {
        id: memberSelection
        theme: manager.theme
        presets: manager.presets
        items: manager.componentItems()
        presetName: manager.presetName
        compact: manager.compact
        onSaveRequested: items => manager.savePreset(items)
    }

    PresetStateDialog {
        id: stateConfirmation
        theme: manager.theme
        presetName: manager.pendingPresetName
        totalCount: manager.pendingTotalCount
        enabledCount: manager.pendingEnabledCount
        pendingEnable: manager.pendingEnable
        partial: manager.pendingWasPartial
        onStateSelected: enable => {
            manager.applyPreset(enable);
            stateConfirmation.close();
        }
    }
}
