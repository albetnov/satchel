pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: flow
    objectName: "packageImport"
    required property var host
    required property var theme
    property string packagePath: ""
    property string packageName: ""
    property string packageTarget: ""
    property string packageFolderSelection: ""
    property bool packageFolderSelectionEnabled: false
    property string nexusLinkText: ""
    property string packageErrorTitle: ""
    property string packageError: ""
    property string packageBackupPath: ""
    property var packagePreview: ({})
    readonly property bool hasFomod: !!(packagePreview.fomod && packagePreview.fomod.steps)
    readonly property var targetChoices: {
        const choices = [
            {
                key: "ASI",
                label: "ASI · game root"
            },
            {
                key: "LML",
                label: "LML · lml folder"
            },
            {
                key: "MIXED",
                label: "ASI + LML · mixed package"
            }
        ];
        if (flow.hasFomod)
            choices.push({
                key: "FOMOD",
                label: "FOMOD · guided install"
            });
        choices.push({
            key: "PLUGIN",
            label: "Plugin · map into other mods"
        });
        return choices;
    }
    property var packageSourceMetadata: ({})
    property var pendingCleanup: ({})
    property bool cleanupDontAskAgain: false
    property string packageDialogMode: ""
    property bool showIncludedFiles: true
    property bool showExcludedFiles: true
    property var pluginTargets: []
    property var pluginMappings: []
    property var pluginTargetFileCache: ({})
    readonly property bool pluginUpdate: packageTarget === "PLUGIN" && packageSourceMetadata.isUpdate === true && packageSourceMetadata.updateTarget === "PLUGIN"
    readonly property var availablePluginTargets: (host.mods || []).filter(mod => mod.type !== "Plugin" && !!mod.pluginTargetRoot)

    function refreshPluginTargetFileCache() {
        if (flow.packageTarget !== "PLUGIN")
            return;
        const cache = {};
        for (const key of flow.pluginTargets)
            cache[key] = modController.pluginTargetFiles(key);
        flow.pluginTargetFileCache = cache;
    }

    function selectedPluginTargetFileSets() {
        return flow.pluginTargets.map(key => {
            const mod = flow.availablePluginTargets.find(candidate => candidate.key === key);
            return {
                key: key,
                name: mod ? mod.name : key,
                files: flow.pluginTargetFileCache[key] || []
            };
        });
    }

    function selectedPluginTargetFiles() {
        const seen = [];
        const result = [];
        for (const key of flow.pluginTargets) {
            for (const file of flow.pluginTargetFileCache[key] || []) {
                if (seen.indexOf(file) < 0) {
                    seen.push(file);
                    result.push(file);
                }
            }
        }
        return result;
    }

    function togglePluginTarget(key, checked) {
        const next = flow.pluginTargets.slice();
        const index = next.indexOf(key);
        if (checked && index < 0)
            next.push(key);
        else if (!checked && index >= 0)
            next.splice(index, 1);
        flow.pluginTargets = next;
        flow.refreshPluginTargetFileCache();
    }

    function addPluginMappingLocal(source, destination) {
        const folder = source.endsWith("/");
        const cleanSource = folder ? source.slice(0, -1) : source;
        const kind = folder ? "folder" : "file";
        if (flow.pluginMappings.some(mapping => mapping.source === cleanSource && mapping.kind === kind && mapping.destination === destination))
            return;
        flow.pluginMappings = flow.pluginMappings.concat([
            {
                source: cleanSource,
                kind: kind,
                destination: destination
            }
        ]);
    }

    function updatePluginMappingLocal(index, destination) {
        if (index < 0 || index >= flow.pluginMappings.length)
            return;
        const next = flow.pluginMappings.slice();
        const mapping = Object.assign({}, next[index]);
        mapping.destination = destination;
        next[index] = mapping;
        flow.pluginMappings = next;
    }

    function removePluginMappingLocal(index) {
        if (index < 0 || index >= flow.pluginMappings.length)
            return;
        const next = flow.pluginMappings.slice();
        next.splice(index, 1);
        flow.pluginMappings = next;
    }

    function pluginMappingsForInstall() {
        return flow.pluginMappings.map(mapping => ({
                    source: mapping.kind === "folder" ? mapping.source + "/" : mapping.source,
                    destination: mapping.destination
                }));
    }

    function formatArchiveSize(bytes) {
        const value = Number(bytes || 0);
        if (!Number.isFinite(value) || value < 0)
            return "0 B";
        const units = ["KiB", "MiB", "GiB", "TiB"];
        let size = bytes / 1024;
        let unit = units[0];
        for (let index = 1; index < units.length && size >= 1024; ++index) {
            size /= 1024;
            unit = units[index];
        }
        return size.toFixed(1) + " " + unit;
    }

    function offerArchiveCleanup(metadata) {
        const libraryId = metadata.libraryId || "";
        if (!libraryId || metadata.purpose === "dependency")
            return;
        nexusModsController.markLibraryArchiveInstalled(libraryId);
        const mode = nexusModsController.archiveCleanupMode;
        if (mode === "always") {
            if (nexusModsController.deleteLibraryDownload(libraryId))
                flow.host.flash("Downloaded archive deleted after install.");
        } else if (mode === "confirm") {
            flow.pendingCleanup = ({
                    "libraryId": libraryId,
                    "fileName": metadata.fileName || metadata.name || "The downloaded archive",
                    "sizeBytes": Number(metadata.sizeBytes || 0)
                });
            flow.cleanupDontAskAgain = false;
            cleanupDialog.open();
        }
    }

    function showPackageError(title, message) {
        flow.packageErrorTitle = title;
        flow.packageError = message;
        flow.packageDialogMode = "error";
    }

    function previewPackage(path, sourceMetadata) {
        if (modController.inspecting || modController.importing || modController.deleting) {
            flow.host.flash("Wait for the current mod operation to finish first.");
            return;
        }
        flow.packageError = "";
        flow.packageErrorTitle = "";
        flow.packageBackupPath = "";
        flow.packagePath = path;
        flow.packageSourceMetadata = sourceMetadata || ({});
        const existingLink = flow.packageSourceMetadata.sourceUrl || (flow.packageSourceMetadata.modId ? "https://www.nexusmods.com/reddeadredemption2/mods/" + flow.packageSourceMetadata.modId : "");
        flow.nexusLinkText = existingLink;
        nexusModsController.fetchNexusLinkInfo(existingLink);
        nexusModsController.fetchNexusLinkSuggestions("");
        flow.host.flash("Reading mod package…");
        const pieces = path.split(/[\\/]/);
        let name = pieces[pieces.length - 1] || "Imported Mod";
        if (name.includes("."))
            name = name.substring(0, name.lastIndexOf("."));
        flow.packageName = flow.packageSourceMetadata.isUpdate && flow.packageSourceMetadata.updateModName ? flow.packageSourceMetadata.updateModName : name;
        flow.packageTarget = "";
        flow.packageFolderSelection = "";
        flow.packageFolderSelectionEnabled = false;
        flow.packagePreview = ({});
        flow.pluginTargets = [];
        flow.pluginMappings = [];
        flow.pluginTargetFileCache = ({});
        modController.inspectPackageAsync(path);
    }

    function refreshPreview() {
        if (packagePath && packageTarget) {
            packagePreview = modController.previewTarget(packageTarget, packageName);
            packageError = packagePreview.error || "";
            packageErrorTitle = packageError ? (packageError.includes("name") ? "Check the mod name" : "Review the package layout") : "";
        }
    }

    function inspectPackageFolder(folder) {
        const preview = modController.inspectPackageFolder(flow.packagePath, folder);
        if (preview.error) {
            flow.showPackageError("Could not inspect that folder", preview.error);
            return;
        }
        flow.packageFolderSelection = folder;
        flow.packagePreview = preview;
        const updateTarget = flow.packageSourceMetadata.isUpdate ? flow.packageSourceMetadata.updateTarget : "";
        flow.packageTarget = preview.suggestedTarget === "FOMOD" ? "FOMOD" : updateTarget || preview.suggestedTarget || "";
        if (preview.suggestedName)
            flow.packageName = flow.packageSourceMetadata.isUpdate && flow.packageSourceMetadata.updateModName ? flow.packageSourceMetadata.updateModName : preview.suggestedName;
        else if (folder) {
            const parts = folder.split("/");
            flow.packageName = parts[parts.length - 1];
        }
        flow.refreshPreview();
    }

    function openFolderPicker() {
        flow.packageSourceMetadata = ({});
        browseModule.openSourceBrowser();
    }

    function openArchivePicker(sourceMetadata) {
        flow.packageSourceMetadata = sourceMetadata || ({});
        browseModule.openSourceBrowser();
    }

    function setPackageInclusion(sourcePaths, included) {
        for (const target of sourcePaths || [])
            modController.setPackageFileIncluded(target, included);
        flow.refreshPreview();
    }

    function setFomodPlugin(stepIndex, groupIndex, pluginIndex, selected) {
        if (modController.setFomodPluginSelected(stepIndex, groupIndex, pluginIndex, selected))
            flow.refreshPreview();
    }

    function clearFomodGroup(stepIndex, groupIndex) {
        if (modController.clearFomodGroup(stepIndex, groupIndex))
            flow.refreshPreview();
    }

    function showSourceOverview() {
        browseModule.openPackageBrowser(flow.packagePreview.sourceFiles || flow.packagePreview.files || [], flow.packagePreview.includedFiles || []);
    }

    Item {
        id: packageOverlay
        anchors.fill: parent
        z: 1000
        visible: flow.packageDialogMode !== ""
        Rectangle {
            anchors.fill: parent
            color: "#b8000000"
            MouseArea {
                anchors.fill: parent
            }
        }
        Rectangle {
            anchors.centerIn: parent
            width: Math.min(1040, packageOverlay.width - 36)
            height: Math.min(overlayContent.implicitHeight + 40, packageOverlay.height - 36)
            color: flow.theme.panel
            border.color: flow.theme.line
            border.width: 1
            radius: 8
            ColumnLayout {
                id: overlayContent
                anchors.fill: parent
                anchors.margins: 20
                spacing: 14
                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        Layout.fillWidth: true
                        text: flow.packageDialogMode === "error" ? flow.packageErrorTitle : flow.packageSourceMetadata.isUpdate ? "Review Nexus update" : flow.packageSourceMetadata.modId ? "Review Nexus package" : "Add grouped mod"
                        color: flow.packageDialogMode === "error" ? flow.theme.redHover : flow.theme.text
                        font.pixelSize: 20
                        font.weight: Font.DemiBold
                        wrapMode: Text.WordWrap
                    }
                    ActionButton {
                        visible: flow.packageDialogMode === "preview" && flow.packagePreview.files !== undefined
                        text: "View source tree"
                        quiet: true
                        onClicked: flow.showSourceOverview()
                    }
                }
                ColumnLayout {
                    visible: flow.packageDialogMode === "error"
                    Layout.fillWidth: true
                    spacing: 12
                    Label {
                        Layout.fillWidth: true
                        text: flow.packageError
                        color: flow.theme.text
                        wrapMode: Text.WordWrap
                    }
                    Label {
                        Layout.fillWidth: true
                        text: "Choose another folder or archive and try again."
                        color: flow.theme.muted
                        wrapMode: Text.WordWrap
                    }
                    ActionButton {
                        Layout.alignment: Qt.AlignRight
                        text: "Close"
                        primary: true
                        onClicked: flow.packageDialogMode = ""
                    }
                }
                ColumnLayout {
                    visible: flow.packageDialogMode === "preview"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 0
                    spacing: 10
                    ScrollView {
                        id: previewScroll
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: 0
                        Layout.preferredHeight: Math.min(previewFields.implicitHeight, Math.max(180, packageOverlay.height - 196))
                        Layout.maximumHeight: Math.max(180, packageOverlay.height - 196)
                        clip: true
                        contentWidth: availableWidth

                        ColumnLayout {
                            id: previewFields
                            width: previewScroll.availableWidth
                            spacing: 12
                            Label {
                                visible: flow.packageFolderSelectionEnabled || !!flow.packagePreview.selectedFolder
                                text: "Package folder"
                                color: flow.theme.muted
                            }
                            Label {
                                visible: !!flow.packageSourceMetadata.modId
                                Layout.fillWidth: true
                                text: "Nexus source · " + (flow.packageSourceMetadata.version || flow.packageSourceMetadata.fileGroupName || "selected version")
                                color: flow.theme.gold
                                wrapMode: Text.WordWrap
                            }
                            Label {
                                visible: !!(flow.packagePreview.fomodError || "")
                                Layout.fillWidth: true
                                text: "FOMOD configuration could not be read (" + (flow.packagePreview.fomodError || "") + "). Review the package manually below."
                                color: flow.theme.gold
                                wrapMode: Text.WordWrap
                            }
                            ColumnLayout {
                                id: fomodSection
                                visible: flow.packageTarget === "FOMOD" && flow.hasFomod
                                Layout.fillWidth: true
                                spacing: 10
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 12
                                    Image {
                                        visible: !!(flow.packagePreview.fomod?.moduleImageUrl || "")
                                        source: flow.packagePreview.fomod?.moduleImageUrl || ""
                                        Layout.preferredWidth: 64
                                        Layout.preferredHeight: 64
                                        fillMode: Image.PreserveAspectFit
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Label {
                                            Layout.fillWidth: true
                                            text: flow.packagePreview.fomod?.moduleName || "FOMOD module"
                                            color: flow.theme.text
                                            font.pixelSize: 15
                                            font.weight: Font.DemiBold
                                            wrapMode: Text.WordWrap
                                        }
                                        Label {
                                            visible: !!(flow.packagePreview.fomod?.moduleDependencyText || "")
                                            Layout.fillWidth: true
                                            text: flow.packagePreview.fomod?.moduleDependencyText || ""
                                            color: flow.theme.gold
                                            wrapMode: Text.WordWrap
                                        }
                                    }
                                }
                                Repeater {
                                    model: flow.packagePreview.fomod?.steps || []
                                    delegate: ColumnLayout {
                                        id: stepColumn
                                        required property var modelData
                                        visible: modelData.visible !== false
                                        Layout.fillWidth: true
                                        spacing: 6
                                        Label {
                                            text: modelData.name
                                            color: flow.theme.text
                                            font.pixelSize: 14
                                            font.weight: Font.DemiBold
                                        }
                                        Repeater {
                                            model: stepColumn.modelData.groups || []
                                            delegate: ColumnLayout {
                                                id: groupColumn
                                                required property var modelData
                                                visible: modelData.visible !== false
                                                Layout.fillWidth: true
                                                spacing: 6
                                                Label {
                                                    visible: !!modelData.name
                                                    text: modelData.name
                                                    color: flow.theme.muted
                                                }
                                                Repeater {
                                                    model: groupColumn.modelData.plugins || []
                                                    delegate: RowLayout {
                                                        id: pluginRow
                                                        required property var modelData
                                                        Layout.fillWidth: true
                                                        spacing: 8
                                                        RadioButton {
                                                            visible: groupColumn.modelData.type === "SelectExactlyOne" || groupColumn.modelData.type === "SelectAtMostOne"
                                                            checked: pluginRow.modelData.selected
                                                            enabled: pluginRow.modelData.usable && !pluginRow.modelData.locked
                                                            onToggled: {
                                                                if (checked !== pluginRow.modelData.selected)
                                                                    flow.setFomodPlugin(pluginRow.modelData.stepIndex, pluginRow.modelData.groupIndex, pluginRow.modelData.pluginIndex, checked);
                                                            }
                                                            Accessible.name: "FOMOD option " + pluginRow.modelData.name
                                                        }
                                                        CheckBox {
                                                            visible: groupColumn.modelData.type !== "SelectExactlyOne" && groupColumn.modelData.type !== "SelectAtMostOne"
                                                            checked: pluginRow.modelData.selected
                                                            enabled: pluginRow.modelData.usable && !pluginRow.modelData.locked
                                                            onToggled: {
                                                                if (checked !== pluginRow.modelData.selected)
                                                                    flow.setFomodPlugin(pluginRow.modelData.stepIndex, pluginRow.modelData.groupIndex, pluginRow.modelData.pluginIndex, checked);
                                                            }
                                                            Accessible.name: "FOMOD option " + pluginRow.modelData.name
                                                        }
                                                        Image {
                                                            visible: !!(pluginRow.modelData.imageUrl || "")
                                                            source: pluginRow.modelData.imageUrl || ""
                                                            Layout.preferredWidth: 56
                                                            Layout.preferredHeight: 56
                                                            fillMode: Image.PreserveAspectFit
                                                        }
                                                        ColumnLayout {
                                                            Layout.fillWidth: true
                                                            spacing: 2
                                                            RowLayout {
                                                                Layout.fillWidth: true
                                                                spacing: 8
                                                                Label {
                                                                    Layout.fillWidth: true
                                                                    text: pluginRow.modelData.name
                                                                    color: pluginRow.modelData.usable ? flow.theme.text : flow.theme.muted
                                                                    wrapMode: Text.WordWrap
                                                                }
                                                                Label {
                                                                    visible: pluginRow.modelData.locked
                                                                    text: "Required"
                                                                    color: flow.theme.gold
                                                                }
                                                                Label {
                                                                    visible: pluginRow.modelData.typeName === "Recommended"
                                                                    text: "Recommended"
                                                                    color: flow.theme.muted
                                                                }
                                                                Label {
                                                                    visible: !pluginRow.modelData.usable
                                                                    text: "Not usable"
                                                                    color: flow.theme.gold
                                                                }
                                                            }
                                                            Label {
                                                                visible: !!pluginRow.modelData.description
                                                                Layout.fillWidth: true
                                                                text: pluginRow.modelData.description || ""
                                                                color: flow.theme.muted
                                                                wrapMode: Text.WordWrap
                                                            }
                                                            Label {
                                                                visible: !!pluginRow.modelData.dependencyText
                                                                Layout.fillWidth: true
                                                                text: pluginRow.modelData.dependencyText || ""
                                                                color: flow.theme.gold
                                                                wrapMode: Text.WordWrap
                                                            }
                                                        }
                                                    }
                                                }
                                                RowLayout {
                                                    visible: groupColumn.modelData.type === "SelectAtMostOne"
                                                    Layout.fillWidth: true
                                                    spacing: 8
                                                    RadioButton {
                                                        checked: !(groupColumn.modelData.plugins || []).some(plugin => plugin.selected)
                                                        onToggled: {
                                                            if (checked)
                                                                flow.clearFomodGroup(groupColumn.modelData.stepIndex, groupColumn.modelData.groupIndex);
                                                        }
                                                        Accessible.name: "FOMOD option None in " + (groupColumn.modelData.name || "group")
                                                    }
                                                    Label {
                                                        text: "None"
                                                        color: flow.theme.text
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                            Label {
                                visible: flow.packageFolderSelectionEnabled
                                Layout.fillWidth: true
                                text: "Detection was inconclusive. Choose a folder to rerun it, or change the selection before installing."
                                color: flow.theme.muted
                                wrapMode: Text.WordWrap
                            }
                            Label {
                                visible: !!flow.packagePreview.selectedFolder && !flow.packageFolderSelectionEnabled
                                Layout.fillWidth: true
                                text: "Package folder auto-detected from the archive structure."
                                color: flow.theme.muted
                                wrapMode: Text.WordWrap
                            }
                            ActionButton {
                                visible: (flow.packageFolderSelectionEnabled || !!flow.packagePreview.selectedFolder) && (flow.packagePreview.candidateFolders || []).length > 0
                                text: flow.packageFolderSelection ? "Change package folder…" : "Choose package folder…"
                                quiet: true
                                onClicked: browseModule.openPackageBrowser(flow.packagePreview.sourceFiles || flow.packagePreview.files || [], flow.packagePreview.includedFiles || [], true, flow.packageFolderSelection)
                            }
                            Label {
                                visible: flow.packageFolderSelectionEnabled && (flow.packagePreview.candidateFolders || []).length === 0
                                text: "No folders found inside this package. Choose the installation type below."
                                color: flow.theme.muted
                                wrapMode: Text.WordWrap
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12
                                Label {
                                    text: "Mod name"
                                    color: flow.theme.muted
                                }
                                Field {
                                    Layout.fillWidth: true
                                    text: flow.packageName
                                    onTextEdited: {
                                        flow.packageName = text;
                                        nameEditTimer.restart();
                                    }
                                    onEditingFinished: {
                                        nameEditTimer.stop();
                                        flow.refreshPreview();
                                    }
                                    Accessible.name: "Imported mod name"
                                }
                                Timer {
                                    id: nameEditTimer
                                    interval: 300
                                    onTriggered: flow.refreshPreview()
                                }
                                Label {
                                    text: "Install as"
                                    color: flow.theme.muted
                                }
                                ComboBox {
                                    id: targetChoice
                                    Layout.fillWidth: true
                                    model: flow.targetChoices
                                    textRole: "label"
                                    currentIndex: flow.targetChoices.findIndex(choice => choice.key === flow.packageTarget)
                                    onActivated: index => {
                                        flow.packageTarget = flow.targetChoices[index].key;
                                        flow.refreshPreview();
                                        if (flow.packageTarget === "PLUGIN")
                                            flow.refreshPluginTargetFileCache();
                                    }
                                    Accessible.name: "Mod installation target"
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                text: flow.packageTarget === "PLUGIN" ? "Save as a Plugin and map it into one or more target mods now. Its files stay in Satchel's plugin library and are written into the target mods when you add the plugin." : flow.packageTarget === "FOMOD" ? "FOMOD guided install · destinations follow the module configuration; review the tree below before installing." : flow.packageTarget === "MIXED" ? "Package paths are preserved in the game folder; any lml/ folders are registered with LML." : flow.packageTarget === "ASI" ? "Package paths are preserved in the game folder." : flow.packageTarget === "LML" ? "LML folders install under this mod name and are registered." : "This package is ambiguous. Choose an installation target to continue."
                                color: flow.theme.muted
                                wrapMode: Text.WordWrap
                            }
                            ColumnLayout {
                                visible: flow.packageTarget === "PLUGIN"
                                Layout.fillWidth: true
                                spacing: 10

                                Label {
                                    visible: flow.pluginUpdate
                                    Layout.fillWidth: true
                                    text: "Updating this Plugin keeps its existing target mods and mappings, preserves backups, and re-applies the updated files."
                                    color: flow.theme.gold
                                    wrapMode: Text.WordWrap
                                }

                                ColumnLayout {
                                    visible: !flow.pluginUpdate
                                    Layout.fillWidth: true
                                    spacing: 8
                                    Label {
                                        text: "Target mods"
                                        color: flow.theme.text
                                        font.weight: Font.DemiBold
                                    }
                                    Caption {
                                        text: "Choose one or more installed mods to receive this plugin."
                                    }
                                    ModTargetSelector {
                                        Layout.fillWidth: true
                                        theme: flow.theme
                                        mods: flow.availablePluginTargets
                                        selectedKeys: flow.pluginTargets
                                        emptyText: "No installed non-plugin mods are available to target yet. Close this dialog and install a normal mod first."
                                        onSelectionToggled: (key, checked) => flow.togglePluginTarget(key, checked)
                                    }
                                }

                                ColumnLayout {
                                    visible: !flow.pluginUpdate
                                    Layout.fillWidth: true
                                    spacing: 8
                                    Label {
                                        text: "Map plugin files"
                                        color: flow.theme.text
                                        font.weight: Font.DemiBold
                                    }
                                    PluginMappingEditor {
                                        Layout.fillWidth: true
                                        theme: flow.theme
                                        sourceFiles: flow.packagePreview.includedFiles || []
                                        targetFiles: flow.selectedPluginTargetFiles()
                                        targetFileSets: flow.selectedPluginTargetFileSets()
                                        mappings: flow.pluginMappings
                                        onMappingAdded: (source, destination) => flow.addPluginMappingLocal(source, destination)
                                        onMappingUpdated: (index, destination) => flow.updatePluginMappingLocal(index, destination)
                                        onMappingRemoved: index => flow.removePluginMappingLocal(index)
                                        onMessage: text => flow.host.flash(text)
                                    }
                                }

                                Caption {
                                    visible: !flow.pluginUpdate && (flow.pluginTargets.length === 0 || flow.pluginMappings.length === 0)
                                    Layout.fillWidth: true
                                    text: flow.pluginTargets.length === 0 && flow.pluginMappings.length === 0 ? "Select at least one target mod and drag a plugin file or folder onto a destination to add this plugin." : flow.pluginTargets.length === 0 ? "Select at least one target mod to add this plugin." : "Add at least one mapping to add this plugin."
                                    color: flow.theme.gold
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 12
                                    Label {
                                        text: "Nexus link (optional)"
                                        color: flow.theme.muted
                                    }
                                    Field {
                                        Layout.fillWidth: true
                                        text: flow.nexusLinkText
                                        placeholderText: "https://www.nexusmods.com/reddeadredemption2/mods/…"
                                        onTextEdited: flow.nexusLinkText = text
                                        onEditingFinished: nexusModsController.fetchNexusLinkInfo(flow.nexusLinkText)
                                        Accessible.name: "Optional Nexus mod page link"
                                    }
                                    ActionButton {
                                        text: "Find on Nexus"
                                        quiet: true
                                        implicitHeight: 30
                                        enabled: flow.packageName.trim().length > 0 && !nexusModsController.nexusLinkSuggestionsLoading
                                        onClicked: nexusModsController.fetchNexusLinkSuggestions(flow.packageName)
                                        Accessible.name: "Search Nexus by the mod name for a matching mod page"
                                    }
                                }
                                Label {
                                    visible: nexusModsController.nexusLinkSuggestionsLoading
                                    text: "Searching Nexus for “" + flow.packageName + "”…"
                                    color: flow.theme.muted
                                    font.pixelSize: 11
                                }
                                Label {
                                    visible: !!nexusModsController.nexusLinkSuggestionsError
                                    Layout.fillWidth: true
                                    text: nexusModsController.nexusLinkSuggestionsError || ""
                                    color: flow.theme.gold
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                }
                                Label {
                                    visible: nexusModsController.nexusLinkSuggestionsSearched && !nexusModsController.nexusLinkSuggestionsLoading && (nexusModsController.nexusLinkSuggestions || []).length === 0 && !nexusModsController.nexusLinkSuggestionsError
                                    Layout.fillWidth: true
                                    text: "No Nexus mods found for “" + flow.packageName + "”."
                                    color: flow.theme.muted
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                }
                                Repeater {
                                    model: nexusModsController.nexusLinkSuggestions || []
                                    delegate: RowLayout {
                                        id: suggestionRow
                                        required property var modelData
                                        required property int index
                                        Layout.fillWidth: true
                                        spacing: 8
                                        Image {
                                            visible: !!(suggestionRow.modelData.thumbnailUrl || "")
                                            source: suggestionRow.modelData.thumbnailUrl || ""
                                            Layout.preferredWidth: 40
                                            Layout.preferredHeight: 40
                                            fillMode: Image.PreserveAspectFit
                                        }
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 1
                                            Label {
                                                Layout.fillWidth: true
                                                text: suggestionRow.modelData.name || ""
                                                color: flow.theme.text
                                                font.pixelSize: 12
                                                font.weight: Font.DemiBold
                                                wrapMode: Text.WordWrap
                                            }
                                            Label {
                                                Layout.fillWidth: true
                                                text: [suggestionRow.modelData.author || "", suggestionRow.modelData.version ? "version " + suggestionRow.modelData.version : "", suggestionRow.modelData.summary || ""].filter(Boolean).join(" · ")
                                                color: flow.theme.muted
                                                font.pixelSize: 11
                                                elide: Text.ElideRight
                                            }
                                        }
                                        ActionButton {
                                            text: "Associate"
                                            quiet: true
                                            implicitHeight: 30
                                            onClicked: {
                                                flow.nexusLinkText = suggestionRow.modelData.pageUrl || "";
                                                nexusModsController.fetchNexusLinkInfo(flow.nexusLinkText);
                                            }
                                            Accessible.name: "Associate this package with Nexus mod " + (suggestionRow.modelData.name || "")
                                        }
                                    }
                                }
                                Label {
                                    visible: nexusModsController.nexusLinkLoading
                                    text: "Looking up Nexus mod…"
                                    color: flow.theme.muted
                                    font.pixelSize: 11
                                }
                                Label {
                                    visible: !!nexusModsController.nexusLinkError
                                    Layout.fillWidth: true
                                    text: nexusModsController.nexusLinkError || ""
                                    color: flow.theme.gold
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                }
                                RowLayout {
                                    visible: !!(nexusModsController.nexusLinkInfo.name || "")
                                    Layout.fillWidth: true
                                    spacing: 8
                                    Label {
                                        Layout.fillWidth: true
                                        text: "Nexus mod · " + (nexusModsController.nexusLinkInfo.name || "") + (nexusModsController.nexusLinkInfo.version ? " · version " + nexusModsController.nexusLinkInfo.version : "")
                                        color: flow.theme.muted
                                        font.pixelSize: 11
                                        wrapMode: Text.WordWrap
                                    }
                                    ActionButton {
                                        visible: !!nexusModsController.nexusLinkInfo.name && nexusModsController.nexusLinkInfo.name !== flow.packageName
                                        text: "Use as mod name"
                                        quiet: true
                                        implicitHeight: 30
                                        onClicked: {
                                            flow.packageName = nexusModsController.nexusLinkInfo.name;
                                            flow.refreshPreview();
                                        }
                                        Accessible.name: "Use the Nexus mod name as the mod name"
                                    }
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                text: (flow.packagePreview.includedCount || 0) + " of " + (flow.packagePreview.count || 0) + " files included in the install."
                                color: flow.theme.text
                                font.weight: Font.DemiBold
                            }
                            Label {
                                visible: (flow.packagePreview.includedCount || 0) === 0
                                Layout.fillWidth: true
                                text: "Include at least one file to enable installation."
                                color: flow.theme.gold
                                wrapMode: Text.WordWrap
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 16
                                Label {
                                    Layout.fillWidth: true
                                    text: flow.packageTarget === "PLUGIN" ? "Plugin source files" : "Install result tree"
                                    color: flow.theme.text
                                    font.weight: Font.DemiBold
                                }
                                CheckBox {
                                    text: "Included"
                                    checked: flow.showIncludedFiles
                                    onToggled: flow.showIncludedFiles = checked
                                    Accessible.name: "Show included files"
                                }
                                CheckBox {
                                    text: "Excluded"
                                    checked: flow.showExcludedFiles
                                    onToggled: flow.showExcludedFiles = checked
                                    Accessible.name: "Show excluded files"
                                }
                            }
                            PackageTree {
                                Layout.fillWidth: true
                                Layout.preferredHeight: Math.max(160, Math.min(220, packageOverlay.height * 0.31))
                                theme: flow.theme
                                files: flow.packagePreview.files || []
                                fileMappings: flow.packagePreview.resultFiles || []
                                useFileMappings: true
                                includedFiles: flow.packagePreview.includedFiles || []
                                editable: true
                                showIncluded: flow.showIncludedFiles
                                showExcluded: flow.showExcludedFiles
                                onInclusionRequested: (sourcePaths, included) => flow.setPackageInclusion(sourcePaths, included)
                            }
                            ColumnLayout {
                                visible: (flow.packagePreview.conflicts || []).length > 0
                                Layout.fillWidth: true
                                spacing: 6
                                Label {
                                    Layout.fillWidth: true
                                    text: "Will replace:"
                                    color: flow.theme.gold
                                    font.weight: Font.DemiBold
                                }
                                ScrollView {
                                    id: conflictFilesScroll
                                    Layout.fillWidth: true
                                    Layout.minimumHeight: 104
                                    Layout.preferredHeight: 104
                                    Layout.maximumHeight: 104
                                    clip: true
                                    ScrollBar.vertical.policy: ScrollBar.AsNeeded
                                    Label {
                                        id: conflictFiles
                                        width: conflictFilesScroll.availableWidth
                                        text: (flow.packagePreview.conflicts || []).join("\n")
                                        color: flow.theme.gold
                                        wrapMode: Text.WrapAnywhere
                                    }
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: "Existing files are backed up before installation."
                                    color: flow.theme.muted
                                    wrapMode: Text.WordWrap
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: flow.packageError.length > 0
                                text: flow.packageErrorTitle || "Installation failed"
                                color: flow.theme.redHover
                                font.weight: Font.DemiBold
                            }
                            Rectangle {
                                visible: flow.packageError.length > 0
                                Layout.fillWidth: true
                                implicitHeight: failureDetails.implicitHeight + 24
                                color: flow.theme.selected
                                border.width: 1
                                border.color: flow.theme.red
                                ColumnLayout {
                                    id: failureDetails
                                    anchors.fill: parent
                                    anchors.margins: 12
                                    spacing: 6
                                    Label {
                                        Layout.fillWidth: true
                                        text: flow.packageError
                                        color: flow.theme.text
                                        wrapMode: Text.WordWrap
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        visible: flow.packageBackupPath.length > 0
                                        text: "Backup location: " + flow.packageBackupPath
                                        color: flow.theme.muted
                                        wrapMode: Text.WrapAnywhere
                                    }
                                }
                            }
                        }
                    }
                    ProgressBar {
                        Layout.fillWidth: true
                        visible: modController.importing
                        indeterminate: true
                    }
                    RowLayout {
                        Layout.alignment: Qt.AlignRight
                        ActionButton {
                            text: "Cancel"
                            quiet: true
                            enabled: !modController.importing && !modController.deleting
                            onClicked: flow.packageDialogMode = ""
                        }
                        ActionButton {
                            text: modController.importing ? (flow.packageTarget === "PLUGIN" ? "Adding…" : "Installing…") : flow.packageError.length > 0 ? "Retry" : flow.packageTarget === "PLUGIN" ? (flow.packageSourceMetadata.isUpdate ? "Update plugin" : "Add plugin") : flow.packageSourceMetadata.isUpdate ? "Install update" : "Install mod"
                            primary: true
                            enabled: !modController.importing && !modController.deleting && !!flow.packageTarget && !flow.packagePreview.error && (flow.packagePreview.includedCount || 0) > 0 && (flow.packageTarget !== "PLUGIN" || flow.pluginUpdate || (flow.pluginTargets.length > 0 && flow.pluginMappings.length > 0))
                            onClicked: {
                                flow.packageError = "";
                                flow.packageErrorTitle = "";
                                flow.packageBackupPath = "";
                                const metadata = Object.assign({}, flow.packageSourceMetadata);
                                if (flow.packageTarget === "PLUGIN" && !flow.pluginUpdate) {
                                    metadata.pluginTargets = flow.pluginTargets.slice();
                                    metadata.pluginMappings = flow.pluginMappingsForInstall();
                                }
                                const linkMatch = flow.nexusLinkText.trim().match(/nexusmods\.com\/reddeadredemption2\/mods\/(\d+)/i);
                                if (linkMatch) {
                                    metadata.nexusLinkModId = linkMatch[1];
                                    metadata.nexusLinkUrl = flow.nexusLinkText.trim();
                                }
                                modController.importPackage(flow.packagePath, flow.packageTarget, flow.packageName, metadata);
                            }
                        }
                    }
                }
            }
        }
    }

    DropArea {
        anchors.fill: parent
        enabled: flow.packageDialogMode === ""
        keys: ["text/uri-list"]
        onDropped: drop => {
            if (!drop.hasUrls || drop.urls.length === 0) {
                flow.host.flash("Drop a local mod folder or .zip, .7z, or .rar archive.");
                return;
            }
            drop.acceptProposedAction();
            const path = gameSetup.localFilePath(drop.urls[0]);
            if (!path) {
                flow.showPackageError("Could not read the dropped item", "The dropped item is not a local file or folder.");
                flow.host.flash(flow.packageError);
                return;
            }
            flow.previewPackage(path, ({}));
        }
        Rectangle {
            anchors.fill: parent
            visible: parent.containsDrag
            color: flow.theme.selected
            opacity: 0.88
            border.color: flow.theme.gold
            border.width: 2
            Label {
                anchors.centerIn: parent
                text: "Drop a mod folder or .zip, .7z, .rar archive"
                color: flow.theme.text
            }
        }
    }
    Connections {
        target: modController
        function onPackageInspected(preview) {
            flow.packagePreview = preview;
            if (preview.error) {
                flow.packageErrorTitle = "Mod package could not be read";
                flow.packageError = preview.error || "The package could not be read. Choose another folder or archive and try again.";
                flow.host.flash("Could not read package: " + preview.error);
                flow.packageDialogMode = "error";
                return;
            }
            if (preview.suggestedName)
                flow.packageName = flow.packageSourceMetadata.isUpdate && flow.packageSourceMetadata.updateModName ? flow.packageSourceMetadata.updateModName : preview.suggestedName;
            flow.packageFolderSelection = preview.selectedFolder || "";
            const updateTarget = flow.packageSourceMetadata.isUpdate ? flow.packageSourceMetadata.updateTarget : "";
            const packageTarget = preview.suggestedTarget === "FOMOD" ? "FOMOD" : updateTarget || preview.suggestedTarget || "";
            flow.packageFolderSelectionEnabled = !packageTarget && !preview.mixedLayout;
            if (packageTarget) {
                flow.packageTarget = packageTarget;
                flow.refreshPreview();
            }
            flow.packageError = "";
            flow.packageErrorTitle = "";
            flow.packageDialogMode = "preview";
            flow.host.flash("Mod package ready to review.");
        }
        function onImportFinished(success, message, backupPath) {
            if (!success) {
                flow.packageErrorTitle = "Mod was not installed";
                flow.packageError = message;
                flow.packageBackupPath = backupPath;
                flow.packageDialogMode = "preview";
                flow.host.flash(message + (backupPath ? " Backup location: " + backupPath : ""));
                return;
            }
            const sourceMetadata = flow.packageSourceMetadata;
            flow.packageError = "";
            flow.packageErrorTitle = "";
            flow.packageBackupPath = "";
            flow.packageSourceMetadata = ({});
            flow.packageDialogMode = "";
            flow.pluginTargets = [];
            flow.pluginMappings = [];
            flow.pluginTargetFileCache = ({});
            flow.host.flash(message + (backupPath ? " Backup location: " + backupPath : ""));
            flow.offerArchiveCleanup(sourceMetadata);
        }
    }

    Dialog {
        id: cleanupDialog
        objectName: "archiveCleanupDialog"
        anchors.centerIn: parent
        modal: true
        title: "Delete the downloaded archive?"
        standardButtons: Dialog.NoButton
        implicitWidth: 460
        contentItem: ColumnLayout {
            spacing: 12
            Label {
                text: (flow.pendingCleanup.fileName || "The downloaded archive") + " was installed. Delete the downloaded archive" + (flow.pendingCleanup.sizeBytes ? " (" + flow.formatArchiveSize(flow.pendingCleanup.sizeBytes) + ")" : "") + " to free space on this device? You can re-download it from Nexus any time."
                color: flow.theme.text
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            CheckBox {
                text: "Don't show this again"
                checked: flow.cleanupDontAskAgain
                onToggled: flow.cleanupDontAskAgain = checked
                Accessible.name: "Don't show this again; remember my choice for future installs"
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                ActionButton {
                    text: "Keep archive"
                    quiet: true
                    onClicked: {
                        if (flow.cleanupDontAskAgain)
                            nexusModsController.setArchiveCleanupMode("never");
                        cleanupDialog.close();
                    }
                }
                ActionButton {
                    text: "Delete archive"
                    primary: true
                    onClicked: {
                        if (flow.cleanupDontAskAgain)
                            nexusModsController.setArchiveCleanupMode("always");
                        const deleted = nexusModsController.deleteLibraryDownload(flow.pendingCleanup.libraryId || "");
                        cleanupDialog.close();
                        if (deleted)
                            flow.host.flash("Downloaded archive deleted.");
                    }
                }
            }
        }
    }

    BrowseModule {
        id: browseModule
        anchors.fill: parent
        theme: flow.theme
        onSourceChosen: path => flow.previewPackage(path, flow.packageSourceMetadata)
        onPackageFolderChosen: path => flow.inspectPackageFolder(path)
    }
}
