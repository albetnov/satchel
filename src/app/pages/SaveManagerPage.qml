pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Item {
    id: page
    required property string gamePath
    required property bool compact
    property string selectedSlot: "SRDR30000"
    property string pendingSource: ""
    Theme {
        id: theme
    }

    function requestInstall(path) {
        pendingSource = path;
        if (!saveManagerController.backupPromptEnabled()) {
            finishInstall();
            return;
        }
        backupDialog.open();
    }
    function finishInstall() {
        backupDialog.close();
        if (!saveManagerController.installSave(pendingSource, selectedSlot))
            resultLabel.text = saveManagerController.error;
        else
            resultLabel.text = "Save installed in " + selectedSlot + ". A dated backup is stored in this profile.";
    }
    Component.onCompleted: saveManagerController.scan(gamePath)
    onGamePathChanged: saveManagerController.scan(gamePath)

    FileDialog {
        id: savePicker
        title: "Choose an RDR 2 save file"
        nameFilters: ["RDR 2 save files (SRDR3*)", "All files (*)"]
        onAccepted: page.requestInstall(gameSetup.localFilePath(selectedFile))
    }
    FolderDialog {
        id: profilePicker
        title: "Choose the Rockstar profile folder"
        onAccepted: {
            const profilePath = gameSetup.localFilePath(selectedFolder);
            if (!saveManagerController.useProfile(profilePath))
                resultLabel.text = saveManagerController.error;
            else
                resultLabel.text = "Using profile " + profilePath;
        }
    }
    Dialog {
        id: backupDialog
        title: "Replace " + page.selectedSlot + "?"
        modal: true
        standardButtons: Dialog.Cancel
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(440, page.width - 32)
        contentItem: ColumnLayout {
            spacing: 12
            Label {
                text: "Satchel will copy the current save into a dated “Satchel Backups” folder before installing the selected file."
                wrapMode: Text.WordWrap
                color: theme.text
                Layout.fillWidth: true
            }
            CheckBox {
                id: noMorePrompt
                text: "Don’t ask again"
                checked: false
            }
            ActionButton {
                text: "Back up and install"
                Layout.alignment: Qt.AlignRight
                onClicked: {
                    if (noMorePrompt.checked)
                        saveManagerController.setBackupPromptEnabled(false);
                    page.finishInstall();
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: page.compact ? 18 : 30
        spacing: 16
        RowLayout {
            Layout.fillWidth: true
            Heading {
                text: "Save Manager"
                font.pixelSize: 28
            }
            Item {
                Layout.fillWidth: true
            }
            ActionButton {
                text: "Browse save catalog"
                onClicked: Qt.openUrlExternally("https://www.nexusmods.com/reddeadredemption2/mods/?tab=search&query=save%20game")
            }
            ActionButton {
                text: "Install save file…"
                primary: true
                onClicked: savePicker.open()
            }
        }
        Label {
            Layout.fillWidth: true
            text: "Local Story Mode saves · Chapter and completion details aren’t read from these files yet; file dates and sizes are shown instead."
            color: theme.muted
            wrapMode: Text.WordWrap
        }
        RowLayout {
            Layout.fillWidth: true
            Label {
                text: "Profile"
                color: theme.muted
            }
            ComboBox {
                id: profileBox
                Layout.fillWidth: true
                model: saveManagerController.profiles
                textRole: "name"
                onActivated: index => saveManagerController.useProfile(model[index].path)
                Component.onCompleted: if (count > 0)
                    currentIndex = 0
            }
            ActionButton {
                text: "Choose folder…"
                onClicked: profilePicker.open()
            }
            ActionButton {
                text: "Rescan"
                onClicked: saveManagerController.scan(page.gamePath)
            }
        }
        Label {
            id: resultLabel
            text: saveManagerController.error || (saveManagerController.saves.length === 0 ? "No local saves found. Choose a profile folder in Rockstar’s Documents location or install a downloaded save." : "Select a destination slot, then install a save file.")
            color: saveManagerController.error ? theme.gold : theme.muted
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
        RowLayout {
            Layout.fillWidth: true
            Label {
                text: "Install into"
                color: theme.muted
            }
            ComboBox {
                id: slotBox
                model: ["SRDR30000", "SRDR30001", "SRDR30002", "SRDR30003", "SRDR30004", "SRDR30005", "SRDR30015"]
                currentIndex: 0
                onCurrentTextChanged: page.selectedSlot = currentText
            }
            Label {
                text: "Existing saves are backed up before replacement."
                color: theme.muted
                Layout.fillWidth: true
            }
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: theme.line
        }
        RowLayout {
            Layout.fillWidth: true
            Label {
                text: "SAVE FILE"
                color: theme.muted
                font.pixelSize: 11
                font.weight: Font.DemiBold
                Layout.fillWidth: true
            }
            Label {
                text: "MODIFIED"
                color: theme.muted
                font.pixelSize: 11
                Layout.preferredWidth: 150
            }
            Label {
                text: "SIZE"
                color: theme.muted
                font.pixelSize: 11
                Layout.preferredWidth: 80
            }
        }
        ListView {
            id: saveList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: saveManagerController.saves
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                required property var modelData
                width: saveList.width
                height: 54
                color: "transparent"
                RowLayout {
                    anchors.fill: parent
                    Label {
                        text: modelData.name + (modelData.backup ? "  ·  game backup" : "")
                        color: theme.text
                        font.family: theme.mono
                        Layout.fillWidth: true
                    }
                    Label {
                        text: modelData.modified
                        color: theme.muted
                        Layout.preferredWidth: 150
                    }
                    Label {
                        text: Math.max(1, Math.round(modelData.size / 1024)) + " KB"
                        color: theme.muted
                        Layout.preferredWidth: 80
                    }
                    ActionButton {
                        text: "Use slot"
                        quiet: true
                        onClicked: {
                            page.selectedSlot = modelData.name;
                            slotBox.currentIndex = -1;
                            resultLabel.text = "Install destination: " + page.selectedSlot;
                        }
                    }
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: theme.line
                }
            }
            Label {
                anchors.centerIn: parent
                visible: saveList.count === 0
                width: parent.width - 24
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                color: theme.muted
                text: "Save files appear here when a profile is detected. RDR 2 stores Story Mode saves as SRDR3… files."
            }
        }
    }

    DropArea {
        id: saveDropArea
        anchors.fill: parent
        z: 2
        onDropped: drop => {
            if (!drop.hasUrls || drop.urls.length !== 1) {
                resultLabel.text = "Drop one RDR 2 save file at a time.";
                return;
            }
            const source = gameSetup.localFilePath(drop.urls[0]);
            if (!source.split("/").pop().startsWith("SRDR3")) {
                resultLabel.text = "That file doesn’t look like an RDR 2 Story Mode save. Choose an SRDR3… file.";
                return;
            }
            drop.acceptProposedAction();
            page.requestInstall(source);
        }
        Rectangle {
            anchors.fill: parent
            anchors.margins: 8
            visible: saveDropArea.containsDrag
            color: "#e61d1d1b"
            border.width: 2
            border.color: theme.gold
            radius: 3
            Label {
                anchors.centerIn: parent
                text: "Drop an SRDR3 save file to install"
                color: theme.text
                font.pixelSize: 16
            }
        }
    }
}
