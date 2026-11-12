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
        dependencyController.scan(gamePath);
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

    component Heading: Text {
        color: t.text
        font.family: t.heading
        font.pixelSize: 25
        font.weight: Font.Bold
    }
    component Caption: Text {
        color: t.muted
        font.pixelSize: 12
        wrapMode: Text.WordWrap
    }
    component Rule: Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: t.line
    }
    component Tag: Rectangle {
        id: tagRoot
        property string text
        property string tooltipText
        property color ink: t.muted
        implicitWidth: tagLabel.implicitWidth + 14
        implicitHeight: 24
        radius: 3
        color: "transparent"
        border.color: t.line
        Text {
            id: tagLabel
            anchors.centerIn: parent
            text: parent.text
            color: parent.ink
            font.pixelSize: 11
            font.weight: Font.DemiBold
        }
        MouseArea {
            id: tagHover
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.NoButton
        }
        ToolTip {
            id: evidenceTooltip
            visible: tagHover.containsMouse
            text: tagRoot.tooltipText
            delay: 350
            padding: 9
            contentItem: Label {
                text: evidenceTooltip.text
                color: t.text
                font.pixelSize: 12
                wrapMode: Text.Wrap
                maximumLineCount: 8
            }
            background: Rectangle {
                color: t.panel
                border.color: t.line
                radius: 3
            }
        }
    }

    FileDialog {
        id: archivePicker
        title: "Choose the downloaded dependency archive"
        fileMode: FileDialog.OpenFile
        nameFilters: ["Dependency archives (*.zip *.7z *.rar)", "All files (*)"]
        onAccepted: {
            page.selectedArchive = selectedFile.toLocalFile();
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
            page.message(tool + " installed. Backup: " + backupPath);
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
                ActionButton {
                    text: "Rescan game folder"
                    enabled: page.gameFolderSelected
                    onClicked: page.rescan()
                }
            }
            Rule {
                Layout.leftMargin: 32
                Layout.rightMargin: 32
            }
            Repeater {
                model: [
                    {
                        name: "OptiScaler",
                        detail: "ASI integration · upscaling setup",
                        note: "Official GitHub release. Choose the loader API used by your game."
                    },
                    {
                        name: "ScriptHook V2",
                        detail: "Script support for ASI mods",
                        note: "Open the Nexus Mods page, download ScriptHookRDR2.dll, then select its archive."
                    },
                    {
                        name: "Lenny's Mod Loader",
                        detail: "LML · folder-based mod loading",
                        note: "Open the RDR2Mods page, download LML, then select its archive."
                    }
                ]
                delegate: ColumnLayout {
                    id: dependencyRow
                    required property var modelData
                    required property int index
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
                                text: dependencyRow.modelData.name
                            }
                            Label {
                                text: dependencyRow.modelData.detail
                                color: t.text
                                font.pixelSize: 13
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                            Caption {
                                text: dependencyRow.modelData.note
                                Layout.fillWidth: true
                            }
                            RowLayout {
                                visible: dependencyRow.index === 0
                                Layout.fillWidth: true
                                spacing: 8
                                Label {
                                    text: "Game graphics API"
                                    color: t.muted
                                }
                                ComboBox {
                                    model: ["Vulkan", "DirectX"]
                                    currentIndex: 0
                                    implicitWidth: 150
                                    onActivated: page.graphicsApi = currentText
                                    Accessible.name: "OptiScaler game graphics API"
                                }
                            }
                        }
                        ColumnLayout {
                            Layout.alignment: Qt.AlignVCenter | Qt.AlignRight
                            spacing: 8
                            Tag {
                                text: page.status(dependencyRow.index)
                                tooltipText: page.evidence(dependencyRow.index)
                                ink: page.scan && page.scan[["optiscaler", "scripthook", "lml"][dependencyRow.index]] ? t.green : t.muted
                            }
                            ColumnLayout {
                                spacing: 6
                                ActionButton {
                                    text: "Open official page"
                                    enabled: page.installIndex < 0
                                    onClicked: {
                                        const urls = ["https://github.com/optiscaler/OptiScaler/releases/latest", "https://www.nexusmods.com/reddeadredemption2/mods/233", "https://www.rdr2mods.com/downloads/rdr2/tools/76-lennys-mod-loader-rdr/"];
                                        Qt.openUrlExternally(urls[dependencyRow.index]);
                                    }
                                }
                                ActionButton {
                                    visible: dependencyRow.index === 0
                                    text: dependencyInstaller.busy && dependencyInstaller.activeTool === 0 ? (dependencyInstaller.downloading ? "Fetching OptiScaler…" : "Installing OptiScaler…") : "Fetch latest & install"
                                    primary: true
                                    enabled: page.installIndex < 0 && page.gameFolderSelected
                                    onClicked: {
                                        page.pendingInstall = 0;
                                        page.installGamePath = page.gamePath;
                                        page.downloadReceived = 0;
                                        page.downloadTotal = 0;
                                        dependencyInstaller.downloadOptiScaler();
                                    }
                                }
                                ActionButton {
                                    visible: dependencyRow.index !== 0
                                    text: "Install from archive"
                                    primary: true
                                    enabled: page.installIndex < 0 && page.gameFolderSelected
                                    onClicked: {
                                        page.pendingInstall = dependencyRow.index;
                                        page.installGamePath = page.gamePath;
                                        archivePicker.open();
                                    }
                                }
                            }
                        }
                    }
                    ProgressBar {
                        visible: page.installIndex === dependencyRow.index
                        indeterminate: !dependencyInstaller.downloading || page.downloadTotal <= 0
                        from: 0
                        to: page.downloadTotal > 0 ? page.downloadTotal : 1
                        value: dependencyInstaller.downloading ? page.downloadReceived : 0
                        Layout.fillWidth: true
                    }
                    Rule {
                        Layout.topMargin: 20
                    }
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
