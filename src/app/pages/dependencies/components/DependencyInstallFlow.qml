pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs

Item {
    id: flow
    required property string gamePath
    readonly property int installIndex: dependencyInstaller.busy ? dependencyInstaller.activeTool : (nexusModsController.downloadActive && nexusModsController.downloadMetadata.purpose === "dependency" ? 1 : -1)
    property string nexusErrorShown: ""
    property int pendingInstall: -1
    property string selectedArchive: ""
    property string selectedReleaseVersion: ""
    property string selectedOptiPatcher: ""
    property string installGamePath: ""
    property string graphicsApi: "Vulkan"
    property double downloadReceived: 0
    property double downloadTotal: 0

    signal message(string text)
    signal rescanRequested

    Theme {
        id: t
    }

    function installSelectedArchive() {
        dependencyInstaller.installArchive(flow.pendingInstall, flow.selectedArchive, flow.installGamePath, flow.graphicsApi, flow.selectedReleaseVersion, flow.selectedOptiPatcher);
    }

    function openArchivePicker(toolIndex) {
        flow.pendingInstall = toolIndex;
        flow.installGamePath = flow.gamePath;
        flow.selectedReleaseVersion = "";
        flow.selectedOptiPatcher = "";
        archivePicker.open();
    }

    function fetchOptiScaler() {
        flow.pendingInstall = 0;
        flow.installGamePath = flow.gamePath;
        flow.selectedReleaseVersion = "";
        flow.downloadReceived = 0;
        flow.downloadTotal = 0;
        dependencyInstaller.downloadOptiScaler(flow.graphicsApi);
    }

    FileDialog {
        id: archivePicker
        title: "Choose the downloaded dependency archive"
        fileMode: FileDialog.OpenFile
        nameFilters: ["Dependency archives (*.zip *.7z *.rar)", "All files (*)"]
        onAccepted: {
            flow.selectedArchive = gameSetup.localFilePath(selectedFile);
            flow.installGamePath = flow.gamePath;
            installConfirm.open();
        }
    }
    Dialog {
        id: installConfirm
        anchors.centerIn: parent
        width: Math.min(500, flow.width - 32)
        height: Math.min(300, flow.height - 32)
        modal: true
        title: "Install " + ["OptiScaler", "ScriptHook V2", "Lenny's Mod Loader"][flow.pendingInstall]
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: flow.installSelectedArchive()
        onRejected: {}
        contentItem: ScrollView {
            clip: true
            contentWidth: availableWidth
            Label {
                width: parent.width
                text: "Satchel will install the selected package into:\n" + flow.installGamePath + "\n\nFor Vulkan, OptiScaler is installed as OptiScaler.asi, OptiPatcher goes in the game-root plugins folder, and dinput8.dll must already provide an ASI loader. Existing files are copied to Satchel's backup folder before they are replaced."
                color: t.text
                wrapMode: Text.WordWrap
            }
        }
    }
    Connections {
        target: dependencyInstaller
        function onArchiveDownloaded(path, version, patcherPath) {
            flow.selectedArchive = path;
            flow.selectedReleaseVersion = version;
            flow.selectedOptiPatcher = patcherPath;
            installConfirm.open();
        }
        function onDownloadProgress(received, total) {
            flow.downloadReceived = received;
            flow.downloadTotal = total;
        }
        function onInstallCompleted(tool, backupPath) {
            flow.selectedReleaseVersion = "";
            if (flow.gamePath === dependencyInstaller.operationGamePath)
                flow.rescanRequested();
            flow.message(tool + " installed." + (backupPath ? " Backup: " + backupPath : ""));
        }
        function onInstallFailed(errorText) {
            flow.message(errorText);
        }
    }
    Connections {
        target: nexusModsController
        function onDependencyArchiveDownloaded(path, metadata) {
            flow.pendingInstall = 1;
            flow.selectedArchive = path;
            flow.selectedReleaseVersion = "";
            flow.selectedOptiPatcher = "";
            flow.installGamePath = flow.gamePath;
            installConfirm.open();
        }
        function onDownloadStateChanged() {
            if (nexusModsController.downloadMetadata.purpose === "dependency" && nexusModsController.downloadError.length > 0 && nexusModsController.downloadError !== flow.nexusErrorShown) {
                flow.nexusErrorShown = nexusModsController.downloadError;
                flow.message(nexusModsController.downloadError);
            }
        }
    }
}
