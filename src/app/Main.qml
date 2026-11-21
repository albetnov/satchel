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
    onGamePathChanged: conflictController.gamePath = gamePath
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
                    anchors.leftMargin: 28
                    anchors.rightMargin: 28
                    spacing: 16
                    ColumnLayout {
                        spacing: 5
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
                    }
                    ActionButton {
                        text: "Change folder"
                        enabled: !dependencyController.scanning && !modController.scanning && !modController.importing && !modController.inspecting && !modController.deleting && !modFileController.iniDirty
                        onClicked: {
                            gameFolderSetup.beginChange(root.gamePath);
                            root.gameFolderSelected = false;
                        }
                    }
                    Item {
                        Layout.preferredWidth: scanButton.implicitWidth
                        Layout.preferredHeight: scanButton.implicitHeight
                        ActionButton {
                            id: scanButton
                            anchors.fill: parent
                            text: dependencyController.scanning || modController.scanning ? "Rescanning…" : "Rescan"
                            quiet: true
                            enabled: root.gameFolderSelected && !dependencyController.scanning && !modController.scanning && !modController.importing && !modController.inspecting && !modController.deleting && !modFileController.iniDirty
                            Accessible.name: dependencyController.scanning || modController.scanning ? "Rescanning mods and dependencies" : "Rescan mods and dependencies"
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
                        text: root.notice || (root.page === 1 ? "Dependency setup · installs write to the selected game folder" : root.page === 3 ? "Conflict Scanner · reports overlapping game resources" : root.page === 4 ? "Exception Reporter · local artifact review" : root.page === 2 ? "Satchel · RDR 2 Mod Manager" : "Detected inventory · file links are inferred")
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
}
