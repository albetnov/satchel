pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    required property var host
    required property var theme
    property bool editingNexusLink: false
    property string nexusLinkDraft: ""
    property string nexusLinkError: ""
    property string nexusEditingKey: ""
    readonly property var selectedNexus: page.host.selectedMod.nexus || ({})
    readonly property string selectedNexusModId: String(page.selectedNexus.modId || "")
    readonly property bool readerMatches: page.selectedNexusModId.length > 0 && String(nexusModsController.readerModId || "") === page.selectedNexusModId
    readonly property var nexusReaderDetail: page.readerMatches ? nexusModsController.readerDetail : ({})

    function nexusUrl(nexus) {
        const modId = String(nexus.modId || "");
        return /^[0-9]+$/.test(modId) ? "https://www.nexusmods.com/reddeadredemption2/mods/" + modId : "";
    }

    function beginNexusEdit() {
        const nexus = page.host.selectedMod.nexus || ({});
        page.nexusEditingKey = page.host.selectedMod.key || "";
        page.nexusLinkDraft = nexus.sourceUrl || "";
        page.nexusLinkError = "";
        page.editingNexusLink = true;
        nexusLinkField.forceActiveFocus();
    }

    function cancelNexusEdit() {
        page.editingNexusLink = false;
        page.nexusLinkDraft = "";
        page.nexusLinkError = "";
        page.nexusEditingKey = "";
    }

    function saveNexusLink() {
        if (page.nexusEditingKey !== page.host.selectedMod.key) {
            page.cancelNexusEdit();
            return;
        }
        if (modController.setNexusAssociation(page.nexusEditingKey, page.nexusLinkDraft)) {
            page.cancelNexusEdit();
            page.host.flash("Nexus page linked.");
            page.syncNexusReader();
        } else {
            page.nexusLinkError = modController.error || "Could not save this Nexus link.";
        }
    }

    function openNexusVersions() {
        const nexus = page.host.selectedMod.nexus || ({});
        if (!nexus.modId || !nexusModsController.showModDetailsById(String(nexus.modId), String(nexus.fileId || ""))) {
            page.host.flash("This mod does not have a valid Nexus source association.");
            return;
        }
        page.host.navigateToPage(5);
    }

    function syncNexusReader() {
        if (!page.visible)
            return;
        const modId = String((page.host.selectedMod.nexus || {}).modId || "");
        if (/^[0-9]+$/.test(modId))
            nexusModsController.loadReaderMod(modId);
    }

    Component.onCompleted: page.syncNexusReader()
    onVisibleChanged: {
        if (visible)
            page.syncNexusReader();
    }
    onHostChanged: {
        page.cancelNexusEdit();
        page.syncNexusReader();
    }
    Connections {
        target: page.host
        function onSelectedModChanged() {
            page.cancelNexusEdit();
            page.syncNexusReader();
        }
    }

    function associatedRows() {
        const mod = page.host.selectedMod;
        if (!mod.key)
            return [];
        const components = mod.components || [];
        const rows = components.length > 0 ? components.map(component => ({
                    label: component.path,
                    detail: (component.type === "ASI" ? "ASI plugin" : component.type === "ROOT" ? "Game-root folder" : component.type === "REPLACE" ? "Direct LML replace file" : component.type === "STREAM" ? "Direct LML stream file" : "LML folder") + (mod.imported ? " · imported" : " · detected"),
                    kind: "entry"
                })) : [
            {
                label: mod.path,
                detail: (mod.type === "ASI" ? "ASI plugin" : mod.type === "ROOT" ? "Game-root folder" : (mod.type === "REPLACE" || mod.type === "STREAM") ? "Direct LML file" : "LML folder") + (mod.imported ? " · imported" : " · inferred"),
                kind: "entry"
            }
        ];
        for (const kind of ["ini", "log"]) {
            const path = mod[kind + "Path"] || "";
            if (path)
                rows.push({
                    label: path,
                    detail: (mod[kind + "Source"] === "manual" ? "Manually associated" : mod[kind + "Source"] === "package" ? "Imported with mod" : "Association inferred") + (kind === "ini" ? " · configuration" : " · log"),
                    kind: kind,
                    source: mod[kind + "Source"]
                });
        }
        return rows;
    }

    Dialog {
        id: associationDialog
        anchors.centerIn: parent
        modal: true
        title: "Associate " + (associationKind === "ini" ? "configuration file" : "log file")
        standardButtons: Dialog.Ok | Dialog.Cancel
        property string associationKind: "ini"
        property var associationCandidates: []
        onAccepted: {
            if (filePicker.currentIndex >= 0)
                modController.associateFile(page.host.selectedMod.key, associationKind, associationCandidates[filePicker.currentIndex].path);
        }
        contentItem: ColumnLayout {
            spacing: 12
            Label {
                text: "Choose a scanned file. Satchel will save this association for the selected game folder."
                color: page.theme.text
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            ComboBox {
                id: filePicker
                Layout.fillWidth: true
                textRole: "path"
                model: associationDialog.associationCandidates
                enabled: count > 0
                Accessible.name: "Scanned files to associate"
            }
            Label {
                visible: associationDialog.associationCandidates.length === 0
                text: "No matching files were found. Rescan after adding the file."
                color: page.theme.muted
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }
    }

    ScrollView {
        anchors.fill: parent

        clip: true
        contentWidth: availableWidth
        ColumnLayout {
            width: parent.width
            spacing: 18
            Item {
                implicitHeight: 8
            }
            Heading {
                visible: (page.host.selectedMod.modifiedByPlugins || []).length > 0
                text: "Modified by plugins"
                font.pixelSize: 23
                Layout.leftMargin: 32
            }
            ColumnLayout {
                visible: (page.host.selectedMod.modifiedByPlugins || []).length > 0
                Layout.leftMargin: 32
                Layout.rightMargin: 32
                Layout.fillWidth: true
                spacing: 8
                Caption {
                    text: "Plugins applied to this mod. Open a plugin to review mappings, re-apply, or revert its changes."
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
                Repeater {
                    model: page.host.selectedMod.modifiedByPlugins || []
                    delegate: RowLayout {
                        id: pluginRow
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 10
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                Layout.fillWidth: true
                                text: pluginRow.modelData.name
                                color: page.theme.text
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }
                            Caption {
                                text: pluginRow.modelData.status === "outdated" ? "Applied · mappings changed since last apply" : "Applied"
                                color: pluginRow.modelData.status === "outdated" ? page.theme.gold : page.theme.muted
                            }
                        }
                        Tag {
                            text: pluginRow.modelData.status === "outdated" ? "Out of date" : "Applied"
                            ink: pluginRow.modelData.status === "outdated" ? page.theme.gold : page.theme.green
                        }
                        ActionButton {
                            text: "Open plugin"
                            quiet: true
                            onClicked: {
                                const modIndex = (page.host.mods || []).findIndex(mod => mod.key === pluginRow.modelData.key);
                                if (modIndex >= 0)
                                    page.host.openModOverview(modIndex);
                            }
                            Accessible.name: "Open plugin " + pluginRow.modelData.name
                        }
                    }
                }
            }
            Rule {
                visible: (page.host.selectedMod.modifiedByPlugins || []).length > 0
                Layout.leftMargin: 32
                Layout.rightMargin: 32
                Layout.topMargin: 8
            }
            Heading {
                text: "Nexus source"
                font.pixelSize: 23
                Layout.leftMargin: 32
            }
            ColumnLayout {
                visible: !page.editingNexusLink && !page.host.selectedMod.nexus?.modId
                Layout.leftMargin: 32
                Layout.rightMargin: 32
                Layout.fillWidth: true
                spacing: 10
                Caption {
                    text: "Link this mod to its RDR2 Nexus page to reopen the source and review its file versions."
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
                ActionButton {
                    text: "Associate Nexus page"
                    enabled: !!page.host.selectedMod.key && !modController.scanning && !modController.importing && !modController.inspecting && !modController.deleting
                    onClicked: page.beginNexusEdit()
                }
            }
            ColumnLayout {
                visible: !page.editingNexusLink && !!page.host.selectedMod.nexus?.modId
                Layout.leftMargin: 32
                Layout.rightMargin: 32
                Layout.fillWidth: true
                spacing: 8
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Text {
                            readonly property var nexus: page.host.selectedMod.nexus || ({})
                            text: page.readerMatches && !!page.nexusReaderDetail.name ? page.nexusReaderDetail.name : "Nexus mod #" + nexus.modId
                            color: page.theme.text
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            Layout.fillWidth: true
                        }
                        Caption {
                            readonly property var detail: page.nexusReaderDetail
                            visible: page.readerMatches && !nexusModsController.readerLoading && !nexusModsController.readerError.length && (!!detail.author || !!detail.category || !!detail.version)
                            text: [detail.author ? "by " + detail.author : "", detail.category || "", detail.version ? "v" + detail.version : ""].filter(Boolean).join("  ·  ")
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                        }
                        Caption {
                            readonly property var nexus: page.host.selectedMod.nexus || ({})
                            visible: !!nexus.fileName || !!nexus.version || !!nexus.fileGroupName
                            text: [nexus.fileName, nexus.version ? "Version " + nexus.version : "", nexus.fileGroupName].filter(Boolean).join(" · ")
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                        }
                        Caption {
                            text: "Installed file version is not recorded; compare available files manually."
                            visible: !((page.host.selectedMod.nexus || {}).fileId && (page.host.selectedMod.nexus || {}).versionId)
                            color: page.theme.gold
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                        }
                        Caption {
                            text: page.nexusUrl(page.host.selectedMod.nexus || ({}))
                            font.family: page.theme.mono
                            elide: Text.ElideMiddle
                            Layout.fillWidth: true
                        }
                    }
                    RowLayout {
                        spacing: 6
                        ActionButton {
                            text: "Open Nexus"
                            quiet: true
                            onClicked: Qt.openUrlExternally(page.nexusUrl(page.host.selectedMod.nexus || ({})))
                        }
                        ActionButton {
                            text: "Update"
                            primary: true
                            enabled: !modController.scanning && !modController.importing && !modController.inspecting && !modController.deleting && !modFileController.iniDirty
                            onClicked: page.openNexusVersions()
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    ActionButton {
                        text: "Change link"
                        quiet: true
                        enabled: !modController.scanning && !modController.importing && !modController.inspecting && !modController.deleting
                        onClicked: page.beginNexusEdit()
                    }
                    ActionButton {
                        text: "Remove link"
                        quiet: true
                        enabled: !modController.scanning && !modController.importing && !modController.inspecting && !modController.deleting
                        onClicked: {
                            if (modController.clearNexusAssociation(page.host.selectedMod.key))
                                page.host.flash("Nexus link removed.");
                            else
                                page.host.flash(modController.error || "Could not remove this Nexus link.");
                        }
                    }
                }
            }
            ColumnLayout {
                visible: page.editingNexusLink
                Layout.leftMargin: 32
                Layout.rightMargin: 32
                Layout.fillWidth: true
                spacing: 8
                Caption {
                    text: "Paste the RDR2 mod page URL from nexusmods.com. Satchel saves the canonical page link."
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
                Field {
                    id: nexusLinkField
                    Layout.fillWidth: true
                    text: page.nexusLinkDraft
                    placeholderText: "https://www.nexusmods.com/reddeadredemption2/mods/123"
                    Accessible.name: "RDR2 Nexus mod page URL"
                    onTextEdited: page.nexusLinkDraft = text
                    onAccepted: page.saveNexusLink()
                    Keys.onEscapePressed: page.cancelNexusEdit()
                }
                Caption {
                    visible: page.nexusLinkError.length > 0
                    text: page.nexusLinkError
                    color: page.theme.gold
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
                RowLayout {
                    ActionButton {
                        text: "Save link"
                        primary: true
                        enabled: page.nexusLinkDraft.trim().length > 0 && !modController.scanning && !modController.importing && !modController.inspecting && !modController.deleting
                        onClicked: page.saveNexusLink()
                    }
                    ActionButton {
                        text: "Cancel"
                        quiet: true
                        onClicked: page.cancelNexusEdit()
                    }
                }
            }
            Rule {
                visible: !!page.selectedNexusModId
                Layout.leftMargin: 32
                Layout.rightMargin: 32
                Layout.topMargin: 8
            }
            NexusDescriptionReader {
                visible: !!page.selectedNexusModId
                Layout.fillWidth: true
                Layout.leftMargin: 32
                Layout.rightMargin: 32
                detail: page.nexusReaderDetail
                loading: !page.readerMatches || nexusModsController.readerLoading
                error: page.readerMatches ? nexusModsController.readerError : ""
                onRetryRequested: nexusModsController.retryReaderMod()
            }
            Caption {
                visible: !!page.selectedNexusModId && page.readerMatches && !!page.nexusReaderDetail.isSample
                Layout.leftMargin: 32
                Layout.rightMargin: 32
                Layout.fillWidth: true
                text: "Fictional Nexus mod details shown for visual review."
            }
            Rule {
                Layout.leftMargin: 32
                Layout.rightMargin: 32
                Layout.topMargin: 8
            }
            Heading {
                text: "Associated files"
                font.pixelSize: 23
                Layout.leftMargin: 32
            }
            Caption {
                text: "Review associated files and adjust links when needed."
                Layout.leftMargin: 32
                Layout.rightMargin: 32
                Layout.fillWidth: true
            }
            Repeater {
                model: page.associatedRows()
                delegate: RowLayout {
                    id: fileRow

                    required property var modelData
                    Layout.fillWidth: true
                    Layout.leftMargin: 32
                    Layout.rightMargin: 32
                    Layout.bottomMargin: 10
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Text {
                            text: fileRow.modelData.label
                            font.family: page.theme.mono
                            font.pixelSize: 13
                            color: page.theme.text
                            elide: Text.ElideMiddle
                            Layout.fillWidth: true
                        }
                        Caption {
                            text: fileRow.modelData.detail
                        }
                    }
                    ActionButton {
                        visible: fileRow.modelData.kind === "ini" || fileRow.modelData.kind === "log"
                        enabled: !modFileController.iniDirty
                        text: fileRow.modelData.source === "manual" ? "Reset" : "Change"
                        onClicked: {
                            if (fileRow.modelData.source === "manual")
                                modController.clearAssociation(page.host.selectedMod.key, fileRow.modelData.kind);
                            else {
                                associationDialog.associationKind = fileRow.modelData.kind;
                                associationDialog.associationCandidates = modController.candidateFiles.filter(file => file.kind === fileRow.modelData.kind);
                                associationDialog.open();
                            }
                        }
                    }
                }
            }
            Rule {
                Layout.leftMargin: 32
                Layout.rightMargin: 32
            }
            Caption {
                text: "Scanned files can be associated by filename or chosen manually."
                Layout.leftMargin: 32
                Layout.rightMargin: 32
                Layout.bottomMargin: 24
                Layout.fillWidth: true
            }
            RowLayout {
                Layout.leftMargin: 32
                Layout.rightMargin: 32
                ActionButton {
                    text: "Associate INI"
                    visible: !page.host.selectedMod.iniPath
                    enabled: !modFileController.iniDirty
                    onClicked: {
                        associationDialog.associationKind = "ini";
                        associationDialog.associationCandidates = modController.candidateFiles.filter(file => file.kind === "ini");
                        associationDialog.open();
                    }
                }
                ActionButton {
                    text: "Associate log"
                    visible: !page.host.selectedMod.logPath
                    enabled: !modFileController.iniDirty
                    onClicked: {
                        associationDialog.associationKind = "log";
                        associationDialog.associationCandidates = modController.candidateFiles.filter(file => file.kind === "log");
                        associationDialog.open();
                    }
                }
            }
        }
    }
}
