pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: session
    required property var theme
    required property var gameLaunchController
    required property var modController
    required property var window
    required property string gamePath
    required property bool runAvailable
    property bool restoreSafeModeAfterGame: false

    signal reportRequested
    signal flashRequested(string message)

    function launchGame() {
        if (!runAvailable)
            return;
        if (!gameLaunchController.launchSelected(gamePath)) {
            flashRequested(gameLaunchController.state);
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
        if (modController.safeModeActive || modController.safeModeAffectedCount === 0) {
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

    Connections {
        target: session.gameLaunchController ?? null
        function onStateChanged() {
            if (session.gameLaunchController.state.length > 0)
                session.window.contentItem.Accessible.announce(session.gameLaunchController.state, Accessible.Polite);
            if (session.restoreSafeModeAfterGame && !session.gameLaunchController.running && session.gameLaunchController.state.startsWith("RDR 2 closed")) {
                session.restoreSafeModeAfterGame = false;
                if (!session.modController.restoreSafeMode())
                    session.flashRequested(session.modController.error || "RDR 2 closed, but Safe Mode mod states could not be fully restored.");
            }
        }
        function onCrashDetectedChanged() {
            if (session.gameLaunchController.crashDetected)
                crashReportDialog.open();
        }
    }
    Connections {
        target: session.modController ?? null
        function onSafeModeChanged() {
            const message = session.modController.safeModeActive ? "Safe Mode enabled. " + session.modController.safeModeAffectedCount + " mod components disabled." : "Saved mod states restored.";
            session.window.contentItem.Accessible.announce(message, Accessible.Polite);
        }
    }

    CrashReportDialog {
        id: crashReportDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(600, session.window.width - 40)
        summary: session.gameLaunchController?.crashSummary ?? ""
        excerpt: session.gameLaunchController?.crashLogExcerpt ?? ""
        excerptSource: session.gameLaunchController?.crashLogSource ?? ""
        safeModeAvailable: session.runAvailable
        gameRunning: session.gameLaunchController?.running ?? false
        crashFilePaths: session.gameLaunchController?.crashFilePaths ?? []
        protonCrashFilePaths: session.gameLaunchController?.protonCrashFilePaths ?? []
        onSafeModeRequested: {
            if (!session.runAvailable) {
                session.flashRequested("Save or revert configuration changes before launching again.");
                return;
            }
            close();
            session.requestSafeModeLaunch();
        }
        onReportRequested: {
            close();
            session.reportRequested();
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
            const success = restoreMode ? session.modController.restoreSafeMode() : session.modController.applySafeMode();
            if (!success) {
                safeModeError.text = session.modController.error || (restoreMode ? "No saved mod states could be restored." : "No mod states could be changed.");
                return;
            }
            safeModeError.text = "";
            if (runAfterSafeMode)
                session.launchGame();
        }
        contentItem: ColumnLayout {
            spacing: 10
            Label {
                Layout.fillWidth: true
                text: safeModeDialog.restoreMode ? "Restore the saved enabled states for " + (session.modController?.safeModeAffectedCount ?? 0) + " ASI/LML components?" : safeModeDialog.runAfterSafeMode ? "Disable " + (session.modController?.safeModeAffectedCount ?? 0) + " currently enabled ASI/LML components, then launch RDR 2? Their states will be restored when the game closes." : "Disable " + (session.modController?.safeModeAffectedCount ?? 0) + " currently enabled ASI/LML components now? The saved states can be restored here or automatically after a game session launched from Satchel."
                color: session.theme.text
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                text: safeModeDialog.restoreMode ? "Only mod states saved when Safe Mode was entered will be restored." : "Unknown LML states are left untouched. Safe Mode stays on until you restore the saved states or close a game session launched from Satchel."
                color: session.theme.muted
                wrapMode: Text.WordWrap
            }
            Label {
                id: safeModeError
                Layout.fillWidth: true
                color: session.theme.redHover
                wrapMode: Text.WordWrap
            }
        }
    }
}
