pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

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
    property string packagePath: ""
    property string packageName: ""
    property string packageTarget: ""
    property string packageFolderSelection: ""
    property bool packageFolderSelectionEnabled: false
    property string packageErrorTitle: ""
    property string packageError: ""
    property string packageBackupPath: ""
    property var packagePreview: ({})
    property string packageDialogMode: ""
    property bool renameEditing: false
    property string renameDraft: ""
    property string renameError: ""
    property string renameKey: ""
    readonly property string selectedModKey: page.host.selectedMod.key || ""

    onSelectedModKeyChanged: {
        if (page.renameEditing && page.renameKey !== page.selectedModKey)
            page.cancelRename();
    }

    function showPackageError(title, message) {
        page.packageErrorTitle = title;
        page.packageError = message;
        page.packageDialogMode = "error";
    }

    function previewPackage(path) {
        if (modController.inspecting || modController.importing || modController.deleting) {
            page.host.flash("Wait for the current mod operation to finish first.");
            return;
        }
        page.packageError = "";
        page.packageErrorTitle = "";
        page.packageBackupPath = "";
        page.packagePath = path;
        page.host.flash("Reading mod package…");
        const pieces = path.split(/[\\/]/);
        let name = pieces[pieces.length - 1] || "Imported Mod";
        if (name.includes("."))
            name = name.substring(0, name.lastIndexOf("."));
        page.packageName = name;
        page.packageTarget = "";
        page.packageFolderSelection = "";
        page.packageFolderSelectionEnabled = false;
        page.packagePreview = ({});
        modController.inspectPackageAsync(path);
    }

    function refreshPreview() {
        if (packagePath && packageTarget) {
            packagePreview = modController.previewTarget(packageTarget, packageName);
            packageError = packagePreview.error || "";
            packageErrorTitle = packageError ? "Check the mod name" : "";
        }
    }

    function inspectPackageFolder(folder) {
        const preview = modController.inspectPackageFolder(page.packagePath, folder);
        if (preview.error) {
            page.showPackageError("Could not inspect that folder", preview.error);
            return;
        }
        page.packageFolderSelection = folder;
        page.packagePreview = preview;
        page.packageTarget = preview.suggestedTarget || "";
        if (preview.suggestedName)
            page.packageName = preview.suggestedName;
        else if (folder) {
            const parts = folder.split("/");
            page.packageName = parts[parts.length - 1];
        }
        page.refreshPreview();
    }

    function beginRename() {
        page.renameKey = page.host.selectedMod.key;
        page.renameDraft = page.host.selectedMod.name;
        page.renameError = "";
        page.renameEditing = true;
        renameField.forceActiveFocus();
        renameField.selectAll();
    }

    function cancelRename() {
        page.renameEditing = false;
        page.renameDraft = "";
        page.renameError = "";
        page.renameKey = "";
    }

    function saveRename() {
        if (modController.renameMod(page.renameKey, page.renameDraft)) {
            page.renameEditing = false;
            page.renameError = "";
            page.renameKey = "";
            page.host.flash("Mod name updated.");
        } else {
            page.renameError = modController.error;
        }
    }

    function resetRename() {
        if (modController.resetModName(page.renameKey)) {
            page.cancelRename();
            page.host.flash("Detected mod name restored.");
        } else {
            page.renameError = modController.error;
        }
    }

    FileDialog {
        id: folderPicker
        title: "Choose a mod folder"
        fileMode: FileDialog.OpenDirectory
        onAccepted: {
            const path = gameSetup.localFilePath(folderPicker.selectedFile);
            if (!path) {
                page.showPackageError("Could not open that folder", "The folder picker did not return a local folder.");
                return;
            }
            page.previewPackage(path);
        }
    }
    FileDialog {
        id: archivePicker
        title: "Choose a mod archive"
        fileMode: FileDialog.OpenFile
        nameFilters: ["Mod archives (*.zip *.7z *.rar)", "All files (*)"]
        onAccepted: {
            const path = gameSetup.localFilePath(archivePicker.selectedFile);
            if (!path) {
                page.showPackageError("Could not open that archive", "The archive picker did not return a local file.");
                page.host.flash(page.packageError);
                return;
            }
            page.previewPackage(path);
        }
    }
    Item {
        id: packageOverlay
        anchors.fill: parent
        z: 1000
        visible: page.packageDialogMode !== ""
        Rectangle {
            anchors.fill: parent
            color: "#b8000000"
            MouseArea {
                anchors.fill: parent
            }
        }
        Rectangle {
            anchors.centerIn: parent
            width: Math.min(560, packageOverlay.width - 40)
            implicitHeight: overlayContent.implicitHeight + 40
            color: page.theme.panel
            border.color: page.theme.line
            border.width: 1
            radius: 8
            ColumnLayout {
                id: overlayContent
                anchors.fill: parent
                anchors.margins: 20
                spacing: 14
                Label {
                    Layout.fillWidth: true
                    text: page.packageDialogMode === "error" ? page.packageErrorTitle : "Add grouped mod"
                    color: page.packageDialogMode === "error" ? page.theme.redHover : page.theme.text
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                }
                ColumnLayout {
                    visible: page.packageDialogMode === "error"
                    Layout.fillWidth: true
                    spacing: 12
                    Label {
                        Layout.fillWidth: true
                        text: page.packageError
                        color: page.theme.text
                        wrapMode: Text.WordWrap
                    }
                    Label {
                        Layout.fillWidth: true
                        text: "Choose another folder or archive and try again."
                        color: page.theme.muted
                        wrapMode: Text.WordWrap
                    }
                    ActionButton {
                        Layout.alignment: Qt.AlignRight
                        text: "Close"
                        primary: true
                        onClicked: page.packageDialogMode = ""
                    }
                }
                ColumnLayout {
                    visible: page.packageDialogMode === "preview"
                    Layout.fillWidth: true
                    spacing: 12
                    Label {
                        visible: page.packageFolderSelectionEnabled
                        text: "Package folder"
                        color: page.theme.muted
                    }
                    Label {
                        visible: page.packageFolderSelectionEnabled
                        Layout.fillWidth: true
                        text: "Detection was inconclusive. Choose a folder to rerun it, or change the selection before installing."
                        color: page.theme.muted
                        wrapMode: Text.WordWrap
                    }
                    ComboBox {
                        id: packageFolderChoice
                        visible: page.packageFolderSelectionEnabled && (page.packagePreview.candidateFolders || []).length > 0
                        Layout.fillWidth: true
                        model: ["Package root"].concat(page.packagePreview.candidateFolders || [])
                        currentIndex: page.packageFolderSelection.length === 0 ? 0 : (page.packagePreview.candidateFolders || []).indexOf(page.packageFolderSelection) + 1
                        onActivated: index => {
                            const folders = page.packagePreview.candidateFolders || [];
                            page.inspectPackageFolder(index === 0 ? "" : folders[index - 1]);
                        }
                        Accessible.name: "Folder inside mod archive"
                    }
                    Label {
                        visible: page.packageFolderSelectionEnabled && (page.packagePreview.candidateFolders || []).length === 0
                        text: "No folders found inside this package. Choose the installation type below."
                        color: page.theme.muted
                        wrapMode: Text.WordWrap
                    }
                    Label {
                        text: "Mod name"
                        color: page.theme.muted
                    }
                    Field {
                        Layout.fillWidth: true
                        text: page.packageName
                        onTextEdited: {
                            page.packageName = text;
                            page.refreshPreview();
                        }
                        Accessible.name: "Imported mod name"
                    }
                    Label {
                        text: "Install as"
                        color: page.theme.muted
                    }
                    ComboBox {
                        id: targetChoice
                        Layout.fillWidth: true
                        model: ["ASI · game root", "LML · lml folder"]
                        currentIndex: page.packageTarget === "ASI" ? 0 : page.packageTarget === "LML" ? 1 : -1
                        onActivated: index => {
                            page.packageTarget = index === 0 ? "ASI" : "LML";
                            page.refreshPreview();
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        text: page.packageTarget ? (page.packageTarget === "ASI" ? "Files keep their package paths in the game root." : "Files keep their package paths under lml/" + page.packageName + "/.") : "This package is ambiguous. Choose ASI or LML to continue."
                        color: page.theme.muted
                        wrapMode: Text.WordWrap
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: (page.packagePreview.conflicts || []).length > 0
                        text: "Will replace:\n" + (page.packagePreview.conflicts || []).join("\n") + "\n\nExisting files are backed up before installation."
                        color: page.theme.gold
                        wrapMode: Text.WordWrap
                    }
                    Label {
                        Layout.fillWidth: true
                        text: (page.packagePreview.count || 0) + " files will be installed."
                        color: page.theme.muted
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: page.packageError.length > 0
                        text: page.packageErrorTitle || "Installation failed"
                        color: page.theme.redHover
                        font.weight: Font.DemiBold
                    }
                    Rectangle {
                        visible: page.packageError.length > 0
                        Layout.fillWidth: true
                        implicitHeight: failureDetails.implicitHeight + 24
                        color: page.theme.selected
                        border.width: 1
                        border.color: page.theme.red
                        ColumnLayout {
                            id: failureDetails
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 6
                            Label {
                                Layout.fillWidth: true
                                text: page.packageError
                                color: page.theme.text
                                wrapMode: Text.WordWrap
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: page.packageBackupPath.length > 0
                                text: "Backup location: " + page.packageBackupPath
                                color: page.theme.muted
                                wrapMode: Text.WrapAnywhere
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
                            onClicked: page.packageDialogMode = ""
                        }
                        ActionButton {
                            text: modController.importing ? "Installing…" : page.packageError.length > 0 ? "Retry installation" : "Install mod"
                            primary: true
                            enabled: !modController.importing && !modController.deleting && !!page.packageTarget && !page.packagePreview.error
                            onClicked: {
                                page.packageError = "";
                                page.packageErrorTitle = "";
                                page.packageBackupPath = "";
                                modController.importPackage(page.packagePath, page.packageTarget, page.packageName);
                            }
                        }
                    }
                }
            }
        }
    }

    DeleteModDialog {
        id: deleteModDialog
        anchors.fill: parent
        z: 1001
        theme: page.theme
        onDeletionComplete: message => page.host.flash(message)
        onDeletionFailed: message => page.host.flash(message)
    }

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
                        ActionButton {
                            text: "Add mod"
                            enabled: page.host.gameFolderSelected && !modController.importing && !modController.inspecting && !modController.scanning && !modController.deleting && !dependencyInstaller.busy && !modFileController.iniDirty
                            onClicked: addMenu.open()
                        }
                        Menu {
                            id: addMenu
                            MenuItem {
                                text: "Choose folder…"
                                onTriggered: folderPicker.open()
                            }
                            MenuItem {
                                text: "Choose archive…"
                                onTriggered: archivePicker.open()
                            }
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
                        visible: !page.renameEditing
                        text: page.host.selectedMod.name
                        font.pixelSize: 36
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }
                    Field {
                        id: renameField
                        visible: page.renameEditing
                        Layout.fillWidth: true
                        text: page.renameDraft
                        placeholderText: "Mod name"
                        Accessible.name: "Rename mod"
                        onTextEdited: page.renameDraft = text
                        onAccepted: page.saveRename()
                        Keys.onEscapePressed: page.cancelRename()
                    }
                    Tag {
                        visible: !page.renameEditing
                        text: page.host.selectedMod.type
                        ink: page.theme.text
                    }
                    Tag {
                        visible: !page.renameEditing && page.host.selectedMod.state === "disabled"
                        text: "Disabled"
                        ink: page.theme.muted
                    }
                    Tag {
                        visible: !page.renameEditing && (page.host.selectedMod.state === "unlisted" || page.host.selectedMod.state === "unknown")
                        text: page.host.selectedMod.state === "unlisted" ? "Unlisted in LML" : "State unknown"
                        ink: page.theme.gold
                        tooltipText: page.host.selectedMod.toggleHint || "LML's enabled state could not be read."
                    }
                    ActionButton {
                        visible: !page.renameEditing
                        enabled: !modController.scanning && !modController.importing && !modController.inspecting
                        text: "Rename"
                        quiet: true
                        onClicked: page.beginRename()
                        Accessible.name: "Rename " + page.host.selectedMod.name
                    }
                    ActionButton {
                        visible: !page.renameEditing
                        enabled: !modController.scanning && !modController.importing && !modController.inspecting && !modController.deleting && !modFileController.iniDirty
                        text: "Delete"
                        quiet: true
                        onClicked: deleteModDialog.openForMod(page.host.selectedMod)
                        Accessible.name: "Delete " + page.host.selectedMod.name
                    }
                    ActionButton {
                        visible: page.renameEditing
                        text: "Save"
                        primary: true
                        onClicked: page.saveRename()
                    }
                    ActionButton {
                        visible: page.renameEditing
                        text: "Cancel"
                        quiet: true
                        onClicked: page.cancelRename()
                    }
                    ActionButton {
                        visible: !page.renameEditing && page.host.selectedMod.canToggle
                        enabled: !modController.scanning && !dependencyController.scanning && !modFileController.iniDirty
                        text: page.host.selectedMod.enabled ? "Disable mod" : "Enable mod"
                        primary: !page.host.selectedMod.enabled
                        quiet: page.host.selectedMod.enabled
                        onClicked: page.toggleSelectedMod()
                        Accessible.name: (page.host.selectedMod.enabled ? "Disable " : "Enable ") + page.host.selectedMod.name
                    }
                }
                RowLayout {
                    visible: page.renameEditing
                    Layout.fillWidth: true
                    Caption {
                        text: page.renameError.length > 0 ? page.renameError : "Changes the name shown in Satchel only."
                        color: page.renameError.length > 0 ? page.theme.gold : page.theme.muted
                        Layout.fillWidth: true
                    }
                    ActionButton {
                        visible: page.host.selectedMod.customName
                        text: "Use detected name"
                        quiet: true
                        onClicked: page.resetRename()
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
                        text: page.host.selectedMod.imported ? "Imported entry" : "Detected entry"
                    }
                    Tag {
                        text: "Associations inferred"
                        visible: page.host.selectedMod.iniSource === "inferred" || page.host.selectedMod.logSource === "inferred"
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
    DropArea {
        anchors.fill: parent
        onDropped: drop => {
            if (!drop.hasUrls || drop.urls.length === 0) {
                page.host.flash("Drop a local mod folder or .zip, .7z, or .rar archive.");
                return;
            }
            drop.acceptProposedAction();
            const path = gameSetup.localFilePath(drop.urls[0]);
            if (!path) {
                page.showPackageError("Could not read the dropped item", "The dropped item is not a local file or folder.");
                page.host.flash(page.packageError);
                return;
            }
            page.previewPackage(path);
        }
        Rectangle {
            anchors.fill: parent
            visible: parent.containsDrag
            color: page.theme.selected
            opacity: 0.88
            border.color: page.theme.gold
            border.width: 2
            Label {
                anchors.centerIn: parent
                text: "Drop a mod folder or .zip, .7z, .rar archive"
                color: page.theme.text
            }
        }
    }
    Connections {
        target: modController
        function onPackageInspected(preview) {
            page.packagePreview = preview;
            if (preview.error) {
                page.packageErrorTitle = "Mod package could not be read";
                page.packageError = preview.error || "The package could not be read. Choose another folder or archive and try again.";
                page.host.flash("Could not read package: " + preview.error);
                page.packageDialogMode = "error";
                return;
            }
            if (preview.suggestedName)
                page.packageName = preview.suggestedName;
            page.packageFolderSelection = "";
            page.packageFolderSelectionEnabled = !preview.suggestedTarget;
            if (preview.suggestedTarget) {
                page.packageTarget = preview.suggestedTarget;
                page.refreshPreview();
            }
            page.packageError = "";
            page.packageErrorTitle = "";
            page.packageDialogMode = "preview";
            page.host.flash("Mod package ready to review.");
        }
        function onImportFinished(success, message, backupPath) {
            if (!success) {
                page.packageErrorTitle = "Mod was not installed";
                page.packageError = message;
                page.packageBackupPath = backupPath;
                page.packageDialogMode = "preview";
                page.host.flash(message + (backupPath ? " Backup location: " + backupPath : ""));
                return;
            }
            page.packageError = "";
            page.packageErrorTitle = "";
            page.packageBackupPath = "";
            page.packageDialogMode = "";
            page.host.flash(message + (backupPath ? " Backup location: " + backupPath : ""));
        }
    }
}
