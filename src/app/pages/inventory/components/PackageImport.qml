pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Item {
    id: flow
    objectName: "packageImport"
    required property var host
    required property var theme
    property string packagePath: ""
    property string packageName: ""
    property string packageTarget: ""
    property string packageFolderSelection: ""
    property string packageLmlFolderSelection: ""
    property bool packageFolderSelectionEnabled: false
    property string packageErrorTitle: ""
    property string packageError: ""
    property string packageBackupPath: ""
    property var packagePreview: ({})
    property string packageDialogMode: ""

    function showPackageError(title, message) {
        flow.packageErrorTitle = title;
        flow.packageError = message;
        flow.packageDialogMode = "error";
    }

    function previewPackage(path) {
        if (modController.inspecting || modController.importing || modController.deleting) {
            flow.host.flash("Wait for the current mod operation to finish first.");
            return;
        }
        flow.packageError = "";
        flow.packageErrorTitle = "";
        flow.packageBackupPath = "";
        flow.packagePath = path;
        flow.host.flash("Reading mod package…");
        const pieces = path.split(/[\\/]/);
        let name = pieces[pieces.length - 1] || "Imported Mod";
        if (name.includes("."))
            name = name.substring(0, name.lastIndexOf("."));
        flow.packageName = name;
        flow.packageTarget = "";
        flow.packageFolderSelection = "";
        flow.packageLmlFolderSelection = "";
        flow.packageFolderSelectionEnabled = false;
        flow.packagePreview = ({});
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
        flow.packageLmlFolderSelection = "";
        flow.packagePreview = preview;
        flow.packageTarget = preview.suggestedTarget || "";
        if (preview.suggestedName)
            flow.packageName = preview.suggestedName;
        else if (folder) {
            const parts = folder.split("/");
            flow.packageName = parts[parts.length - 1];
        }
        flow.refreshPreview();
    }

    function openFolderPicker() {
        folderPicker.open();
    }

    function openArchivePicker() {
        archivePicker.open();
    }

    FileDialog {
        id: folderPicker
        title: "Choose a mod folder"
        fileMode: FileDialog.Directory
        onAccepted: {
            const path = gameSetup.localFilePath(folderPicker.selectedFile);
            if (!path) {
                flow.showPackageError("Could not open that folder", "The folder picker did not return a local folder.");
                return;
            }
            flow.previewPackage(path);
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
                flow.showPackageError("Could not open that archive", "The archive picker did not return a local file.");
                flow.host.flash(flow.packageError);
                return;
            }
            flow.previewPackage(path);
        }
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
            width: Math.min(560, packageOverlay.width - 40)
            height: Math.min(overlayContent.implicitHeight + 40, packageOverlay.height - 40)
            color: flow.theme.panel
            border.color: flow.theme.line
            border.width: 1
            radius: 8
            ColumnLayout {
                id: overlayContent
                anchors.fill: parent
                anchors.margins: 20
                spacing: 14
                Label {
                    Layout.fillWidth: true
                    text: flow.packageDialogMode === "error" ? flow.packageErrorTitle : "Add grouped mod"
                    color: flow.packageDialogMode === "error" ? flow.theme.redHover : flow.theme.text
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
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
                    spacing: 12
                    ScrollView {
                        id: previewScroll
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: 0
                        Layout.preferredHeight: Math.min(previewFields.implicitHeight, 640)
                        clip: true
                        contentWidth: availableWidth

                        ColumnLayout {
                            id: previewFields
                            width: previewScroll.availableWidth
                            spacing: 12
                            Label {
                                visible: flow.packageFolderSelectionEnabled || flow.packageTarget === "MIXED"
                                text: "Package folder"
                                color: flow.theme.muted
                            }
                            Label {
                                visible: flow.packageFolderSelectionEnabled || flow.packageTarget === "MIXED"
                                Layout.fillWidth: true
                                text: flow.packageTarget === "MIXED" ? "Choose the folder that contains both the ASI file and lml/." : "Detection was inconclusive. Choose a folder to rerun it, or change the selection before installing."
                                color: flow.theme.muted
                                wrapMode: Text.WordWrap
                            }
                            ComboBox {
                                id: packageFolderChoice
                                visible: (flow.packageFolderSelectionEnabled || flow.packageTarget === "MIXED") && (flow.packagePreview.candidateFolders || []).length > 0
                                Layout.fillWidth: true
                                model: ["Package root"].concat(flow.packagePreview.candidateFolders || [])
                                currentIndex: flow.packageFolderSelection.length === 0 ? 0 : (flow.packagePreview.candidateFolders || []).indexOf(flow.packageFolderSelection) + 1
                                onActivated: index => {
                                    const folders = flow.packagePreview.candidateFolders || [];
                                    flow.inspectPackageFolder(index === 0 ? "" : folders[index - 1]);
                                }
                                Accessible.name: "Folder inside mod archive"
                            }
                            Label {
                                visible: (flow.packageFolderSelectionEnabled || flow.packageTarget === "MIXED") && (flow.packagePreview.candidateFolders || []).length === 0
                                text: "No folders found inside this package. Choose the installation type below."
                                color: flow.theme.muted
                                wrapMode: Text.WordWrap
                            }
                            Label {
                                text: "Mod name"
                                color: flow.theme.muted
                            }
                            Field {
                                Layout.fillWidth: true
                                text: flow.packageName
                                onTextEdited: {
                                    flow.packageName = text;
                                    flow.refreshPreview();
                                }
                                Accessible.name: "Imported mod name"
                            }
                            Label {
                                text: "Install as"
                                color: flow.theme.muted
                            }
                            ComboBox {
                                id: targetChoice
                                Layout.fillWidth: true
                                model: ["ASI · game root", "LML · lml folder", "ASI + LML · mixed package"]
                                currentIndex: flow.packageTarget === "ASI" ? 0 : flow.packageTarget === "LML" ? 1 : flow.packageTarget === "MIXED" ? 2 : -1
                                onActivated: index => {
                                    flow.packageTarget = index === 0 ? "ASI" : index === 1 ? "LML" : "MIXED";
                                    flow.refreshPreview();
                                }
                            }
                            Label {
                                visible: flow.packageTarget === "MIXED" && (flow.packagePreview.lmlFolders || []).length > 1
                                text: "LML folder in package"
                                color: flow.theme.muted
                            }
                            ComboBox {
                                id: mixedLmlFolderChoice
                                visible: flow.packageTarget === "MIXED" && (flow.packagePreview.lmlFolders || []).length > 1
                                Layout.fillWidth: true
                                model: ["Choose an LML folder…"].concat(flow.packagePreview.lmlFolders || [])
                                currentIndex: flow.packageLmlFolderSelection.length === 0 ? -1 : (flow.packagePreview.lmlFolders || []).indexOf(flow.packageLmlFolderSelection) + 1
                                onActivated: index => {
                                    if (index <= 0)
                                        return;
                                    const folder = (flow.packagePreview.lmlFolders || [])[index - 1];
                                    if (modController.selectPackageLmlFolder(flow.packagePath, folder)) {
                                        flow.packageLmlFolderSelection = folder;
                                        flow.refreshPreview();
                                    }
                                }
                                Accessible.name: "LML folder inside mixed package"
                            }
                            Label {
                                Layout.fillWidth: true
                                text: flow.packageTarget === "MIXED" ? "ASI plugins go in the game root. LML files go under lml/" + flow.packageName + "/ and are registered with LML." : flow.packageTarget ? (flow.packageTarget === "ASI" ? "Files keep their package paths in the game root." : "Files keep their package paths under lml/" + flow.packageName + "/.") : "This package is ambiguous. Choose ASI or LML to continue."
                                color: flow.theme.muted
                                wrapMode: Text.WordWrap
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
                                    Layout.preferredHeight: Math.min(conflictFiles.implicitHeight, 160)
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
                                text: (flow.packagePreview.count || 0) + " files will be installed."
                                color: flow.theme.muted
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
                            text: modController.importing ? "Installing…" : flow.packageError.length > 0 ? "Retry installation" : "Install mod"
                            primary: true
                            enabled: !modController.importing && !modController.deleting && !!flow.packageTarget && !flow.packagePreview.error
                            onClicked: {
                                flow.packageError = "";
                                flow.packageErrorTitle = "";
                                flow.packageBackupPath = "";
                                modController.importPackage(flow.packagePath, flow.packageTarget, flow.packageName);
                            }
                        }
                    }
                }
            }
        }
    }

    DropArea {
        anchors.fill: parent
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
            flow.previewPackage(path);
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
                flow.packageName = preview.suggestedName;
            flow.packageFolderSelection = "";
            flow.packageFolderSelectionEnabled = !preview.suggestedTarget && !preview.mixedLayout;
            flow.packageLmlFolderSelection = "";
            if (preview.mixedLayout && (preview.lmlFolders || []).length === 1) {
                flow.packageLmlFolderSelection = preview.lmlFolders[0];
                modController.selectPackageLmlFolder(flow.packagePath, flow.packageLmlFolderSelection);
            }
            if (preview.suggestedTarget) {
                flow.packageTarget = preview.suggestedTarget;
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
            flow.packageError = "";
            flow.packageErrorTitle = "";
            flow.packageBackupPath = "";
            flow.packageDialogMode = "";
            flow.host.flash(message + (backupPath ? " Backup location: " + backupPath : ""));
        }
    }
}
