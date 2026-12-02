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
    property bool restoreSafeModeAfterGame: false
    onGamePathChanged: {
        conflictController.gamePath = gamePath;
        gameLaunchController.setConfiguredGamePath(gamePath);
    }
    readonly property var mods: modController.mods
    readonly property var selectedMod: mods.length > 0 ? mods[Math.min(selectedIndex, mods.length - 1)] : ({
            name: "No mod selected",
            stem: "",
            type: "",
            path: "",
            iniPath: "",
            logPath: "",
            iniSource: "",
            logSource: "",
            state: "unknown",
            enabled: false,
            canToggle: false,
            toggleHint: ""
        })
    function flash(message) {
        notice = message;
        noticeTimer.restart();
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
        if (!runAvailable())
            return;
        if (!gameLaunchController.launchSelected(root.gamePath)) {
            flash(gameLaunchController.state);
            return;
        }
        restoreSafeModeAfterGame = modController.safeModeActive;
    }
    function requestSafeModeToggle() {
        safeModeDialog.restoreMode = modController.safeModeActive;
        safeModeDialog.runAfterSafeMode = false;
        safeModeDialog.open();
    }
    function requestSafeModeLaunch() {
        if (modController.safeModeActive) {
            launchGame();
            return;
        }
        if (modController.safeModeAffectedCount === 0) {
            launchGame();
            return;
        }
        safeModeDialog.restoreMode = false;
        safeModeDialog.runAfterSafeMode = true;
        safeModeDialog.open();
    }
    function requestSafeModeRestore() {
        safeModeDialog.restoreMode = true;
        safeModeDialog.runAfterSafeMode = false;
        safeModeDialog.open();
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
    }
    Component.onCompleted: conflictController.gamePath = gamePath
    Timer {
        id: noticeTimer
        interval: 4500
        onTriggered: root.notice = ""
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
            }
            DiscoveryPage {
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
            SaveManagerPage {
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
                visible: root.page === 3
                Layout.fillWidth: true
                Layout.fillHeight: true
                controller: conflictController
                gamePath: root.gamePath
                compact: root.compact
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
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: root.notice ? 48 : 32
                color: root.notice ? t.selected : t.rail
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 24
                    anchors.rightMargin: 16
                    Text {
                        text: root.notice || (root.page === 1 ? "Dependency setup · installs write to the selected game folder" : root.page === 3 ? "Conflict Scanner · reports overlapping game resources" : root.page === 4 ? "Exception Reporter · local artifact review" : root.page === 5 ? "Nexus Mods Discovery · packages install through review" : root.page === 6 ? "Save Manager · local Story Mode save files" : root.page === 2 ? "Satchel · RDR 2 Mod Manager" : "Detected inventory · file links are inferred")
                        color: root.notice ? t.text : t.muted
                        font.pixelSize: 11
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        visible: !root.notice && !root.compact
                        text: "Qt 6 Quick / C++20"
                        color: t.muted
                        font.pixelSize: 11
                    }
                    ActionButton {
                        visible: !!root.notice
                        text: "Dismiss"
                        quiet: true
                        implicitHeight: 30
                        onClicked: root.notice = ""
                    }
                    ActionButton {
                        visible: gameLaunchController.protonLogPath.length > 0 && root.page !== 4
                        text: "Review Proton log"
                        quiet: true
                        implicitHeight: 30
                        onClicked: {
                            exceptionReporterController.gamePath = root.gamePath;
                            exceptionReporterController.protonLogPaths = [gameLaunchController.protonLogPath];
                            root.navigateToPage(4);
                            exceptionReporterController.collectAsync();
                        }
                    }
                }
            }
        }
    }

    Connections {
        target: gameLaunchController
        function onStateChanged() {
            if (gameLaunchController.state.length > 0)
                root.contentItem.Accessible.announce(gameLaunchController.state, Accessible.Polite);
            if (root.restoreSafeModeAfterGame && !gameLaunchController.running && gameLaunchController.state.startsWith("RDR 2 closed")) {
                root.restoreSafeModeAfterGame = false;
                if (!modController.restoreSafeMode())
                    root.flash(modController.error || "RDR 2 closed, but Safe Mode mod states could not be fully restored.");
            }
        }
        function onCrashDetectedChanged() {
            if (gameLaunchController.crashDetected)
                crashReportDialog.open();
        }
    }
    Connections {
        target: modController
        function onSafeModeChanged() {
            const message = modController.safeModeActive ? "Safe Mode enabled. " + modController.safeModeAffectedCount + " mod components disabled." : "Saved mod states restored.";
            root.contentItem.Accessible.announce(message, Accessible.Polite);
        }
    }

    GameFolderSetup {
        id: gameFolderSetup
        anchors.fill: parent
        visible: !root.gameFolderSelected
        onGamePathConfirmed: path => root.activateGamePath(path)
        onCancelRequested: root.gameFolderSelected = true
    }

    CrashReportDialog {
        id: crashReportDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(600, root.width - 40)
        summary: gameLaunchController.crashSummary
        excerpt: gameLaunchController.crashLogExcerpt
        excerptSource: gameLaunchController.crashLogSource
        safeModeAvailable: root.runAvailable()
        gameRunning: gameLaunchController.running
        crashFilePaths: gameLaunchController.crashFilePaths
        protonCrashFilePaths: gameLaunchController.protonCrashFilePaths
        onSafeModeRequested: {
            if (!root.runAvailable()) {
                root.flash("Save or revert configuration changes before launching again.");
                return;
            }
            close();
            root.requestSafeModeLaunch();
        }
        onReportRequested: {
            root.navigateToPage(4);
            if (root.page !== 4)
                return;
            close();
            exceptionReporterController.gamePath = root.gamePath;
            exceptionReporterController.protonLogPaths = gameLaunchController.protonLogPath.length > 0 ? [gameLaunchController.protonLogPath] : [];
            exceptionReporterController.protonCrashFilePaths = gameLaunchController.protonCrashFilePaths;
            exceptionReporterController.crashFilePaths = gameLaunchController.crashFilePaths;
            exceptionReporterController.collectAsync();
        }
    }

    Dialog {
        id: safeModeDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        property bool restoreMode: false
        property bool runAfterSafeMode: false
        title: restoreMode ? "Restore mod states?" : runAfterSafeMode ? "Run with Safe Mode?" : "Enable Safe Mode?"
        standardButtons: Dialog.Cancel | Dialog.Ok
        onOpened: safeModeError.text = ""
        onAccepted: {
            const success = restoreMode ? modController.restoreSafeMode() : modController.applySafeMode();
            if (!success) {
                safeModeError.text = modController.error || (restoreMode ? "No saved mod states could be restored." : "No mod states could be changed.");
                return;
            }
            safeModeError.text = "";
            if (runAfterSafeMode)
                root.launchGame();
        }
        contentItem: ColumnLayout {
            spacing: 10
            Label {
                Layout.fillWidth: true
                text: safeModeDialog.restoreMode ? "Restore the saved enabled states for " + modController.safeModeAffectedCount + " ASI/LML components?" : safeModeDialog.runAfterSafeMode ? "Disable " + modController.safeModeAffectedCount + " currently enabled ASI/LML components, then launch RDR 2? Their states will be restored when the game closes." : "Disable " + modController.safeModeAffectedCount + " currently enabled ASI/LML components now? The saved states can be restored here or automatically after a game session launched from Satchel."
                color: t.text
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: safeModeDialog.restoreMode ? "Only mod states saved when Safe Mode was entered will be restored." : "Unknown LML states are left untouched. Safe Mode stays on until you restore the saved states or close a game session launched from Satchel."
                color: t.muted
                wrapMode: Text.WordWrap
            }
            Label {
                id: safeModeError
                Layout.fillWidth: true
                color: t.redHover
                wrapMode: Text.WordWrap
            }
        }
    }
}
