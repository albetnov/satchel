pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: selection
    objectName: "presetMemberSelection"
    required property var theme
    required property var presets
    required property var items
    required property string presetName
    required property bool compact
    property string componentSearch: ""
    property var selectedComponents: ({})
    property bool hideIncludedMods: true

    signal saveRequested(var items)

    parent: Overlay.overlay
    anchors.centerIn: Overlay.overlay
    modal: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    width: Math.min(900, Overlay.overlay ? Overlay.overlay.width * 0.84 : 900)
    height: Math.min(620, Overlay.overlay ? Overlay.overlay.height * 0.82 : 620)
    padding: 24

    background: Rectangle {
        color: selection.theme.panel
        border.color: selection.theme.line
        radius: 8
    }

    function selectionKey(item) {
        return item.modKey + "\u001f" + item.componentKey;
    }

    function includedPresetNames(item) {
        return selection.presets
            .filter(preset => preset.items.some(saved => saved.modKey === item.modKey && saved.componentKey === item.componentKey))
            .map(preset => preset.name);
    }

    function availableItems() {
        return selection.items.filter(item => !selection.hideIncludedMods || includedPresetNames(item).length === 0);
    }

    function matchingItems() {
        return availableItems().filter(item => (item.name + " " + item.path).toLowerCase().includes(selection.componentSearch.toLowerCase()));
    }

    function openSelection() {
        const selected = {};
        for (const item of selection.items)
            selected[selectionKey(item)] = item.enabled && includedPresetNames(item).length === 0;
        selectedComponents = selected;
        componentSearch = "";
        hideIncludedMods = true;
        open();
    }

    function setHideIncludedMods(hide) {
        if (hide) {
            const selected = Object.assign({}, selection.selectedComponents);
            for (const item of selection.items) {
                if (includedPresetNames(item).length > 0)
                    selected[selectionKey(item)] = false;
            }
            selection.selectedComponents = selected;
        }
        selection.hideIncludedMods = hide;
    }

    function setAllAvailableToEnabled(enabledOnly) {
        const selected = {};
        for (const item of availableItems())
            selected[selectionKey(item)] = !enabledOnly || item.enabled;
        selection.selectedComponents = selected;
    }

    function clearSelection() {
        const selected = {};
        for (const item of selection.items)
            selected[selectionKey(item)] = false;
        selection.selectedComponents = selected;
    }

    function selectedItems() {
        return selection.items.filter(item => selection.selectedComponents[selectionKey(item)] === true);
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
                text: selection.selectedItems().length + " selected"
            }
        }
        Label {
            Layout.fillWidth: true
            text: "Enabled mods are selected by default. Add disabled mods if this preset should turn them on."
            color: selection.theme.muted
            wrapMode: Text.WordWrap
        }
        RowLayout {
            Layout.fillWidth: true
            CheckBox {
                text: "Hide mods already in a preset"
                checked: selection.hideIncludedMods
                onToggled: selection.setHideIncludedMods(checked)
                Accessible.name: "Hide mods already included in another preset"
            }
            Item { Layout.fillWidth: true }
        }
        RowLayout {
            Layout.fillWidth: true
            ActionButton {
                text: "Select enabled"
                quiet: true
                onClicked: selection.setAllAvailableToEnabled(true)
            }
            ActionButton {
                text: "Clear"
                quiet: true
                onClicked: selection.clearSelection()
            }
            Item { Layout.fillWidth: true }
            Field {
                Layout.preferredWidth: selection.compact ? 150 : 260
                placeholderText: "Filter mods"
                text: selection.componentSearch
                onTextEdited: selection.componentSearch = text
                Accessible.name: "Filter preset mod choices"
            }
        }
        Rule { Layout.fillWidth: true }
        Caption {
            Layout.fillWidth: true
            text: selection.hideIncludedMods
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
                    model: selection.matchingItems()
                    delegate: RowLayout {
                        id: memberRow
                        required property var modelData
                        Layout.fillWidth: true
                        CheckBox {
                            checked: selection.selectedComponents[selection.selectionKey(memberRow.modelData)] === true
                            onToggled: {
                                const selected = Object.assign({}, selection.selectedComponents);
                                selected[selection.selectionKey(memberRow.modelData)] = checked;
                                selection.selectedComponents = selected;
                            }
                            Accessible.name: memberRow.modelData.name + (memberRow.modelData.enabled ? ", currently enabled" : ", currently disabled")
                        }
                        Label {
                            Layout.fillWidth: true
                            text: memberRow.modelData.name
                            color: selection.theme.text
                            elide: Text.ElideRight
                        }
                        Tag {
                            text: memberRow.modelData.enabled ? "Enabled" : "Disabled"
                        }
                    }
                }
                Label {
                    Layout.fillWidth: true
                    visible: selection.matchingItems().length === 0
                    text: selection.hideIncludedMods && selection.availableItems().length === 0
                        ? "Every toggleable mod is already in a preset. Turn off the filter to include one here."
                        : "No toggleable mods match this filter."
                    color: selection.theme.muted
                }
            }
        }
        Rule { Layout.fillWidth: true }
        RowLayout {
            Layout.fillWidth: true
            Caption {
                Layout.fillWidth: true
                text: selection.presetName
            }
            ActionButton {
                text: "Cancel"
                quiet: true
                onClicked: selection.close()
            }
            ActionButton {
                text: "Save preset"
                primary: true
                enabled: selection.selectedItems().length > 0
                onClicked: selection.saveRequested(selection.selectedItems())
            }
        }
    }
}
