pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Item {
    id: page

    property string gamePath
    property bool gameFolderSelected: false
    readonly property int installIndex: dependencyInstaller.busy ? dependencyInstaller.activeTool : -1
    property int pendingInstall: -1
    property string selectedArchive: ""
    property string installGamePath: ""
    property string graphicsApi: "Vulkan"
    property double downloadReceived: 0
    property double downloadTotal: 0
    readonly property var scan: dependencyController.scanResult
    signal message(string text)

    Component.onCompleted: {
        dependencyController.gamePath = gamePath;
        if (gameFolderSelected && Object.keys(dependencyController.savedScan(gamePath)).length === 0)
            rescan();
    }
    onGamePathChanged: {
        dependencyController.gamePath = gamePath;
        if (Object.keys(dependencyController.savedScan(gamePath)).length === 0 && gameFolderSelected)
            rescan();
    }

    function rescan() {
        dependencyController.scanAsync(gamePath);
    }

    function status(index) {
        if (!scan || Object.keys(scan).length === 0)
            return "Not scanned";
        if (scan[["optiscaler", "scripthook", "lml"][index]])
            return "Detected";
        if (index === 2 && scan.lmlEvidence && scan.lmlEvidence.length > 0)
            return "Partial files found";
        return "Not found";
    }

    function evidence(index) {
        if (!scan || Object.keys(scan).length === 0)
            return "No scan available";
        const files = scan[["optiscalerEvidence", "scripthookEvidence", "lmlEvidence"][index]] || [];
        return files.length ? "Found: " + files.join(", ") : "No matching files found";
    }

    function installSelectedArchive() {
        dependencyInstaller.installArchive(pendingInstall, selectedArchive, installGamePath, graphicsApi);
    }

    Theme {
        id: t
    }

    FileDialog {
        id: archivePicker
        title: "Choose the downloaded dependency archive"
        fileMode: FileDialog.OpenFile
        nameFilters: ["Dependency archives (*.zip *.7z *.rar)", "All files (*)"]
        onAccepted: {
            page.selectedArchive = gameSetup.localFilePath(selectedFile);
            page.installGamePath = page.gamePath;
            installConfirm.open();
        }
    }
    Dialog {
        id: installConfirm
        anchors.centerIn: parent
        modal: true
        title: "Install " + ["OptiScaler", "ScriptHook V2", "Lenny's Mod Loader"][page.pendingInstall]
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: page.installSelectedArchive()
        onRejected: {}
        Label {
            width: 420
            text: "Satchel will install the selected package into:\n" + page.installGamePath + "\n\nExisting files are copied to Satchel's backup folder before they are replaced."
            color: t.text
            wrapMode: Text.WordWrap
        }
    }
    Connections {
        target: dependencyInstaller
        function onArchiveDownloaded(path) {
            page.selectedArchive = path;
            installConfirm.open();
        }
        function onDownloadProgress(received, total) {
            page.downloadReceived = received;
            page.downloadTotal = total;
        }
        function onInstallCompleted(tool, backupPath) {
            if (page.gamePath === dependencyInstaller.operationGamePath)
                page.rescan();
            page.message(tool + " installed." + (backupPath ? " Backup: " + backupPath : ""));
        }
        function onInstallFailed(errorText) {
            page.message(errorText);
        }
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true
        ColumnLayout {
            width: parent.width
            spacing: 0
            Text {
                text: "Built-in dependencies"
                color: t.text
                font.family: t.heading
                font.pixelSize: 36
                font.weight: Font.Bold
                Layout.margins: 32
                Layout.bottomMargin: 8
            }
            Caption {
                text: "Set up the foundations for your mod collection."
                font.pixelSize: 14
                Layout.leftMargin: 32
                Layout.rightMargin: 32
                Layout.fillWidth: true
            }
            Label {
                text: page.gameFolderSelected ? "Choose an official package, then select its downloaded archive for installation." : "Choose your RDR 2 game folder before installing dependencies."
                color: t.gold
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                Layout.margins: 32
            }
            Label {
                visible: dependencyController.error.length > 0
                text: dependencyController.error
                color: t.gold
                wrapMode: Text.WordWrap
                Layout.leftMargin: 32
                Layout.rightMargin: 32
                Layout.bottomMargin: 16
                Layout.fillWidth: true
            }
            RowLayout {
                Layout.leftMargin: 32
                Layout.rightMargin: 32
                Layout.bottomMargin: 20
                Layout.fillWidth: true
                Caption {
                    text: page.scan && page.scan.scannedAt ? "Scanned " + page.scan.scannedAt : "Dependencies have not been scanned yet."
                    Layout.fillWidth: true
                }
            }
            Rule {
                Layout.leftMargin: 32
                Layout.rightMargin: 32
            }
            OptiScalerCard {
                statusText: page.status(0)
                evidenceText: page.evidence(0)
                detected: !!(page.scan && page.scan.optiscaler)
                installIndex: page.installIndex
                gameFolderSelected: page.gameFolderSelected
                downloading: dependencyInstaller.downloading
                downloadReceived: page.downloadReceived
                downloadTotal: page.downloadTotal
                graphicsApi: page.graphicsApi
                onGraphicsApiChanged: page.graphicsApi = graphicsApi
                onFetchLatestRequested: {
                    page.pendingInstall = 0;
                    page.installGamePath = page.gamePath;
                    page.downloadReceived = 0;
                    page.downloadTotal = 0;
                    dependencyInstaller.downloadOptiScaler();
                }
            }
            ScriptHookCard {
                statusText: page.status(1)
                evidenceText: page.evidence(1)
                detected: !!(page.scan && page.scan.scripthook)
                installIndex: page.installIndex
                gameFolderSelected: page.gameFolderSelected
                downloading: dependencyInstaller.downloading
                downloadReceived: page.downloadReceived
                downloadTotal: page.downloadTotal
                onInstallArchiveRequested: {
                    page.pendingInstall = 1;
                    page.installGamePath = page.gamePath;
                    archivePicker.open();
                }
            }
            LmlCard {
                statusText: page.status(2)
                evidenceText: page.evidence(2)
                detected: !!(page.scan && page.scan.lml)
                installIndex: page.installIndex
                gameFolderSelected: page.gameFolderSelected
                downloading: dependencyInstaller.downloading
                downloadReceived: page.downloadReceived
                downloadTotal: page.downloadTotal
                onInstallArchiveRequested: {
                    page.pendingInstall = 2;
                    page.installGamePath = page.gamePath;
                    archivePicker.open();
                }
            }
            Caption {
                text: "Satchel backs up replaced files. Installation does not confirm that a dependency is compatible or loads successfully."
                Layout.margins: 32
                Layout.fillWidth: true
            }
        }
    }
}
