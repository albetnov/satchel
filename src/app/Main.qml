pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: root
    visible: true
    width: 1440
    height: 900
    minimumWidth: 760
    minimumHeight: 620
    title: "Satchel — RDR 2 Mod Manager"
    color: t.background
    font.family: "sans-serif"
    font.pixelSize: 13
    palette.window: t.background
    palette.windowText: t.text
    palette.base: t.field
    palette.text: t.text
    palette.button: t.field
    palette.buttonText: t.text
    palette.highlight: t.red
    palette.highlightedText: t.text
    palette.placeholderText: t.muted
    Theme {
        id: t
    }

    property int page: 0
    property int selectedIndex: 0
    readonly property bool compact: width < 1120
    property string gamePath: ""
    property bool gameFolderSelected: false
    property string notice: ""
    property int pendingSelection: -1
    property string noticeDialogTitle: "Notice"
    property string noticeDialogMessage: ""
    property string noticeDialogEntryId: ""
    // Distinctly named aliases for passing context controllers into
    // same-named required properties of child components. A same-name
    // binding such as `gameLaunchController: gameLaunchController`
    // resolves its right-hand side to the target's own still-undefined
    // property, leaving the child with undefined instead of the controller.
    property var gameLaunchControllerRef: gameLaunchController
    property var modControllerRef: modController
    onGamePathChanged: {
        conflictController.gamePath = gamePath;
        gameLaunchController.setConfiguredGamePath(gamePath);
    }
    readonly property var mods: modController.mods
    readonly property var filteredMods: modController.filteredMods
    readonly property var selectedMod: mods.length > 0 ? mods[Math.min(selectedIndex, mods.length - 1)] : ({
            name: "No mod selected",
            stem: "",
            key: "",
            type: "",
            path: "",
            iniPath: "",
            logPath: "",
            iniSource: "",
            logSource: "",
            state: "unknown",
            enabled: false,
            canToggle: false,
            toggleHint: "",
            customName: false,
            imported: false,
            components: []
        })
    function flash(message) {
        notice = message;
        noticeTimer.restart();
    }
    function showNoticeDialog(titleText, message, entryId) {
        noticeDialogTitle = titleText;
        noticeDialogMessage = message;
        noticeDialogEntryId = entryId || "";
        noticeDialog.open();
    }
    function reviewDuplicateDownload() {
        const entryId = root.noticeDialogEntryId;
        noticeDialog.close();
        root.navigateToPage(7);
        if (root.page === 7)
            downloadsPage.highlightEntry(entryId);
    }
    function activateGamePath(path) {
        gamePath = path.trim();
        modController.gamePath = gamePath;
        gameFolderSelected = true;
        const savedScan = dependencyController.savedScan(gamePath);
        if (Object.keys(savedScan).length === 0)
            dependencyController.scanAsync(gamePath);
        if (!modController.hasSavedScan(gamePath))
            modController.scanAsync(gamePath);
    }
    function runAvailable() {
        return root.gameFolderSelected && !gameLaunchController.active && !dependencyController.scanning && !modController.scanning && !modController.importing && !modController.inspecting && !modController.deleting && !dependencyInstaller.busy && !modFileController.iniDirty && (Qt.platform.os !== "linux" || !gameLaunchController.usesNonSteamLaunch || gameLaunchController.umuAvailable);
    }
    function runOptionsAvailable() {
        return root.gameFolderSelected && !dependencyController.scanning && !modController.scanning && !modController.importing && !modController.inspecting && !modController.deleting && !dependencyInstaller.busy && !modFileController.iniDirty;
    }
    function launchGame() {
        gameSessionDialogs.launchGame();
    }
    function requestSafeModeToggle() {
        gameSessionDialogs.requestSafeModeToggle();
    }
    function requestSafeModeLaunch() {
        gameSessionDialogs.requestSafeModeLaunch();
    }
    function requestSafeModeRestore() {
        gameSessionDialogs.requestSafeModeRestore();
    }
    function openNonSteamLaunchSettings() {
        runConfigurationDialog.openForGame(root.gamePath);
    }
    function rescanAll() {
        if (!gameFolderSelected)
            return;
        if (modFileController.iniDirty) {
            flash("Save or revert configuration changes before rescanning.");
            return;
        }
        dependencyController.scanAsync(gamePath);
        modController.scanAsync(gamePath);
    }
    function navigateToPage(targetPage) {
        if (targetPage === page)
            return;
        if (modFileController.iniDirty) {
            flash("Save or revert configuration changes before changing pages.");
            return;
        }
        page = targetPage;
    }
    function selectMod(index) {
        if (index === selectedIndex) {
            inventoryPage.compactDetail = true;
            return;
        }
        if (modFileController.iniDirty && index !== selectedIndex) {
            pendingSelection = index;
            discardDialog.open();
            return;
        }
        selectedIndex = index;
        inventoryPage.compactDetail = true;
        inventoryPage.resetConfigurationMode();
        inventoryPage.loadSelectedFiles();
    }
    function openModOverview(modIndex) {
        if (modIndex < 0 || modIndex >= mods.length) {
            flash("This mod is no longer in the inventory. Rescan and try again.");
            return;
        }
        navigateToPage(0);
        if (page !== 0)
            return;
        selectMod(modIndex);
        if (page !== 0)
            return;
        inventoryPage.showModOverview();
    }

    function toggleConflictSource(source) {
        if (!source || !source.componentKey) {
            flash("This source cannot be changed from here.");
            return;
        }
        const enabled = !source.enabled;
        if (modController.setModComponentEnabled(source.modKey, source.componentKey, enabled)) {
            conflictScanner.resultsStale = true;
            flash(source.name + (enabled ? " enabled" : " disabled") + " · applies next launch — rescan to refresh findings");
        } else {
            flash(modController.error || "Could not change this mod's state.");
        }
    }

    function finishPendingSelection(saveChanges) {
        if (saveChanges && !modFileController.saveIni())
            return;
        if (!saveChanges)
            modFileController.revertIni();
        discardDialog.close();
        selectedIndex = pendingSelection;
        inventoryPage.compactDetail = true;
        inventoryPage.resetConfigurationMode();
        inventoryPage.loadSelectedFiles();
    }
    Connections {
        target: modController
        function onScanResultChanged() {
            if (root.selectedIndex >= root.mods.length)
                root.selectedIndex = Math.max(0, root.mods.length - 1);
            inventoryPage.loadSelectedFiles();
        }
    }
    Connections {
        target: nexusModsController
        function onNxmLinkHandled(message) {
            root.flash(message);
        }
        function onDownloadNotice(message, entryId) {
            root.showNoticeDialog(entryId ? "Already downloaded" : "Download already in progress", message, entryId);
        }
        function onSaveReady(stagedPath, metadata) {
            if (root.page === 6) {
                saveManagerPage.stagePendingSave(stagedPath, metadata);
            } else if (root.page !== 7) {
                root.flash((metadata.fileName || "Save file") + " downloaded · use Install save in Downloads.");
            }
        }
    }
    Component.onCompleted: conflictController.gamePath = gamePath
    Timer {
        id: noticeTimer
        interval: 4500
        onTriggered: root.notice = ""
    }
    Dialog {
        id: noticeDialog
        objectName: "downloadNoticeDialog"
        title: root.noticeDialogTitle
        modal: true
        standardButtons: Dialog.NoButton
        anchors.centerIn: parent
        width: Math.min(460, root.width - 32)
        contentItem: ColumnLayout {
            spacing: 14
            Label {
                Layout.fillWidth: true
                text: root.noticeDialogMessage
                color: t.text
                wrapMode: Text.WordWrap
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Item {
                    Layout.fillWidth: true
                }
                ActionButton {
                    text: "Close"
                    quiet: true
                    onClicked: noticeDialog.close()
                }
                ActionButton {
                    text: "Review downloads"
                    primary: true
                    onClicked: root.reviewDuplicateDownload()
                }
            }
        }
    }
    UnsavedChangesDialog {
        id: discardDialog
        iniPath: modFileController.iniPath
        iniError: modFileController.iniError
        onSaveRequested: root.finishPendingSelection(true)
        onDiscardRequested: root.finishPendingSelection(false)
    }
    RunConfigurationDialog {
        id: runConfigurationDialog
        anchors.fill: parent
        gamePath: root.gamePath
        onConfigurationSaved: root.flash("Non-Steam launch saved · Run will use the configured executable.")
    }
    RowLayout {
        anchors.fill: parent
        spacing: 0
        Sidebar {
            currentPage: root.page
            compact: root.compact
            onNavigate: page => root.navigateToPage(page)
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 80
                color: t.panel
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: root.compact ? 14 : 28
                    anchors.rightMargin: root.compact ? 14 : 28
                    spacing: root.compact ? 8 : 16
                    ColumnLayout {
                        spacing: 5
                        Layout.minimumWidth: 100
                        Layout.fillWidth: true
                        Label {
                            text: "Red Dead Redemption 2"
                            color: t.text
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: root.gamePath
                            color: t.muted
                            font.family: t.mono
                            font.pixelSize: 11
                            elide: Text.ElideMiddle
                            Layout.fillWidth: true
                        }
                        Text {
                            visible: modController.safeModeActive || gameLaunchController.state.length > 0
                            text: (modController.safeModeActive ? "Safe Mode active · " + modController.safeModeAffectedCount + " components disabled" : "") + (gameLaunchController.state.length > 0 ? (modController.safeModeActive ? " · " : "") + gameLaunchController.state : "")
                            color: modController.safeModeActive ? t.gold : gameLaunchController.running ? t.green : t.muted
                            font.pixelSize: 11
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                            Accessible.name: text
                        }
                    }
                    ActionButton {
                        text: root.compact ? "Folder" : "Change folder"
                        implicitHeight: 32
                        leftPadding: 10
                        rightPadding: 10
                        Accessible.name: "Change game folder"
                        ToolTip.visible: hovered
                        ToolTip.text: "Change game folder"
                        enabled: !gameLaunchController.active && !dependencyController.scanning && !modController.scanning && !modController.importing && !modController.inspecting && !modController.deleting && !modFileController.iniDirty
                        onClicked: {
                            gameFolderSetup.beginChange(root.gamePath);
                            root.gameFolderSelected = false;
                        }
                    }
                    ActionButton {
                        text: root.compact ? (modController.safeModeActive ? "Safe Mode on" : "Safe Mode") : modController.safeModeActive ? "Disable Safe Mode" : "Enable Safe Mode"
                        implicitHeight: 32
                        leftPadding: root.compact ? 8 : 10
                        rightPadding: root.compact ? 8 : 10
                        enabled: root.gameFolderSelected && !gameLaunchController.active && !gameLaunchController.running && root.runOptionsAvailable() && (modController.safeModeActive || modController.safeModeAffectedCount > 0)
                        Accessible.name: modController.safeModeActive ? "Disable Safe Mode and restore saved mod states" : "Disable enabled mod components with Safe Mode"
                        ToolTip.visible: hovered
                        ToolTip.text: Accessible.name
                        onClicked: root.requestSafeModeToggle()
                    }
                    RunSplitButton {
                        runEnabled: root.runAvailable()
                        optionsEnabled: root.runOptionsAvailable()
                        usesNonSteamLaunch: gameLaunchController.usesNonSteamLaunch
                        waiting: gameLaunchController.active && !gameLaunchController.running
                        running: gameLaunchController.running
                        options: [
                            {
                                action: "current",
                                text: "Run with current mod states",
                                enabled: root.runAvailable()
                            },
                            {
                                action: "safe",
                                text: modController.safeModeActive ? "Run in Safe Mode" : "Enter Safe Mode and run",
                                enabled: root.runAvailable() && (modController.safeModeActive || modController.safeModeAffectedCount > 0)
                            }
                        ].concat(gameLaunchController.active && !gameLaunchController.running ? [
                            {
                                action: "stop",
                                text: "Stop waiting for RDR 2",
                                enabled: true
                            }
                        ] : []).concat(modController.safeModeActive ? [
                            {
                                action: "restore",
                                text: "Restore saved mod states",
                                enabled: !gameLaunchController.active && !gameLaunchController.running && root.runOptionsAvailable()
                            }
                        ] : []).concat([
                            {
                                action: "configure-nonsteam",
                                text: gameLaunchController.nonSteamConfigured ? "Edit non-Steam launch…" : Qt.platform.os === "linux" && !gameLaunchController.umuAvailable ? "UMU setup…" : "Non-Steam launch…",
                                enabled: root.runOptionsAvailable()
                            }
                        ]).concat(gameLaunchController.usesNonSteamLaunch ? [
                            {
                                action: "use-steam",
                                text: "Use Steam launch",
                                enabled: root.runOptionsAvailable()
                            }
                        ] : [])
                        onRunRequested: root.launchGame()
                        onOptionRequested: action => {
                            if (action === "current")
                                root.launchGame();
                            else if (action === "safe")
                                root.requestSafeModeLaunch();
                            else if (action === "stop")
                                gameLaunchController.stopWatching();
                            else if (action === "restore")
                                root.requestSafeModeRestore();
                            else if (action === "configure-nonsteam")
                                root.openNonSteamLaunchSettings();
                            else if (action === "use-steam")
                                gameLaunchController.useSteamLaunch();
                        }
                    }
                    Item {
                        Layout.preferredWidth: scanButton.implicitWidth
                        Layout.preferredHeight: scanButton.implicitHeight
                        ActionButton {
                            id: scanButton
                            anchors.fill: parent
                            text: dependencyController.scanning || modController.scanning ? "Rescanning…" : root.compact ? "Scan" : "Rescan"
                            quiet: true
                            implicitHeight: 32
                            leftPadding: 10
                            rightPadding: 10
                            enabled: root.gameFolderSelected && !gameLaunchController.active && !dependencyController.scanning && !modController.scanning && !modController.importing && !modController.inspecting && !modController.deleting && !modFileController.iniDirty
                            Accessible.name: dependencyController.scanning || modController.scanning ? "Rescanning mods and dependencies" : "Rescan mods and dependencies"
                            ToolTip.visible: hovered
                            ToolTip.text: "Rescan mods and dependencies"
                            onClicked: {
                                root.rescanAll();
                            }
                        }
                        Rectangle {
                            id: scanProgressTrack
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: 2
                            color: t.line
                            visible: dependencyController.scanning || modController.scanning
                            Rectangle {
                                width: parent.width * 0.38
                                height: parent.height
                                color: t.gold
                                NumberAnimation on x {
                                    from: 0
                                    to: scanProgressTrack.width * 0.62
                                    duration: 800
                                    loops: Animation.Infinite
                                    running: dependencyController.scanning || modController.scanning
                                }
                            }
                        }
                    }
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    implicitHeight: 1
                    color: t.line
                }
            }
            InventoryPage {
                id: inventoryPage
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.page === 0
                host: root
                theme: t
            }
            DependenciesPage {
                visible: root.page === 1
                Layout.fillWidth: true
                Layout.fillHeight: true
                gamePath: root.gamePath
                gameFolderSelected: root.gameFolderSelected
                onMessage: message => root.flash(message)
                onAddNexusApiKeyRequested: {
                    root.navigateToPage(5);
                    Qt.callLater(() => {
                        if (root.page === 5)
                            discoveryPage.focusApiKeyField();
                    });
                }
            }
            DiscoveryPage {
                id: discoveryPage

                visible: root.page === 5
                Layout.fillWidth: true
                Layout.fillHeight: true
                controller: nexusModsController
                onMessage: text => root.flash(text)
                onPackageReady: (stagedPath, sourceMetadata) => {
                    root.page = 0;
                    Qt.callLater(() => inventoryPage.reviewNexusArchive(stagedPath, sourceMetadata));
                }
                onNexusArchiveFallbackRequested: sourceMetadata => {
                    root.page = 0;
                    Qt.callLater(() => inventoryPage.chooseNexusArchive(sourceMetadata));
                }
            }
            DownloadsPage {
                id: downloadsPage
                visible: root.page === 7
                Layout.fillWidth: true
                Layout.fillHeight: true
                controller: nexusModsController
                host: root
                theme: t
                onMessage: text => root.flash(text)
                onPackageReady: (stagedPath, sourceMetadata) => {
                    root.page = 0;
                    Qt.callLater(() => inventoryPage.reviewNexusArchive(stagedPath, sourceMetadata));
                }
                onSaveInstallRequested: (stagedPath, sourceMetadata) => {
                    root.navigateToPage(6);
                    if (root.page === 6)
                        Qt.callLater(() => saveManagerPage.stagePendingSave(stagedPath, sourceMetadata));
                }
            }
            SaveManagerPage {
                id: saveManagerPage
                visible: root.page === 6
                Layout.fillWidth: true
                Layout.fillHeight: true
                gamePath: root.gamePath
                compact: root.compact
            }
            AboutPage {
                visible: root.page === 2
                Layout.fillWidth: true
                Layout.fillHeight: true
            }
            ConflictScannerPage {
                id: conflictScanner
                visible: root.page === 3
                Layout.fillWidth: true
                Layout.fillHeight: true
                controller: conflictController
                gamePath: root.gamePath
                compact: root.compact
                mods: root.mods
                sourceActionsEnabled: !modController.scanning && !dependencyController.scanning && !modFileController.iniDirty
                onOpenModRequested: modIndex => root.openModOverview(modIndex)
                onSourceToggleRequested: source => root.toggleConflictSource(source)
            }
            ExceptionReporterPage {
                visible: root.page === 4
                Layout.fillWidth: true
                Layout.fillHeight: true
                controller: exceptionReporterController
                gamePath: root.gamePath
                compact: root.compact
                onBackRequested: root.navigateToPage(0)
            }
            AppStatusBar {
                Layout.fillWidth: true
                theme: t
                page: root.page
                notice: root.notice
                compact: root.compact
                gameLaunchController: root.gameLaunchControllerRef
                onDismissRequested: root.notice = ""
                onProtonLogReviewRequested: {
                    exceptionReporterController.gamePath = root.gamePath;
                    exceptionReporterController.protonLogPaths = [gameLaunchController.protonLogPath];
                    root.navigateToPage(4);
                    exceptionReporterController.collectAsync();
                }
            }
        }
    }

    GameFolderSetup {
        id: gameFolderSetup
        anchors.fill: parent
        visible: !root.gameFolderSelected
        onGamePathConfirmed: path => root.activateGamePath(path)
        onCancelRequested: root.gameFolderSelected = true
    }

    GameSessionDialogs {
        id: gameSessionDialogs
        anchors.fill: parent
        theme: t
        gameLaunchController: root.gameLaunchControllerRef
        modController: root.modControllerRef
        window: root
        gamePath: root.gamePath
        runAvailable: root.runAvailable()
        onFlashRequested: message => root.flash(message)
        onReportRequested: {
            root.navigateToPage(4);
            if (root.page !== 4)
                return;
            exceptionReporterController.gamePath = root.gamePath;
            exceptionReporterController.protonLogPaths = gameLaunchController.protonLogPath.length > 0 ? [gameLaunchController.protonLogPath] : [];
            exceptionReporterController.protonCrashFilePaths = gameLaunchController.protonCrashFilePaths;
            exceptionReporterController.crashFilePaths = gameLaunchController.crashFilePaths;
            exceptionReporterController.collectAsync();
        }
    }
}
