pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: catalog
    objectName: "dependencyCatalog"
    required property bool gameFolderSelected
    required property string gamePath
    required property var scan
    required property string scanError
    required property int installIndex
    required property bool downloading
    required property double downloadReceived
    required property double downloadTotal
    required property string downloadStage
    required property string graphicsApi

    signal fetchLatestRequested
    signal fetchAsiLoaderRequested
    signal installArchiveRequested(int toolIndex)
    signal nexusDownloadRequested
    signal addNexusApiKeyRequested
    signal cancelNexusDownloadRequested
    signal graphicsApiSelected(string api)

    Component.onCompleted: catalog.checkOptiScalerUpdate()
    onScanChanged: catalog.checkOptiScalerUpdate()
    onGameFolderSelectedChanged: catalog.checkOptiScalerUpdate()

    function checkOptiScalerUpdate() {
        if (catalog.gameFolderSelected && catalog.scan && catalog.scan.optiscaler && !dependencyInstaller.busy)
            dependencyInstaller.checkOptiScalerUpdate(catalog.scan.optiscalerVersion || "");
    }

    function optiScalerAsiBlocked() {
        return catalog.graphicsApi === "Vulkan" && catalog.gameFolderSelected && !!catalog.scan && Object.keys(catalog.scan).length > 0 && !dependencyController.dinput8LoaderPresent;
    }

    Theme {
        id: theme
    }

    function status(index) {
        if (!scan || Object.keys(scan).length === 0)
            return "Not scanned";
        if (index === 0 && scan.optiscaler) {
            if ((scan.optiscalerEvidence || []).indexOf("winmm.dll (legacy OptiScaler loader)") >= 0)
                return "Legacy install detected";
            if ((scan.optiscalerEvidence || []).indexOf("OptiScaler.asi") >= 0 && (scan.optiscalerEvidence || []).indexOf("plugins/OptiPatcher.asi") < 0)
                return "OptiPatcher missing";
            if (dependencyInstaller.checkingOptiScalerUpdate)
                return "Checking updates";
            if (dependencyInstaller.optiScalerUpdateAvailable)
                return "Update available";
            if (dependencyInstaller.optiScalerUpdateStatus.startsWith("Up to date"))
                return "Up to date";
        }
        if (scan[["optiscaler", "scripthook", "lml", "dinput8Loader"][index]])
            return "Detected";
        if (index === 2 && scan.lmlEvidence && scan.lmlEvidence.length > 0)
            return "Partial files found";
        return "Not found";
    }

    function evidence(index) {
        if (!scan || Object.keys(scan).length === 0)
            return "No scan available";
        const files = scan[["optiscalerEvidence", "scripthookEvidence", "lmlEvidence", "dinput8LoaderEvidence"][index]] || [];
        return files.length ? "Found: " + files.join(", ") : "No matching files found";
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
                color: theme.text
                font.family: theme.heading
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
                text: catalog.gameFolderSelected ? "Choose an official package, download it from Nexus or select its downloaded archive for installation." : "Choose your RDR 2 game folder before installing dependencies."
                color: theme.gold
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                Layout.margins: 32
            }
            Label {
                visible: catalog.scanError.length > 0
                text: catalog.scanError
                color: theme.gold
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
                    text: catalog.scan && catalog.scan.scannedAt ? "Scanned " + catalog.scan.scannedAt : "Dependencies have not been scanned yet."
                    Layout.fillWidth: true
                }
            }
            Rule {
                Layout.leftMargin: 32
                Layout.rightMargin: 32
            }
            UltimateAsiLoaderCard {
                statusText: catalog.status(3)
                evidenceText: catalog.evidence(3)
                detected: !!(catalog.scan && catalog.scan.dinput8Loader)
                installIndex: catalog.installIndex
                gameFolderSelected: catalog.gameFolderSelected
                downloading: catalog.downloading
                downloadReceived: catalog.downloadReceived
                downloadTotal: catalog.downloadTotal
                downloadStage: catalog.downloadStage
                onFetchLatestRequested: catalog.fetchAsiLoaderRequested()
                onInstallArchiveRequested: catalog.installArchiveRequested(3)
            }
            OptiScalerCard {
                statusText: catalog.status(0)
                evidenceText: catalog.evidence(0)
                detected: !!(catalog.scan && catalog.scan.optiscaler)
                installIndex: catalog.installIndex
                gameFolderSelected: catalog.gameFolderSelected
                downloading: catalog.downloading
                downloadReceived: catalog.downloadReceived
                downloadTotal: catalog.downloadTotal
                downloadStage: catalog.downloadStage
                installedVersion: catalog.scan ? catalog.scan.optiscalerVersion || "" : ""
                latestVersion: dependencyInstaller.optiScalerLatestVersion
                updateStatus: dependencyInstaller.optiScalerUpdateStatus
                updateAvailable: dependencyInstaller.optiScalerUpdateAvailable
                updateChecking: dependencyInstaller.checkingOptiScalerUpdate
                installBlocked: catalog.optiScalerAsiBlocked()
                blockReason: "Vulkan OptiScaler installs OptiScaler.asi and needs an ASI loader at dinput8.dll. Install ScriptHook V2 or Ultimate ASI Loader first — either supplies dinput8.dll — or click Rescan if it is already present."
                graphicsApi: catalog.graphicsApi
                onGraphicsApiChanged: catalog.graphicsApiSelected(graphicsApi)
                onFetchLatestRequested: catalog.fetchLatestRequested()
                onCheckUpdateRequested: dependencyInstaller.checkOptiScalerUpdate(installedVersion)
            }
            ScriptHookCard {
                statusText: catalog.status(1)
                evidenceText: catalog.evidence(1)
                detected: !!(catalog.scan && catalog.scan.scripthook)
                installIndex: catalog.installIndex
                gameFolderSelected: catalog.gameFolderSelected
                downloading: catalog.downloading
                downloadReceived: catalog.downloadReceived
                downloadTotal: catalog.downloadTotal
                nexusKeyAvailable: nexusModsController.fileApiKeyAvailable
                nexusDownloadBusy: nexusModsController.dependencyDownloadPending
                nexusDownloading: nexusModsController.downloadActive && nexusModsController.downloadMetadata.purpose === "dependency"
                nexusWaitingForNxm: nexusModsController.waitingForNxm && nexusModsController.downloadMetadata.purpose === "dependency"
                nexusDownloadProgress: nexusModsController.downloadProgress
                onInstallArchiveRequested: catalog.installArchiveRequested(1)
                onNexusDownloadRequested: catalog.nexusDownloadRequested()
                onNexusKeyRequested: catalog.addNexusApiKeyRequested()
                onNexusDownloadCancelRequested: catalog.cancelNexusDownloadRequested()
            }
            LmlCard {
                statusText: catalog.status(2)
                evidenceText: catalog.evidence(2)
                detected: !!(catalog.scan && catalog.scan.lml)
                installIndex: catalog.installIndex
                gameFolderSelected: catalog.gameFolderSelected
                downloading: catalog.downloading
                downloadReceived: catalog.downloadReceived
                downloadTotal: catalog.downloadTotal
                onInstallArchiveRequested: catalog.installArchiveRequested(2)
            }
            Caption {
                text: "Satchel backs up replaced files. Installation does not confirm that a dependency is compatible or loads successfully."
                Layout.margins: 32
                Layout.fillWidth: true
            }
        }
    }
}
