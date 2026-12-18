pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: selector
    required property var theme
    property var mods: []
    property var selectedKeys: []
    property bool selectionEnabled: true
    property var statusMap: ({})
    property int collapsedLimit: 6
    property string emptyText: "No installed mods are available to target yet."
    property string searchPlaceholder: "Search target mods…"
    property string searchText: ""
    property bool expanded: false

    signal selectionToggled(string modKey, bool checked)

    function isSelected(key) {
        return (selector.selectedKeys || []).indexOf(key) >= 0;
    }

    function filteredMods() {
        const query = selector.searchText.trim().toLowerCase();
        const all = selector.mods || [];
        if (query.length === 0)
            return all;
        return all.filter(mod => {
            const components = mod.components || [];
            const searchable = [mod.name || "", mod.stem || "", mod.type || "", mod.path || "", mod.pluginTargetRoot || ""].concat(components.map(component => component.path || "")).join(" ").toLowerCase();
            return searchable.indexOf(query) >= 0;
        });
    }

    function visibleMods() {
        const filtered = selector.filteredMods();
        return selector.expanded ? filtered : filtered.slice(0, selector.collapsedLimit);
    }

    function statusFor(key) {
        return (selector.statusMap || {})[key] || ({});
    }

    function statusInk(tone) {
        if (tone === "gold")
            return selector.theme.gold;
        if (tone === "green")
            return selector.theme.green;
        return selector.theme.muted;
    }

    function rootLabel(mod) {
        return mod.pluginTargetRoot === "." ? "Game root (single-file mod)" : mod.pluginTargetRoot;
    }

    Field {
        Layout.fillWidth: true
        text: selector.searchText
        placeholderText: selector.searchPlaceholder
        onTextEdited: selector.searchText = text
        Accessible.name: "Search target mods"
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 0

        Repeater {
            model: selector.visibleMods()
            delegate: ColumnLayout {
                id: targetRow
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 8
                    Layout.bottomMargin: 8
                    spacing: 10

                    CheckBox {
                        visible: selector.selectionEnabled
                        checked: selector.isSelected(targetRow.modelData.key)
                        enabled: selector.selectionEnabled
                        onToggled: {
                            if (checked !== selector.isSelected(targetRow.modelData.key))
                                selector.selectionToggled(targetRow.modelData.key, checked);
                        }
                        Accessible.name: "Map plugin into " + targetRow.modelData.name
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label {
                                Layout.fillWidth: true
                                text: targetRow.modelData.name
                                color: selector.theme.text
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }
                            Tag {
                                visible: !!selector.statusFor(targetRow.modelData.key).text
                                text: selector.statusFor(targetRow.modelData.key).text || ""
                                ink: selector.statusInk(selector.statusFor(targetRow.modelData.key).tone)
                            }
                            Tag {
                                text: targetRow.modelData.type === "Mixed" ? targetRow.modelData.bundleLabel || "ASI + LML" : targetRow.modelData.type
                            }
                        }
                        Caption {
                            Layout.fillWidth: true
                            text: "Root · " + selector.rootLabel(targetRow.modelData)
                            font.family: selector.theme.mono
                            elide: Text.ElideMiddle
                        }
                    }
                }
                Rule {}
            }
        }

        Caption {
            visible: selector.visibleMods().length === 0
            Layout.fillWidth: true
            Layout.topMargin: 8
            Layout.bottomMargin: 8
            text: (selector.mods || []).length === 0 ? selector.emptyText : "No target mods match this search."
        }

        ActionButton {
            visible: selector.filteredMods().length > selector.collapsedLimit
            Layout.alignment: Qt.AlignLeft
            Layout.topMargin: 8
            quiet: true
            text: selector.expanded ? "Show fewer" : "Show more (" + (selector.filteredMods().length - selector.collapsedLimit) + " more)"
            onClicked: selector.expanded = !selector.expanded
            Accessible.name: selector.expanded ? "Show fewer target mods" : "Show all " + selector.filteredMods().length + " target mods"
        }
    }
}
