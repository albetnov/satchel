pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: card
    required property int toolIndex
    required property string name
    required property string detail
    required property string note
    required property string officialUrl
    required property string statusText
    required property string evidenceText
    required property bool detected
    required property int installIndex
    required property bool gameFolderSelected
    required property bool downloading
    required property double downloadReceived
    required property double downloadTotal
    property string downloadStage: ""
    property bool supportsGraphicsApi: false
    property bool supportsFetchLatest: false
    property string graphicsApi: "Vulkan"
    property string installedVersion: ""
    property string latestVersion: ""
    property string updateStatus: ""
    property bool updateAvailable: false
    property bool updateChecking: false
    property bool installBlocked: false
    property string blockReason: ""
    property double bytesPerSecond: 0
    property double lastProgressAt: 0
    property double previousReceived: 0
    property int elapsedSeconds: 0
    property bool supportsNexusDownload: false
    property bool nexusKeyAvailable: false
    property bool nexusDownloadBusy: false
    property bool nexusDownloading: false
    property bool nexusWaitingForNxm: false
    property double nexusDownloadProgress: 0
    signal fetchLatestRequested
    signal checkUpdateRequested
    signal installArchiveRequested
    signal nexusDownloadRequested
    signal nexusKeyRequested
    signal nexusDownloadCancelRequested

    function formatBytes(bytes) {
        if (bytes < 1024)
            return Math.round(bytes) + " B";
        if (bytes < 1024 * 1024)
            return (bytes / 1024).toFixed(1) + " KB";
        if (bytes < 1024 * 1024 * 1024)
            return (bytes / (1024 * 1024)).toFixed(1) + " MB";
        return (bytes / (1024 * 1024 * 1024)).toFixed(2) + " GB";
    }

    function formatDuration(seconds) {
        const minutes = Math.floor(seconds / 60);
        const remainder = seconds % 60;
        return minutes > 0 ? minutes + "m " + remainder + "s" : remainder + "s";
    }

    onDownloadingChanged: {
        bytesPerSecond = 0;
        elapsedSeconds = 0;
        previousReceived = 0;
        lastProgressAt = Date.now();
    }
    onDownloadReceivedChanged: {
        const now = Date.now();
        if (downloadReceived > previousReceived && lastProgressAt > 0)
            bytesPerSecond = (downloadReceived - previousReceived) * 1000 / Math.max(1, now - lastProgressAt);
        if (downloadReceived > previousReceived)
            lastProgressAt = now;
        previousReceived = downloadReceived;
    }

    Timer {
        interval: 1000
        repeat: true
        running: card.downloading && card.supportsFetchLatest
        onTriggered: {
            card.elapsedSeconds++;
            if (Date.now() - card.lastProgressAt > 10000)
                card.bytesPerSecond = 0;
        }
    }

    function installActionText() {
        if (card.installIndex >= 0 && card.supportsFetchLatest)
            return card.downloading ? "Fetching " + card.name + "…" : "Installing " + card.name + "…";
        if (card.supportsFetchLatest) {
            if (card.updateChecking)
                return "Checking for updates…";
            if (!card.detected)
                return "Fetch latest & install";
            if (card.updateAvailable)
                return "Update to " + card.latestVersion;
            return card.installedVersion.length > 0 ? "Reinstall latest" : "Update to latest";
        }
        return "";
    }

    function nexusActionText() {
        if (card.nexusDownloading)
            return card.nexusWaitingForNxm ? "Waiting for Nexus…" : "Downloading from Nexus…";
        return card.nexusKeyAvailable ? "Download from Nexus" : "Add Nexus API key";
    }

    Theme {
        id: theme
    }
    Layout.fillWidth: true
    Layout.leftMargin: 32
    Layout.rightMargin: 32
    spacing: 12
    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 26
        spacing: 20
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8
            Heading {
                text: card.name
            }
            Label {
                text: card.detail
                color: theme.text
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            Caption {
                text: card.note
                Layout.fillWidth: true
            }
            RowLayout {
                visible: card.supportsGraphicsApi
                Layout.fillWidth: true
                spacing: 8
                Label {
                    text: "Game graphics API"
                    color: theme.muted
                }
                ComboBox {
                    model: ["Vulkan", "DirectX"]
                    currentIndex: card.graphicsApi === "DirectX" ? 1 : 0
                    implicitWidth: 150
                    onActivated: card.graphicsApi = currentText
                    Accessible.name: "OptiScaler game graphics API"
                }
            }
        }
        ColumnLayout {
            Layout.alignment: Qt.AlignVCenter | Qt.AlignRight
            spacing: 8
            Tag {
                text: card.statusText
                tooltipText: card.evidenceText
                ink: card.detected ? theme.green : theme.muted
            }
            ColumnLayout {
                spacing: 6
                ActionButton {
                    text: "Open official page"
                    enabled: card.installIndex < 0
                    onClicked: Qt.openUrlExternally(card.officialUrl)
                }
                ActionButton {
                    visible: card.supportsFetchLatest
                    text: card.installActionText()
                    primary: true
                    enabled: card.installIndex < 0 && card.gameFolderSelected && !card.installBlocked && (card.toolIndex !== 0 || !card.updateChecking)
                    Accessible.description: card.installBlocked ? card.blockReason : ""
                    onClicked: card.fetchLatestRequested()
                }
                ActionButton {
                    visible: card.supportsNexusDownload
                    text: card.nexusActionText()
                    primary: true
                    enabled: card.installIndex < 0 && card.gameFolderSelected && !card.nexusDownloadBusy
                    onClicked: card.nexusKeyAvailable ? card.nexusDownloadRequested() : card.nexusKeyRequested()
                }
                ActionButton {
                    visible: !card.supportsFetchLatest || card.toolIndex === 3
                    text: "Install from archive"
                    primary: !card.supportsNexusDownload && !card.supportsFetchLatest
                    enabled: card.installIndex < 0 && card.gameFolderSelected && !card.nexusDownloading
                    onClicked: card.installArchiveRequested()
                }
            }
        }
    }
    Caption {
        visible: card.installBlocked && card.blockReason.length > 0
        text: card.blockReason
        color: theme.gold
        Layout.leftMargin: 32
        Layout.rightMargin: 32
        Layout.fillWidth: true
    }
    Caption {
        visible: card.toolIndex === 0 && card.detected && card.updateStatus.length > 0
        text: card.updateStatus
        Layout.leftMargin: 32
        Layout.rightMargin: 32
        Layout.fillWidth: true
    }
    ActionButton {
        visible: card.toolIndex === 0 && card.detected
        text: card.updateStatus.length > 0 ? "Check again" : "Check for updates"
        quiet: true
        implicitHeight: 30
        Layout.leftMargin: 32
        enabled: !card.updateChecking && card.installIndex < 0
        onClicked: card.checkUpdateRequested()
    }
    ProgressBar {
        visible: card.installIndex === card.toolIndex || card.nexusDownloading
        indeterminate: card.nexusDownloading ? (card.nexusWaitingForNxm || card.nexusDownloadProgress <= 0) : (!card.downloading || card.downloadTotal <= 0)
        from: 0
        to: card.nexusDownloading ? 1 : card.downloadTotal > 0 ? card.downloadTotal : 1
        value: card.nexusDownloading ? card.nexusDownloadProgress : card.downloading ? card.downloadReceived : 0
        Layout.fillWidth: true
    }
    ColumnLayout {
        visible: card.nexusDownloading
        Layout.fillWidth: true
        Layout.leftMargin: 32
        spacing: 4
        Label {
            text: card.nexusWaitingForNxm ? "Waiting for Nexus authorization. In the opened Nexus page, click Mod Manager Download to continue in Satchel." : "Downloading " + card.name + " from Nexus…"
            color: card.nexusWaitingForNxm ? theme.gold : theme.muted
            font.pixelSize: 12
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
        ActionButton {
            text: "Cancel download"
            quiet: true
            implicitHeight: 30
            onClicked: card.nexusDownloadCancelRequested()
        }
    }
    ColumnLayout {
        visible: card.installIndex === card.toolIndex && card.supportsFetchLatest && card.downloading
        Layout.fillWidth: true
        spacing: 4
        Label {
            text: card.downloadStage
            color: theme.text
            font.pixelSize: 12
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
        }
        Label {
            text: card.downloadTotal > 0 ? card.formatBytes(card.downloadReceived) + " of " + card.formatBytes(card.downloadTotal) : card.formatBytes(card.downloadReceived) + " received · total size unknown"
            color: theme.muted
            font.pixelSize: 11
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
        }
        Label {
            text: (card.bytesPerSecond > 0 ? card.formatBytes(card.bytesPerSecond) + "/s" : "Waiting for data") + " · elapsed " + card.formatDuration(card.elapsedSeconds)
            color: theme.muted
            font.pixelSize: 11
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
        }
        Label {
            visible: card.elapsedSeconds > 10 && Date.now() - card.lastProgressAt > 10000
            text: "No data received for 10 seconds. The connection may be stalled; Satchel is still waiting for a response."
            color: theme.gold
            font.pixelSize: 11
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
        }
    }
    Rule {
        Layout.topMargin: 20
    }
}
